#!/usr/bin/env bash
# Builds Plang and libplang for all targets. Usage: build.sh [BUILD_DIR]
set -euo pipefail
cd "$(dirname "$0")/.."
build=${1:-build}
cmake -S . -B "$build" -G Ninja
cmake --build "$build"
