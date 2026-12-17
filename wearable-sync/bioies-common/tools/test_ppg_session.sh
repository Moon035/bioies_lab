#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$root/build"
"${CC:-clang}" -std=c11 -Wall -Wextra -Werror -pedantic -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I "$root/tests/ppg_mock" -I "$root/firmware" \
  "$root/tests/test_ppg_session.c" "$root/firmware/acquisition_pipeline.c" \
  "$root/firmware/sample_blocks.c" "$root/firmware/tx_queue.c" \
  "$root/firmware/stream_protocol.c" -o "$root/build/test_ppg_session"
for scenario in 0 1 2 3 4 5; do "$root/build/test_ppg_session" "$scenario"; done
