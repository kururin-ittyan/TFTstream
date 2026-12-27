#!/usr/bin/env bash
# TFTstream host tests (verification layer 1: host / mock only.
# The Adafruit adapter test runs against tests/mock_adafruit/,
# not the real Adafruit_GFX library.)
set -euo pipefail
cd "$(dirname "$0")/.."
CXX="${CXX:-g++}"
CXXFLAGS="-std=c++11 -Wall -Wextra -Werror -O1 -Isrc"
if [ "${TFTSTREAM_SANITIZE:-0}" = "1" ]; then
  CXXFLAGS="$CXXFLAGS -fsanitize=address,undefined -fno-sanitize-recover=all"
fi
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
"$CXX" $CXXFLAGS tests/host_test.cpp -o "$OUT/host_test"
"$OUT/host_test"
"$CXX" $CXXFLAGS -Itests/mock_adafruit tests/mock_adafruit/adapter_syntax_test.cpp -o "$OUT/adapter_syntax_test"
"$OUT/adapter_syntax_test"
