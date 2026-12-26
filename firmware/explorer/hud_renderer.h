#ifndef FIELDCAM_HUD_RENDERER_H
#define FIELDCAM_HUD_RENDERER_H

#include "explorer_state.h"
#include <stdbool.h>
#include <stdint.h>

#define FC_SCREEN_W 320u
#define FC_SCREEN_H 240u
#define FC_TOP_BAR_H 28u

#define FC_DIRTY_NONE       0u
#define FC_DIRTY_TOP_BAR    (1u << 0)
#define FC_DIRTY_BRACKETS   (1u << 1)
#define FC_DIRTY_PEEK_CARD  (1u << 2)
#define FC_DIRTY_TOAST      (1u << 3)
#define FC_DIRTY_ALL        0x0Fu

#define FC_PEEK_DURATION_MS  2000u
#define FC_TOAST_DURATION_MS 1500u

typedef struct {
    uint32_t dirty_mask;
    uint32_t peek_until_ms;
    uint32_t toast_until_ms;
    bool     peek_visible;
    bool     toast_visible;
    bool     active_target_has_photo; /* False when SD lacks a real photo -> omit image cleanly */
    uint32_t pixels_written_last_frame;
} fc_hud_t;

void fc_hud_init(fc_hud_t *hud);
void fc_hud_set_target_has_photo(fc_hud_t *hud, bool has_photo);
void fc_hud_trigger_peek(fc_hud_t *hud, uint32_t now_ms);
void fc_hud_trigger_capture_toast(fc_hud_t *hud, uint32_t now_ms);
void fc_hud_mark_dirty(fc_hud_t *hud, uint32_t mask);

/* Updates timers and repaints ONLY dirty regions into the 320x240 8-bit OSD.
   Returns true if any region was repainted (caller should call s->present()). */
bool fc_hud_render(
    fc_hud_t *hud,
    const fieldcam_state_t *st,
    uint8_t *osd_buf,
    uint32_t now_ms
);

#endif /* FIELDCAM_HUD_RENDERER_H */
