#!/usr/bin/env bash
# Compares what PL/I (F) wrote (reference) with what Plang has to write
# (expected) for each test program. test/run/REFERENCE.md has to name exactly the
# files that differ, and the tests that were not run on MVS.
set -euo pipefail
cd "$(dirname "$0")/../test/run"

# Lines on MVS are filled with blanks, so the reference has none at their ends.
same() {
  [ -f "$1" ] && [ -f "$2" ] && diff -q <(sed 's/ *$//' "$1") "$2" >/dev/null
}

# Prints "TEST FILE" for each difference, or "TEST all" without a reference.
differences() {
  for test in */; do
    test=${test%/}
    if [ ! -d "$test/reference" ]; then
      echo "$test all"
      continue
    fi
    for file in $( (ls "$test/expected"; ls "$test/reference") | sort -u); do
      same "$test/expected/$file" "$test/reference/$file" || echo "$test $file"
    done
  done | sort
}

# The table rows of REFERENCE.md: | `TEST` | `FILE` | reason |
named() {
  sed -n 's/^| `\([^`]*\)` | `\([^`]*\)` |.*/\1 \2/p' REFERENCE.md | sort
}

if ! diff <(named) <(differences); then
  echo "== REFERENCE.md (<) does not name the actual differences (>)" >&2
  exit 1
fi
echo "== PL/I (F) and Plang agree, except for the $(named | wc -l) differences in REFERENCE.md"
