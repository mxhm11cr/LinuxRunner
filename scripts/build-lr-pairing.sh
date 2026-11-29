#!/bin/bash
# Builds build/lr-pairing/liblr_pairing.a (on-device pairing for the built-in
# JIT, deps/lr-pairing) for iOS arm64. Needs rustup with aarch64-apple-ios.
# RUSTUP_HOME/CARGO_HOME may point elsewhere (the toolchain is large).
set -euo pipefail
cd "$(dirname "$0")/.."
out=build/lr-pairing
mkdir -p "$out"
export IPHONEOS_DEPLOYMENT_TARGET=15.0
cargo=${CARGO:-cargo}
(cd deps/lr-pairing && "$cargo" build --release --target aarch64-apple-ios)
cp "${CARGO_TARGET_DIR:-deps/lr-pairing/target}/aarch64-apple-ios/release/liblr_pairing.a" "$out/liblr_pairing.a"
echo "-> $out/liblr_pairing.a"
