#!/usr/bin/env bash
# Safe, read-only two-pass USB firmware backup wrapper for AX329x (1908:3283 / 0219:3280)
# Uses the pinned Video050Loader (ThunderSE.elf) method from 6uan/kc02-fw-mod.
#
# Never flashes or writes to the camera or SD card.
# Requires: macOS + sudo (to detach IOUSBMassStorageDriver) + pyusb + libusb-package.

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT_BASE="$REPO_ROOT/firmware/loader-backups"
DRIVER_PATH="$OUT_BASE/ThunderSE.elf"
EXPECTED_SHA256="85e9a4c512352b8e451af9e430384b8ceac120cb65ca2e03319b30284637434e"
KC02_TOOL="${KC02_DUMP_SCRIPT:-}"

if [[ -z "$KC02_TOOL" ]]; then
  echo "Set KC02_DUMP_SCRIPT=/path/to/kc02-fw-mod/tools/dump_firmware_loader.py"
  echo "Clone first: git clone https://github.com/6uan/kc02-fw-mod.git"
  exit 1
fi

if [[ ! -f "$KC02_TOOL" ]]; then
  echo "ERROR: dump_firmware_loader.py not found at: $KC02_TOOL"
  exit 1
fi

mkdir -p "$OUT_BASE"

# 1. Fetch pinned ThunderSE.elf if not present, then verify exact SHA-256
if [[ ! -f "$DRIVER_PATH" ]]; then
  echo "Downloading pinned ThunderSE.elf (factory RAM read driver)..."
  curl --fail --location \
    "https://raw.githubusercontent.com/Cool2Feel/Dwl_ISP/a76bb27ed569984b0f2f801ef431c0aea2aae45d/UpgradeTool/src/UpgradeTool.Core/Resources/ThunderSE.elf" \
    --output "$DRIVER_PATH"
fi

ACTUAL_SHA256="$(shasum -a 256 "$DRIVER_PATH" | awk '{print $1}')"
if [[ "$ACTUAL_SHA256" != "$EXPECTED_SHA256" ]]; then
  echo "ERROR: ThunderSE.elf SHA-256 mismatch!"
  echo "  Expected: $EXPECTED_SHA256"
  echo "  Actual:   $ACTUAL_SHA256"
  rm -f "$DRIVER_PATH"
  exit 1
fi
echo "Verified ThunderSE.elf SHA-256: $ACTUAL_SHA256"

# 2. Run read-only probe to ensure no DestBin.bin is sitting on the SD card
python3 "$REPO_ROOT/tools/device/probe.py"

# 3. Prepare isolated Python venv for PyUSB + libusb-package
VENV="$REPO_ROOT/.venv"
if [[ ! -x "$VENV/bin/python" ]]; then
  python3 -m venv "$VENV"
  "$VENV/bin/python" -m pip install --quiet pyusb libusb-package
fi

STAMP="$(date -u +%Y%m%dT%H%M%SZ)"
OUT_DIR="$OUT_BASE/$STAMP"
echo "Starting two-pass read-only backup into: $OUT_DIR"
echo "After completion, unplug and power-cycle the camera to return to normal mode."

sudo "$VENV/bin/python" "$KC02_TOOL" \
  --enter-loader \
  --driver "$DRIVER_PATH" \
  --firmware-version "${FIRMWARE_VERSION:-XYX-4M / 0310+0310 / 3030-8}" \
  --output-dir "$OUT_DIR"
