#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$root/build"
"${CC:-clang}" -std=c11 -Wall -Wextra -Werror -pedantic -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer -DBIOIES_TX_QUEUE_CAPACITY=24 -I "$root/firmware" \
  "$root/tests/test_ecg_session.c" "$root/firmware/ecg_session.c" \
  "$root/firmware/acquisition_guard.c" "$root/firmware/acquisition_pipeline.c" \
  "$root/firmware/sample_blocks.c" "$root/firmware/tx_queue.c" \
  "$root/firmware/stream_protocol.c" -o "$root/build/test_ecg_session"
"$root/build/test_ecg_session"
