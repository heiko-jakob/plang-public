#!/bin/sh
# Runs the test programs for one target and compares what they write.
# Usage: run-tests.sh TARGET [RUNNER...], for example
#   build/run-tests/run-tests.sh s390x qemu-s390x -L /usr/s390x-linux-gnu
# TARGET is a folder in build/run-tests: x86_64, aarch64, riscv64, s390x, and
# the last three again as aarch64-gcc, riscv64-gcc and s390x-gcc, linked with GCC.
#
# Each test is a folder in test/run:
#   program.pli      the source
#   env              optional: variables for the program, one NAME=VALUE per line
#   expected/        everything the program has to write, compared exactly:
#     sysprint         standard output, if any
#     console          standard error, if any
#     exit             the exit code, if it is not 0
#     other names      files written to the current directory
set -u
here=$(cd "$(dirname "$0")" && pwd)
target=$1; shift

passed=0; failed=0
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
for test in "$here"/tests/*/; do
  name=$(basename "$test")
  actual=$work/$name
  mkdir "$actual"
  (
    cd "$actual" || exit
    if [ -f "$test/env" ]; then
      set -a; . "$test/env"; set +a
    fi
    "$@" "$here/$target/$name" > "$work/sysprint" 2> "$work/console"
    code=$?
    [ $code -eq 0 ] || echo $code > exit
    [ ! -s "$work/sysprint" ] || mv "$work/sysprint" .
    [ ! -s "$work/console" ] || mv "$work/console" .
  )
  if diff -r "$test/expected" "$actual"; then
    passed=$((passed + 1))
  else
    echo "FAILED: $name"
    failed=$((failed + 1))
  fi
done
echo "== $target: $passed passed, $failed failed"
[ $failed -eq 0 ] && [ $passed -gt 0 ]
