#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$root/build"
"${CC:-clang}" -std=c11 -Wall -Wextra -Werror -pedantic -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I "$root/firmware" "$root/firmware/stream_protocol.c" \
  "$root/firmware/sample_blocks.c" "$root/firmware/tx_queue.c" \
  "$root/tests/test_buffers.c" -o "$root/build/test_buffers"
"$root/build/test_buffers"
