#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
dev="$root/firmware/nrf"
mkdir -p "$root/build"
"${CC:-clang}" -std=c11 -Wall -Wextra -Werror -pedantic -g \
  -fsanitize=address,undefined -I "$root/tests/ble_mock" -I "$dev" \
  "$dev/ble_v3.c" "$root/firmware/tx_queue.c" "$root/tests/test_ble_v3.c" \
  -o "$root/build/test_ble_v3"
for scenario in 0 1 2 3 4; do
  "$root/build/test_ble_v3" "$scenario"
done
