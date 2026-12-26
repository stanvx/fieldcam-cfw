#ifndef FC_OSD_CLUT_H
#define FC_OSD_CLUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Reserved dynamic CLUT slots (indices 20..25 in unified 256-color palette)
   for zero-framebuffer-write UI animations and Sunlight Mode swapping. */
#define FC_CLUT_DYN_RETICLE   20u /* Color Lab charge ramp */
#define FC_CLUT_DYN_BRACKET   21u /* Steady green vs shake amber brackets */
#define FC_CLUT_DYN_HOLD      22u /* 3s Parent Gatekeeper hold pulse */
#define FC_CLUT_DYN_SHIMMER_0 23u /* Discovery celebration shimmer */
#define FC_CLUT_DYN_SHIMMER_1 24u
#define FC_CLUT_DYN_SHIMMER_2 25u

#define FC_SUNLIGHT_ENTER_Y   175u
#define FC_SUNLIGHT_EXIT_Y    145u

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} fc_rgb8_t;

typedef struct {
    bool sunlight_active;
} fc_sunlight_state_t;

/* Hysteresis-gated Sunlight Mode CLUT swap (0 framebuffer writes!).
   Returns true when mode transitioned and caller should push palette[1..13]. */
bool fc_sunlight_update(fc_sunlight_state_t *st, uint8_t avg_luma, fc_rgb8_t palette[256]);

/* Zero-write CLUT animation helpers (updates 1..3 palette entries only) */
void fc_clut_set_reticle_charge(fc_rgb8_t palette[256], uint8_t charge_pct);
void fc_clut_set_steady_brackets(fc_rgb8_t palette[256], bool is_steady);
void fc_clut_step_discovery_shimmer(fc_rgb8_t palette[256], uint8_t frame_idx);

/* Zero-decode 40x30 Polaroid thumbnail straight from borrowed NV21 preview.
   Quantizes into 216-color cube (40..255), skipping 0x8C chroma key! */
#define FC_THUMB_W 40u
#define FC_THUMB_H 30u

bool fc_capture_polaroid_thumb_nv21(
    uint8_t out_thumb[FC_THUMB_W * FC_THUMB_H],
    const uint8_t *y_plane,
    const uint8_t *vu_plane,
    uint16_t width,
    uint16_t height,
    uint16_t y_stride,
    uint16_t vu_stride
);

#endif /* FC_OSD_CLUT_H */
