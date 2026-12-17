#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$root/build"
"${CC:-clang}" -std=c11 -Wall -Wextra -Werror -pedantic -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I "$root/firmware" "$root/firmware/device_clock.c" \
  "$root/firmware/acquisition_guard.c" "$root/tests/test_acquisition_timing.c" \
  -o "$root/build/test_acquisition_timing"
"$root/build/test_acquisition_timing"
