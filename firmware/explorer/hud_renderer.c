#include "hud_renderer.h"

#include <string.h>

/* Unified FCRD UI palette indices (matches card_pack.py UI_PALETTE) */
#define PAL_TRANSPARENT 0u
#define PAL_INK         1u
#define PAL_WHITE       4u
#define PAL_GOLD        5u
#define PAL_GREEN       7u
#define PAL_SLATE       11u

static uint32_t fill_rect(
    uint8_t *osd, uint32_t x0, uint32_t y0, uint32_t w, uint32_t h, uint8_t color
) {
    if (x0 >= FC_SCREEN_W || y0 >= FC_SCREEN_H || w == 0u || h == 0u) {
        return 0u;
    }
    uint32_t span = (x0 + w <= FC_SCREEN_W) ? w : (FC_SCREEN_W - x0);
    uint32_t rows = (y0 + h <= FC_SCREEN_H) ? h : (FC_SCREEN_H - y0);
    uint8_t *row  = osd + y0 * FC_SCREEN_W + x0;
    for (uint32_t r = 0u; r < rows; ++r) {
        memset(row, color, span);
        row += FC_SCREEN_W;
    }
    return span * rows;
}

static uint8_t compute_pack_pip_mask(const fieldcam_state_t *st) {
    uint8_t mask = 0u;
    uint16_t base = (uint16_t)st->active_pack_idx * (uint16_t)FC_PACK_TARGETS;
    for (uint16_t i = 0u; i < FC_PACK_TARGETS; ++i) {
        if (fc_state_is_dex_caught(st, (uint16_t)(base + i))) {
            mask |= (uint8_t)(1u << i);
        }
    }
    return mask;
}

void fc_hud_init(fc_hud_t *hud) {
    memset(hud, 0, sizeof(*hud));
    hud->dirty_mask = FC_DIRTY_TOP_BAR | FC_DIRTY_BADGE | FC_DIRTY_PIPS | FC_DIRTY_BRACKETS;
}

void fc_hud_set_target_has_photo(fc_hud_t *hud, bool has_photo) {
    if (hud->active_target_has_photo != has_photo) {
        hud->active_target_has_photo = has_photo;
        /* Only dirty the 24x24 badge (576 px); dirty Peek ONLY if currently visible! */
        hud->dirty_mask |= FC_DIRTY_BADGE;
        if (hud->peek_visible) {
            hud->dirty_mask |= FC_DIRTY_PEEK_CARD;
        }
    }
}

void fc_hud_trigger_peek(fc_hud_t *hud, uint32_t now_ms) {
    hud->peek_visible  = true;
    hud->peek_start_ms = now_ms;
    hud->dirty_mask |= FC_DIRTY_PEEK_CARD;
}

void fc_hud_trigger_capture_toast(fc_hud_t *hud, uint32_t now_ms) {
    hud->toast_visible  = true;
    hud->toast_start_ms = now_ms;
    hud->dirty_mask |= (FC_DIRTY_TOAST | FC_DIRTY_PIPS);
}

void fc_hud_mark_dirty(fc_hud_t *hud, uint32_t mask) {
    hud->dirty_mask |= mask;
}

