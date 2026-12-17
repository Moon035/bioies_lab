#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
fw="$root/../nRF5_SDK_17.1.0_ddde560/Sejun/firmware/ecg-v3-dev"
mkdir -p "$root/build"
for mode in 0 1 2; do
"${CC:-clang}" -std=c11 -Wall -Wextra -Werror -Wno-unused-parameter -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -DADS1292_DIAGNOSTIC_MODE="$mode" \
  -I "$root/tests/ecg_mock" -I "$fw" \
  "$root/tests/test_ecg_driver_start.c" "$fw/ads1292.c" \
  -o "$root/build/test_ecg_driver_start_$mode"
for scenario in normal failed-transfer bad-readback live-status failed-readback async-read failed-calibration calibration-high calibration-low; do
  "$root/build/test_ecg_driver_start_$mode" "$scenario"
done
done
