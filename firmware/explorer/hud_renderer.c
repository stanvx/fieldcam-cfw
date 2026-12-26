#include "hud_renderer.h"

#include <string.h>

/* Palette indices matching tools/assets/generate_sprites.py */
#define PAL_TRANSPARENT 0u
#define PAL_INK         1u
#define PAL_WHITE       2u
#define PAL_GREEN       5u
#define PAL_GOLD        6u
#define PAL_SLATE       14u

static uint32_t fill_rect(
    uint8_t *osd, uint32_t x0, uint32_t y0, uint32_t w, uint32_t h, uint8_t color
) {
    uint32_t written = 0;
    for (uint32_t y = y0; y < y0 + h && y < FC_SCREEN_H; ++y) {
        uint8_t *row = osd + y * FC_SCREEN_W + x0;
        uint32_t span = (x0 + w <= FC_SCREEN_W) ? w : (FC_SCREEN_W - x0);
        memset(row, color, span);
        written += span;
    }
    return written;
}

void fc_hud_init(fc_hud_t *hud) {
    memset(hud, 0, sizeof(*hud));
    hud->dirty_mask = FC_DIRTY_TOP_BAR | FC_DIRTY_BRACKETS;
}

void fc_hud_set_target_has_photo(fc_hud_t *hud, bool has_photo) {
    if (hud->active_target_has_photo != has_photo) {
        hud->active_target_has_photo = has_photo;
        hud->dirty_mask |= (FC_DIRTY_TOP_BAR | FC_DIRTY_PEEK_CARD);
    }
}

void fc_hud_trigger_peek(fc_hud_t *hud, uint32_t now_ms) {
    hud->peek_visible  = true;
    hud->peek_until_ms = now_ms + FC_PEEK_DURATION_MS;
    hud->dirty_mask |= FC_DIRTY_PEEK_CARD;
}

void fc_hud_trigger_capture_toast(fc_hud_t *hud, uint32_t now_ms) {
    hud->toast_visible  = true;
    hud->toast_until_ms = now_ms + FC_TOAST_DURATION_MS;
    hud->dirty_mask |= (FC_DIRTY_TOAST | FC_DIRTY_TOP_BAR);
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
    hud->pixels_written_last_frame = 0;

    /* Expire timed overlays cleanly */
    if (hud->peek_visible && now_ms >= hud->peek_until_ms) {
        hud->peek_visible = false;
        hud->dirty_mask |= FC_DIRTY_PEEK_CARD;
    }
    if (hud->toast_visible && now_ms >= hud->toast_until_ms) {
        hud->toast_visible = false;
        hud->dirty_mask |= FC_DIRTY_TOAST;
    }

    if (hud->dirty_mask == FC_DIRTY_NONE) {
        return false; /* Zero work on idle viewfinder frames! */
    }

    uint32_t px = 0;

    /* Point-and-shoot mode keeps viewfinder 100% clear */
    if (st->camera_mode == FC_MODE_POINT_AND_SHOOT || !st->hud_enabled) {
        px += fill_rect(osd_buf, 0, 0, FC_SCREEN_W, FC_TOP_BAR_H, PAL_TRANSPARENT);
        px += fill_rect(osd_buf, 112, 72, 96, 96, PAL_TRANSPARENT);
        hud->dirty_mask = FC_DIRTY_NONE;
        hud->pixels_written_last_frame = px;
        return true;
    }

    if (hud->dirty_mask & FC_DIRTY_TOP_BAR) {
        px += fill_rect(osd_buf, 0, 0, FC_SCREEN_W, FC_TOP_BAR_H, PAL_INK);
        /* Only paint the 24x24 photo thumbnail slot if a real photo card exists on SD.
           When absent, omit the image cleanly so no ugly placeholder is ever shown. */
        if (hud->active_target_has_photo) {
            px += fill_rect(osd_buf, 6, 2, 24, 24, PAL_WHITE);
        }
        /* 5 habitat collection pips on the right (gold = discovered in Field Dex) */
        for (uint32_t i = 0; i < FC_PACK_TARGETS; ++i) {
            uint8_t entry_id = (uint8_t)(st->active_pack_idx * FC_PACK_TARGETS + i);
            bool caught = fc_state_is_dex_caught(st, entry_id);
            uint32_t sx = 216u + i * 20u;
            px += fill_rect(osd_buf, sx, 6, 14, 14, caught ? PAL_GOLD : PAL_SLATE);
        }
    }

    if (hud->dirty_mask & FC_DIRTY_BRACKETS) {
        /* 4 subtle corner rangefinder brackets leaving ~85% of live feed open */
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
        if (hud->peek_visible) {
            if (hud->active_target_has_photo) {
                /* Full Polaroid / Field Photo Card (photo + bold sight-word footer) */
                px += fill_rect(osd_buf, 108, 62, 104, 116, PAL_INK);
                px += fill_rect(osd_buf, 110, 64, 100, 112, PAL_WHITE);
                px += fill_rect(osd_buf, 128, 72, 64, 64, PAL_GOLD);
            } else {
                /* Clean compact label-only card when SD has no photo for this item */
                px += fill_rect(osd_buf, 96, 94, 128, 52, PAL_INK);
                px += fill_rect(osd_buf, 98, 96, 124, 48, PAL_WHITE);
            }
        } else {
            px += fill_rect(osd_buf, 96, 62, 128, 116, PAL_TRANSPARENT);
        }
    }

    if (hud->dirty_mask & FC_DIRTY_TOAST) {
        if (hud->toast_visible) {
            px += fill_rect(osd_buf, 100, 196, 120, 26, PAL_GREEN);
        } else {
            px += fill_rect(osd_buf, 100, 196, 120, 26, PAL_TRANSPARENT);
        }
    }

    hud->dirty_mask = FC_DIRTY_NONE;
    hud->pixels_written_last_frame = px;
    return true;
}
