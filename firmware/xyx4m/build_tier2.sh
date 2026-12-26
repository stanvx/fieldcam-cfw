#!/bin/sh
# FieldCam CFW — Compile XYX-4M Tier 2 Host (host.bin) & Native EXPLORER.BIN
set -eu

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
TC=${OR1KLE_PREFIX:-/Volumes/MacDev/fieldcam-toolchain/prefix}/bin
OUT="$ROOT/build/xyx4m"
mkdir -p "$OUT"

if [ ! -x "$TC/or1kle-elf-gcc" ]; then
  echo "error: or1kle-elf-gcc not found at $TC" >&2
  exit 1
fi

CF="-std=c99 -O2 -fno-pic -mhard-div -mhard-mul -ffreestanding -nostdlib -fno-jump-tables -Wall -Wextra -Werror"

echo "==> [1/4] Compiling boot-safe XYX-4M host.bin (RAM 0x02015c28)"
"$TC/or1kle-elf-gcc" $CF -I"$ROOT/firmware/xyx4m" -c "$ROOT/firmware/xyx4m/host.c" -o "$OUT/host.o"
"$TC/or1kle-elf-ld" -o "$OUT/host.elf" -T "$ROOT/firmware/xyx4m/host.ld" --no-warn-rwx-segments \
  --defsym fw_game_get_fb=0x02018130 \
  --defsym fw_game_present=0x020190bc \
  --defsym fw_game_pause_cam=0x02018fb4 \
  --defsym fw_game_disp_en=0x02003adc \
  --defsym fw_game_set_tick=0x0200ac98 \
  --defsym fw_msg_recv=0x0201be50 \
  --defsym fw_now_ms=0x0201bfa8 \
  --defsym fw_sleep_ms=0x0201bfc8 \
  --defsym fw_mode_request=0x02006c28 \
  --defsym fw_malloc_aligned=0x020343dc \
  --defsym fw_free=0x020344ac \
  --defsym fw_memcpy=0x0205a334 \
  --defsym fw_dcache_wb=0x02022f20 \
  --defsym fw_dcache_inval=0x02022ea4 \
  --defsym fw_icache_reset=0x02022e60 \
  --defsym fw_f_open=0x020542dc \
  --defsym fw_f_read=0x0205441c \
  --defsym fw_f_write=0x02054494 \
  --defsym fw_f_seek=0x0205450c \
  --defsym fw_f_close=0x020543a4 \
  --defsym fw_f_size=0x02054808 \
  --defsym fw_stock_game1=0x02016bac \
  --defsym fw_stock_game2=0x0201a278 \
  --defsym fw_stock_game3=0x0201b2fc \
  --defsym fw_stock_game4=0x02017b5c \
  --defsym fw_cam_sensor_init=0x02035ec4 \
  --defsym fw_cam_preview_en=0x0202b9bc \
  --defsym fw_cam_isp_start=0x02039130 \
  --defsym fw_cam_get_live_frame=0x0201cac8 \
  --defsym fw_cam_display_frame=0x0202f8f4 \
  --defsym fw_cam_display_kick=0x020302fc \
  --defsym fw_take_photo_sd=0x02007370 \
  --defsym fw_take_photo_spi=0x02007514 \
  --defsym fw_play_sound=0x02005cb8 \
  --defsym fw_flip_lens=0x02042558 \
  -Map "$OUT/host.map" "$OUT/host.o"

# Verify host has zero writable .data/.bss
if "$TC/or1kle-elf-readelf" -S "$OUT/host.elf" | grep -E ' \.(data|bss|sdata|sbss) ' | awk '$6 != "00000000"' | grep -q .; then
  echo "error: host.elf has writable .data/.bss" >&2
  exit 1
fi
"$TC/or1kle-elf-objcopy" -O binary "$OUT/host.elf" "$OUT/host.bin"
HOST_SZ=$(stat -f%z "$OUT/host.bin")
echo "    host.bin = $HOST_SZ bytes (budget 2448 B)"
if [ "$HOST_SZ" -gt 2448 ]; then
  echo "error: host.bin exceeds 2448 B Game 0 slot" >&2
  exit 1
fi

echo "==> [2/4] Compiling self-relocating native EXPLORER.BIN"
"$TC/or1kle-elf-as" "$ROOT/firmware/xyx4m/crt0.S" -o "$OUT/crt0_s.o"
"$TC/or1kle-elf-gcc" $CF -I"$ROOT/firmware/xyx4m" -c "$ROOT/firmware/xyx4m/crt0.c" -o "$OUT/crt0_c.o"
"$TC/or1kle-elf-gcc" $CF -I"$ROOT/firmware/xyx4m" -I"$ROOT/firmware/explorer" -I"$ROOT/firmware/color_engine" \
  -c "$ROOT/firmware/xyx4m/explorer_app.c" -o "$OUT/explorer_app.o"
"$TC/or1kle-elf-gcc" $CF -I"$ROOT/firmware/xyx4m/freestanding" -I"$ROOT/firmware/explorer" \
  -c "$ROOT/firmware/explorer/explorer_state.c" -o "$OUT/explorer_state.o"
"$TC/or1kle-elf-gcc" $CF -I"$ROOT/firmware/xyx4m/freestanding" -I"$ROOT/firmware/color_engine" \
  -c "$ROOT/firmware/color_engine/color_engine.c" -o "$OUT/color_engine.o"
"$TC/or1kle-elf-gcc" $CF -c "$ROOT/firmware/xyx4m/freestanding/libc_shim.c" -o "$OUT/libc_shim.o"

"$TC/or1kle-elf-ld" -q -o "$OUT/explorer.elf" -T "$ROOT/firmware/xyx4m/app.ld" --no-warn-rwx-segments \
  -Map "$OUT/explorer.map" "$OUT/crt0_s.o" "$OUT/crt0_c.o" "$OUT/explorer_app.o" \
  "$OUT/explorer_state.o" "$OUT/color_engine.o" "$OUT/libc_shim.o"

python3 "$ROOT/tools/fw/mkexplorer.py" "$OUT/explorer.elf" "$OUT/EXPLORER.BIN"

echo "==> [3/4] Packing true-color NV21 studio cards (.YCA)"
"$ROOT/.venv/bin/python" "$ROOT/tools/assets/pack_yuv_cards.py" \
  --cards-dir "$ROOT/assets/cards" \
  --monster "$ROOT/assets/color_lab/monster_red.png" \
  --out-dir "$OUT/CARDS"

echo "==> [4/4] Building Tier 2 DestBin.bin (Studio Theme + Boot-Safe Host)"
cd "$ROOT"
"$ROOT/.venv/bin/python" "$ROOT/tools/fw/build_xyx4m_tier1.py" \
  --stock "$ROOT/firmware/dumps/xyx4m_stock_original.bin" \
  --out "$OUT/tier1_base.bin" --all
python3 "$ROOT/tools/fw/build_xyx4m_tier2.py" \
  --tier1 "$OUT/tier1_base.bin" \
  --host-bin "$OUT/host.bin" \
  --out "$ROOT/build/DestBin.bin"

echo "==> TIER 2 BUILD COMPLETE"
ls -lh "$ROOT/build/DestBin.bin" "$OUT/EXPLORER.BIN"
