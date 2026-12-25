#!/bin/sh
# Installs what is needed to build Plang for all five targets, on Debian 13
# (trixie) for x86_64. Run as root. Afterwards, add /usr/lib/llvm-23/bin to PATH
# and set CC=clang CXX=clang++.
set -eu
llvm=23
key=6084F3CF814B57C1CF12EFD515CF4D18AF4F7421

apt-get update -q
apt-get install -y -q --no-install-recommends ca-certificates curl gnupg
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
curl -fsSL -o "$tmp/llvm.asc" https://apt.llvm.org/llvm-snapshot.gpg.key
gpg --batch --show-keys --with-colons "$tmp/llvm.asc" | grep -q "^fpr:*$key:" || {
  echo "The key of apt.llvm.org is not the expected one" >&2
  exit 1
}
install -D -m 644 "$tmp/llvm.asc" /etc/apt/keyrings/llvm.asc
echo "deb [signed-by=/etc/apt/keyrings/llvm.asc] https://apt.llvm.org/trixie/ llvm-toolchain-trixie-$llvm main" \
  > /etc/apt/sources.list.d/llvm.list
apt-get update -q
apt-get install -y -q --no-install-recommends \
  clang-$llvm clang-format-$llvm lld-$llvm llvm-$llvm llvm-$llvm-dev llvm-$llvm-tools \
  cmake ninja-build git make file python3 \
  libc6-dev libstdc++-14-dev zlib1g-dev libzstd-dev \
  g++-aarch64-linux-gnu g++-powerpc64le-linux-gnu g++-riscv64-linux-gnu g++-s390x-linux-gnu
