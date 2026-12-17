#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$root/build"
"${CC:-clang}" -std=c11 -Wall -Wextra -Werror -pedantic -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I "$root/firmware" "$root/firmware/ppg_dma_guard.c" \
  "$root/tests/test_ppg_dma.c" -o "$root/build/test_ppg_dma"
"$root/build/test_ppg_dma"
