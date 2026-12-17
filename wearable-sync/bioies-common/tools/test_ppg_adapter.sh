#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$root/build"
for variant in production diagnostic; do
flags=(-DPPG_TEST_PRODUCTION)
if [[ "$variant" == diagnostic ]]; then flags+=(-DPPG_TEST_DIAGNOSTIC); fi
"${CC:-clang}" "${flags[@]}" -std=c11 -Wall -Wextra -Werror -pedantic -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I "$root/tests/ppg_mock" -I "$root/firmware" \
  "$root/tests/test_ppg_adapter.c" "$root/firmware/ppg_dma_guard.c" \
  "$root/firmware/device_clock.c" -o "$root/build/test_ppg_adapter"
for scenario in 0 1 2 3 4 5 6 7 8 9 10; do
  "$root/build/test_ppg_adapter" "$scenario"
done
done
