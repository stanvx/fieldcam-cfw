PYTHON ?= python3
CC ?= cc
CFLAGS ?= -std=c99 -Wall -Wextra -Werror -O2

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
		--pak build/ASSETS.PAK \
		--txt-out build/QUESTS.TXT \
		--bin-out build/QUESTS.BIN

studio: quests
	$(PYTHON) studio/build_studio.py \
		--quests build/QUESTS.TXT \
		--menu-dir assets/menu \
		--cards-dir assets/cards \
		--out build/studio.html

build: studio
	$(CC) $(CFLAGS) -Ifirmware/explorer \
		firmware/explorer/explorer_state.c \
		firmware/explorer/hud_renderer.c \
		firmware/explorer/gatekeeper.c \
		tests/test_explorer.c \
		-o build/test_explorer

c-tests: build
	./build/test_explorer

py-tests: build
	$(PYTHON) -m unittest discover -s tests -v

check: c-tests py-tests

clean:
	rm -rf build
