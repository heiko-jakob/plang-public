#!/usr/bin/env bash
# Compiles the programs in test/run for all targets, after build.sh.
# Usage: build-tests.sh [BUILD_DIR]
#
# The result, BUILD_DIR/run-tests, holds everything run-tests.sh needs, so it can
# be moved to a machine without compilers.
set -euo pipefail
cd "$(dirname "$0")/.."
build=${1:-build}
out=$build/run-tests

rm -rf "$out"
mkdir -p "$out"
cp scripts/run-tests.sh "$out"
cp -r test/run "$out/tests"
for target in x86_64 aarch64 s390x; do
  triple=$target-linux-gnu
  mkdir "$out/$target"
  for test in test/run/*/; do
    name=$(basename "$test")
    "${CXX:-clang++}" --target=$triple -std=c++20 -Wall -Werror -Iruntime \
      "$test/program.cpp" "$build/lib/plang/$triple/libplang.a" -o "$out/$target/$name"
  done
done
echo "== Built $(ls -d test/run/*/ | wc -l) programs for each target"
