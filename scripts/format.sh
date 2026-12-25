#!/usr/bin/env bash
# Formats the C++ code as .clang-format says. Usage: format.sh [--check]
# --check changes nothing, and fails if a file is not formatted.
set -euo pipefail
cd "$(dirname "$0")/.."

# Other releases format some code differently.
version=23
format=$(command -v clang-format-$version || command -v clang-format) || {
  echo "clang-format $version is missing" >&2
  exit 1
}
"$format" --version | grep -q "version $version\." || {
  echo "$format is not release $version" >&2
  exit 1
}

case "${1:-}" in
  "") options=(-i) ;;
  --check) options=(--dry-run --Werror) ;;
  *) echo "Unknown option $1; the only one is --check" >&2; exit 1 ;;
esac
find lib runtime tools \( -name '*.cpp' -o -name '*.h' \) -print0 |
  xargs -0 "$format" "${options[@]}"
