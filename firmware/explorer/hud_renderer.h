#ifndef FIELDCAM_HUD_RENDERER_H
#define FIELDCAM_HUD_RENDERER_H

#include "explorer_state.h"
#include <stdbool.h>
#include <stdint.h>

#define FC_SCREEN_W  320u
#define FC_SCREEN_H  240u
#define FC_TOP_BAR_H 28u

/* Fine-grained dirty bits (44x fewer writes on isolated badge updates!) */
#define FC_DIRTY_NONE       0u
#define FC_DIRTY_TOP_BAR    (1u << 0) /* Full top bar background */
#define FC_DIRTY_BADGE      (1u << 1) /* 24x24 target thumbnail slot only (576 px) */
#define FC_DIRTY_PIPS       (1u << 2) /* 5 habitat discovery pips */
#define FC_DIRTY_BRACKETS   (1u << 3) /* 4 corner rangefinder brackets */
#define FC_DIRTY_PEEK_CARD  (1u << 4) /* Centered 2s Peek Card */
#define FC_DIRTY_TOAST      (1u << 5) /* 1.5s capture toast */
#define FC_DIRTY_ALL        0x3Fu

#define FC_PEEK_DURATION_MS  2000u
#define FC_TOAST_DURATION_MS 1500u

typedef struct {
    uint32_t dirty_mask;
    uint32_t peek_start_ms;
    uint32_t toast_start_ms;
    bool     peek_visible;
    bool     toast_visible;
    bool     active_target_has_photo;
    bool     hud_was_drawn;
    uint8_t  last_pip_mask;
    uint32_t pixels_written_last_frame;
} fc_hud_t;

void fc_hud_init(fc_hud_t *hud);
void fc_hud_set_target_has_photo(fc_hud_t *hud, bool has_photo);
void fc_hud_trigger_peek(fc_hud_t *hud, uint32_t now_ms);
void fc_hud_trigger_capture_toast(fc_hud_t *hud, uint32_t now_ms);
void fc_hud_mark_dirty(fc_hud_t *hud, uint32_t mask);

/* Repaints ONLY fine-grained dirty regions into the 320x240 8-bit OSD.
   Uses wrap-safe unsigned elapsed time (now_ms - start_ms >= duration).
   Returns true iff any region was repainted (caller should call present()). */
bool fc_hud_render(
    fc_hud_t *hud,
    const fieldcam_state_t *st,
    uint8_t *osd_buf,
    uint32_t now_ms
);

#endif /* FIELDCAM_HUD_RENDERER_H */
