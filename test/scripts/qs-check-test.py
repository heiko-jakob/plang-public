#!/usr/bin/env python3
"""Tests scripts/qs-check.py with a small server in the place of Ollama."""

import http.server
import json
import os
import subprocess
import sys
import tempfile
import threading
import unittest

SCRIPT = os.path.abspath(
    os.path.join(os.path.dirname(__file__), "../../scripts/qs-check.py")
)


class Server(http.server.BaseHTTPRequestHandler):
    def answer(self, content):
        self.send_response(200)
        self.end_headers()
        self.wfile.write(json.dumps(content).encode())

    def do_GET(self):
        self.answer({"models": [{"name": name} for name in self.server.models]})

    def do_POST(self):
        size = int(self.headers["Content-Length"])
        self.server.questions.append(json.loads(self.rfile.read(size)))
        self.answer(self.server.reply)

    def log_message(self, *_):
        pass


class QsCheck(unittest.TestCase):
    def setUp(self):
        self.server = http.server.HTTPServer(("127.0.0.1", 0), Server)
        self.server.models = ["small"]
        self.server.questions = []
        self.server.reply = {
            "message": {"content": "A finding"},
            "done_reason": "stop",
        }
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)
        self.url = f"http://127.0.0.1:{self.server.server_port}"

        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = folder.name
        self.git("init", "-q")
        self.commit("a.cpp", "old\n")

    def git(self, *arguments):
        user = ["-c", "user.name=Test", "-c", "user.email=test@example.com"]
        subprocess.run(["git", *user, *arguments], cwd=self.folder, check=True)

    def commit(self, name, text):
        with open(os.path.join(self.folder, name), "w") as file:
            file.write(text)
        self.git("add", ".")
        self.git("commit", "-q", "-m", name)

    def check(self, urls):
        return subprocess.run(
            [sys.executable, SCRIPT, "HEAD^"],
            cwd=self.folder,
            env={**os.environ, "OLLAMA_URLS": urls, "OLLAMA_MODEL": "small"},
            capture_output=True,
            text=True,
        )

    def test_sends_the_changes(self):
        self.commit("a.cpp", "new\n")
        done = self.check(self.url)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertIn("A finding", done.stdout)
        question = self.server.questions[0]["messages"][0]["content"]
        self.assertIn("-old\n+new", question)

    def test_uses_the_next_server_and_hides_addresses(self):
        self.commit("a.cpp", "new\n")
        done = self.check("http://127.0.0.1:9 " + self.url)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertIn("server 1 does not answer", done.stderr)
        self.assertNotIn("127.0.0.1", done.stdout + done.stderr)

    def test_splits_many_changes(self):
        self.commit("b.cpp", "0123456789\n" * 15000)
        done = self.check(self.url)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual(len(self.server.questions), 3)
        self.assertIn("### Part 3 of 3", done.stdout)

    def test_fails_without_a_check(self):
        self.commit("a.cpp", "new\n")
        self.assertEqual(self.check("").returncode, 1)
        self.assertEqual(self.check("http://127.0.0.1:9").returncode, 1)
        self.server.models = ["other"]
        self.assertEqual(self.check(self.url).returncode, 1)

    def test_fails_without_a_whole_answer(self):
        self.commit("a.cpp", "new\n")
        self.server.reply = {"message": {"content": ""}, "done_reason": "length"}
        done = self.check(self.url)
        self.assertEqual(done.returncode, 1)
        self.assertIn("did not finish", done.stderr)


unittest.main()