bool fc_hud_render(
    fc_hud_t *hud,
    const fieldcam_state_t *st,
    uint8_t *osd_buf,
    uint32_t now_ms
) {
    hud->pixels_written_last_frame = 0u;

    /* Unsigned wrap-safe elapsed timers */
    if (hud->peek_visible && (uint32_t)(now_ms - hud->peek_start_ms) >= FC_PEEK_DURATION_MS) {
        hud->peek_visible = false;
        hud->dirty_mask |= FC_DIRTY_PEEK_CARD;
    }
    if (hud->toast_visible && (uint32_t)(now_ms - hud->toast_start_ms) >= FC_TOAST_DURATION_MS) {
        hud->toast_visible = false;
        hud->dirty_mask |= FC_DIRTY_TOAST;
    }

    uint8_t cur_pips = compute_pack_pip_mask(st);
    if (cur_pips != hud->last_pip_mask) {
        hud->dirty_mask |= FC_DIRTY_PIPS;
    }

    /* Non-Explorer or HUD disabled: clear all previously owned regions once */
    bool show_explorer_hud = (st->camera_mode == FC_MODE_EXPLORER && st->hud_enabled != 0u);
    if (!show_explorer_hud) {
        if (!hud->hud_was_drawn) {
            hud->dirty_mask = FC_DIRTY_NONE;
            return false;
        }
        uint32_t px = 0u;
        px += fill_rect(osd_buf, 0, 0, FC_SCREEN_W, FC_TOP_BAR_H, PAL_TRANSPARENT);
        px += fill_rect(osd_buf, 12, 36, 16, 16, PAL_TRANSPARENT);
        px += fill_rect(osd_buf, 292, 36, 16, 16, PAL_TRANSPARENT);
        px += fill_rect(osd_buf, 12, 212, 16, 16, PAL_TRANSPARENT);
        px += fill_rect(osd_buf, 292, 212, 16, 16, PAL_TRANSPARENT);
        px += fill_rect(osd_buf, 96, 62, 128, 116, PAL_TRANSPARENT);
        px += fill_rect(osd_buf, 100, 196, 120, 26, PAL_TRANSPARENT);
        hud->peek_visible  = false;
        hud->toast_visible = false;
        hud->hud_was_drawn = false;
        hud->dirty_mask    = FC_DIRTY_NONE;
        hud->pixels_written_last_frame = px;
        return true;
    }

    if (!hud->hud_was_drawn) {
        hud->dirty_mask |= (FC_DIRTY_TOP_BAR | FC_DIRTY_BADGE | FC_DIRTY_PIPS | FC_DIRTY_BRACKETS);
    }
    if (hud->dirty_mask == FC_DIRTY_NONE) {
        return false; /* Zero work on idle frames! */
    }

    uint32_t px = 0u;

    if (hud->dirty_mask & FC_DIRTY_TOP_BAR) {
        px += fill_rect(osd_buf, 0, 0, FC_SCREEN_W, FC_TOP_BAR_H, PAL_INK);
        hud->dirty_mask |= (FC_DIRTY_BADGE | FC_DIRTY_PIPS);
    }

    if (hud->dirty_mask & FC_DIRTY_BADGE) {
        /* Isolated 24x24 update = 576 px (44x reduction vs repainting bar + hidden peek!) */
        uint8_t color = hud->active_target_has_photo ? PAL_WHITE : PAL_INK;
        px += fill_rect(osd_buf, 6, 2, 24, 24, color);
    }

    if (hud->dirty_mask & FC_DIRTY_PIPS) {
        /* Only repaint pips whose bit actually changed (or all 5 on full bar paint) */
        uint8_t changed = (hud->dirty_mask & FC_DIRTY_TOP_BAR)
                              ? 0x1Fu
                              : (uint8_t)(cur_pips ^ hud->last_pip_mask);
        if (changed == 0u) {
            changed = 0x1Fu;
        }
        for (uint32_t i = 0u; i < FC_PACK_TARGETS; ++i) {
            if (changed & (1u << i)) {
                bool caught = (cur_pips & (1u << i)) != 0u;
                px += fill_rect(osd_buf, 216u + i * 20u, 6u, 14u, 14u, caught ? PAL_GOLD : PAL_SLATE);
            }
        }
        hud->last_pip_mask = cur_pips;
    }

    if (hud->dirty_mask & FC_DIRTY_BRACKETS) {
        px += fill_rect(osd_buf, 12, 36, 16, 2, PAL_WHITE);
        px += fill_rect(osd_buf, 12, 36, 2, 16, PAL_WHITE);
        px += fill_rect(osd_buf, 292, 36, 16, 2, PAL_WHITE);
        px += fill_rect(osd_buf, 306, 36, 2, 16, PAL_WHITE);
        px += fill_rect(osd_buf, 12, 226, 16, 2, PAL_WHITE);
        px += fill_rect(osd_buf, 12, 212, 2, 16, PAL_WHITE);
        px += fill_rect(osd_buf, 292, 226, 16, 2, PAL_WHITE);
        px += fill_rect(osd_buf, 306, 212, 2, 16, PAL_WHITE);
    }

    if (hud->dirty_mask & FC_DIRTY_PEEK_CARD) {
        /* Clear union Peek bounds first so photo <-> compact transitions leave zero stale pixels */
        px += fill_rect(osd_buf, 96, 62, 128, 116, PAL_TRANSPARENT);
        if (hud->peek_visible) {
            if (hud->active_target_has_photo) {
                px += fill_rect(osd_buf, 108, 62, 104, 116, PAL_INK);
                px += fill_rect(osd_buf, 110, 64, 100, 112, PAL_WHITE);
                px += fill_rect(osd_buf, 128, 72, 64, 64, PAL_GOLD);
            } else {
                px += fill_rect(osd_buf, 96, 94, 128, 52, PAL_INK);
                px += fill_rect(osd_buf, 98, 96, 124, 48, PAL_WHITE);
            }
        }
    }

    if (hud->dirty_mask & FC_DIRTY_TOAST) {
        if (hud->toast_visible) {
            px += fill_rect(osd_buf, 100, 196, 120, 26, PAL_GREEN);
        } else {
            px += fill_rect(osd_buf, 100, 196, 120, 26, PAL_TRANSPARENT);
        }
    }

    hud->hud_was_drawn = true;
    hud->dirty_mask    = FC_DIRTY_NONE;
    hud->pixels_written_last_frame = px;
    return true;
}
