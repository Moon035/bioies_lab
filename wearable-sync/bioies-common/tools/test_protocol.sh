#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$root/build"
"${CC:-clang}" -std=c11 -Wall -Wextra -Werror -pedantic -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I "$root/firmware" "$root/firmware/stream_protocol.c" \
  "$root/tests/test_stream_protocol.c" -o "$root/build/test_stream_protocol"
"$root/build/test_stream_protocol" "$root/protocol/golden.tsv"
