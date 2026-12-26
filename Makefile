PYTHON ?= python3
CC ?= cc
CFLAGS ?= -std=c99 -pedantic-errors -Wall -Wextra -Werror -O2

.PHONY: all probe assets quests c-tests py-tests studio build check clean

all: build check

probe:
	$(PYTHON) tools/device/probe.py

assets:
	mkdir -p build
	$(PYTHON) tools/assets/generate_sprites.py --out-dir build/sprites
	$(PYTHON) tools/assets/pack.py \
		--sprites-dir build/sprites \
		--pak-out build/ASSETS.PAK \
		--header-out firmware/explorer/fallback_pack.h \
		--sheet-out build/sprite_sheet.ppm

quests: assets
	$(PYTHON) tools/quests/compile_quests.py \
		--packs-dir quests/packs \
		--pak build/ASSETS.PAK --catalog quests/catalog_120.json --cards-dir assets/cards \
		--txt-out build/QUESTS.TXT \
		--bin-out build/QUESTS.BIN --header-out build/quests.h

studio: quests
	$(PYTHON) studio/build_studio.py \
		--quests build/QUESTS.TXT \
		--menu-dir assets/menu \
		--cards-dir assets/cards \
		--out build/studio.html

color-lut:
	$(PYTHON) tools/color/generate_lut.py --out firmware/color_engine/uv_lut.h

.PHONY: xyx-tests
xyx-tests: quests color-lut
	$(CC) $(CFLAGS) -Ibuild -Ifirmware/explorer -Ifirmware/capture -Ifirmware/color_engine \
		firmware/explorer/explorer_state.c firmware/explorer/gatekeeper.c \
		firmware/explorer/ux_features.c firmware/capture/sharpness_gate.c \
		firmware/color_engine/color_engine.c tests/test_xyx.c -o build/test_xyx

build: studio color-lut xyx-tests
	$(CC) $(CFLAGS) -Ifirmware/explorer \
		firmware/explorer/explorer_state.c \
		firmware/explorer/hud_renderer.c \
		firmware/explorer/gatekeeper.c \
		tests/test_explorer.c \
		-o build/test_explorer
	$(CC) $(CFLAGS) -Ifirmware/color_engine \
		firmware/color_engine/color_engine.c \
		tests/test_color_engine.c \
		-o build/test_color_engine
	$(CC) $(CFLAGS) -Ifirmware/explorer \
		firmware/explorer/ux_features.c \
		tests/test_ux_features.c \
		-o build/test_ux_features
	$(CC) $(CFLAGS) -Ifirmware/capture \
		firmware/capture/sharpness_gate.c \
		firmware/capture/osd_clut.c \
		firmware/capture/synth_audio.c \
		tests/test_capture.c \
		-o build/test_capture

c-tests: build
	./build/test_explorer
	./build/test_color_engine
	./build/test_ux_features
	./build/test_capture

py-tests: build
	$(PYTHON) -m unittest discover -s tests -v

check: c-tests py-tests

clean:
	rm -rf build
