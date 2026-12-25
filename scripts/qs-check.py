#!/usr/bin/env python3
"""Lets a local Ollama AI review the changes since a commit.

Usage: OLLAMA_URLS="URL ..." qs-check.py BASE

The first server in OLLAMA_URLS that answers and has the model is used.
OLLAMA_MODEL chooses another model. The findings are written as Markdown. They
are only hints, because local models report many bugs that do not exist, so they
do not change the exit code. It is 1 if the check could not be done.

The addresses are private. Messages say "server 1" instead, because GitHub hides
a secret in its logs only as a whole.
"""

import json
import os
import subprocess
import sys
import urllib.request

CONTEXT = 49152  # tokens for the question and the answer
ANSWER = 14000  # tokens of the answer, with what the model thinks before it
PART = 80000  # characters of changes in one question, about 30000 tokens

QUESTION = """You review a change to Plang, a compiler for the language of IBM's \
PL/I (F), written in C++ with LLVM. It compiles for several processors, some of \
them big-endian.

Find real defects that this change adds or leaves open: wrong code generation, \
wrong PL/I (F) rules, undefined behaviour, memory errors, crashes on invalid \
input, valid programs that are rejected, differences between processors, and \
missing tests. Ignore style. For each defect name the file and line, and give a \
short PL/I program or input that shows it. Check each one against the code \
before you report it. Report at most 6, or say that there are none.

"""


def fail(message):
    sys.exit("qs-check: " + message)


def ask(url, path, content=None, timeout=10):
    data = None if content is None else json.dumps(content).encode()
    request = urllib.request.Request(
        url.rstrip("/") + path, data, {"Content-Type": "application/json"}
    )
    with urllib.request.urlopen(request, timeout=timeout) as answer:
        return json.load(answer)


def find_server(urls, model):
    for number, url in enumerate(urls, 1):
        try:
            models = [known["name"] for known in ask(url, "/api/tags")["models"]]
        except (OSError, ValueError, KeyError):
            print(f"qs-check: server {number} does not answer", file=sys.stderr)
            continue
        if model in models:
            return url
        print(f"qs-check: server {number} does not have {model}", file=sys.stderr)
    fail("no server can do the check")


def changes(base):
    """The changed files, put together into parts that fit into one question."""
    # The folder can belong to another user in a container.
    command = ["git", "-c", "safe.directory=*", "diff", "-U15", base + "...HEAD"]
    done = subprocess.run(command, capture_output=True)
    if done.returncode != 0:
        fail(done.stderr.decode(errors="replace").strip())
    text = done.stdout.decode(errors="replace")
    files = ["diff --git " + file for file in ("\n" + text).split("\ndiff --git ")[1:]]
    parts = []
    for file in files:
        for begin in range(0, len(file), PART):
            piece = file[begin : begin + PART]
            if parts and len(parts[-1]) + len(piece) < PART:
                parts[-1] += "\n" + piece
            else:
                parts.append(piece)
    return parts


def review(url, model, part):
    question = {
        "model": model,
        "stream": False,
        "messages": [{"role": "user", "content": QUESTION + part}],
        "options": {
            "num_ctx": CONTEXT,
            "num_predict": ANSWER,
            "temperature": 0.2,
        },
    }
    try:
        answer = ask(url, "/api/chat", question, timeout=1500)
        text = answer["message"]["content"].strip()
    except (OSError, ValueError, KeyError) as error:
        fail(f"the check stopped with {type(error).__name__}")
    # Some models use up the whole answer for thinking.
    if not text or answer.get("done_reason") == "length":
        fail("the model did not finish its answer")
    return text


def main():
    if len(sys.argv) != 2:
        fail("expected one argument, the commit to compare with")
    urls = os.environ.get("OLLAMA_URLS", "").split()
    if not urls:
        fail("OLLAMA_URLS is not set")
    model = os.environ.get("OLLAMA_MODEL") or "gpt-oss:120b"
    parts = changes(sys.argv[1])
    print(f"## QS check by {model}\n")
    if not parts:
        print("Nothing has changed.")
        return
    url = find_server(urls, model)
    print("These are hints. Check each one against the code.")
    for number, part in enumerate(parts, 1):
        if len(parts) > 1:
            print(f"\n### Part {number} of {len(parts)}")
        print("\n" + review(url, model, part), flush=True)


main()
