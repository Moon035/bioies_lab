#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$root/build"
for capacity in 8 24; do
"${CC:-clang}" -std=c11 -Wall -Wextra -Werror -pedantic -g -DBIOIES_TX_QUEUE_CAPACITY="$capacity" \
  -fsanitize=address,undefined -fno-omit-frame-pointer -I "$root/firmware" \
  "$root/firmware/stream_protocol.c" "$root/firmware/sample_blocks.c" \
  "$root/firmware/tx_queue.c" "$root/firmware/acquisition_pipeline.c" \
  "$root/tests/test_pipeline.c" -o "$root/build/test_pipeline"
"$root/build/test_pipeline"
done
