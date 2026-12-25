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
# compile SOURCE_FOLDER TARGET PROGRAM [LINKER]
compile() {
  if [ -f "$1/program.pli" ]; then
    "$build/bin/plang" "$1/program.pli" --target=$2-linux-gnu --linker="${4:-clang}" -o "$3"
  else
    "${CXX:-clang++}" --target=$2-linux-gnu -std=c++20 -Wall -Werror -Iruntime \
      "$1/program.cpp" "$build/lib/plang/$2-linux-gnu/libplang.a" -o "$3"
  fi
}

for target in x86_64 aarch64 s390x; do
  mkdir "$out/$target"
  for test in test/run/*/; do
    compile "$test" $target "$out/$target/$(basename "$test")"
  done
done

# The same programs, linked with GCC instead of Clang.
for target in aarch64 s390x; do
  mkdir "$out/$target-gcc"
  for test in test/run/*/; do
    compile "$test" $target "$out/$target-gcc/$(basename "$test")" $target-linux-gnu-gcc
  done
done
echo "== Built $(ls -d test/run/*/ | wc -l) programs for each target"
