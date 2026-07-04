#!/usr/bin/env bash
#
# Build the Forgix T8 RP2350 firmware (MSC drag-and-drop FPGA loader + CDC
# UART bridge).
#
# Usage:
#   scripts/build_fw.sh
#
# Requires PICO_SDK_PATH to point at a pico-sdk >= 2.0.0 checkout (RP2350
# support). Override the board with PICO_BOARD (default: pico2).

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
SRC_DIR="$REPO_ROOT/rp2350_fw/src"
BUILD_DIR="$REPO_ROOT/rp2350_fw/build"

if [ -z "${PICO_SDK_PATH:-}" ]; then
  echo "ERROR: PICO_SDK_PATH is not set. Point it at a pico-sdk >= 2.0.0 checkout." >&2
  exit 1
fi

PICO_BOARD="${PICO_BOARD:-pico2}"

cmake -S "$SRC_DIR" -B "$BUILD_DIR" \
  -DPICO_SDK_PATH="$PICO_SDK_PATH" \
  -DPICO_BOARD="$PICO_BOARD"

cmake --build "$BUILD_DIR" -j"$(nproc)"

cp -f "$BUILD_DIR/forgix_t8_fw.uf2" "$REPO_ROOT/rp2350_fw/forgix_t8_fw.uf2"

echo ""
echo "Build finished: $REPO_ROOT/rp2350_fw/forgix_t8_fw.uf2"
echo "Flash by holding BOOTSEL while plugging in the RP2350, then copying the .uf2 onto the RPI-RP2 drive."
