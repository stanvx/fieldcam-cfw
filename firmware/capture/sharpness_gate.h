#ifndef FC_SHARPNESS_GATE_H
#define FC_SHARPNESS_GATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const uint8_t *y_plane;   /* Borrowed preview luma plane */
    size_t         y_len;     /* Valid byte length of y_plane */
    uint32_t       y_stride;  /* Bytes per row (>= width * pixel_step) */
    uint16_t       width;
    uint16_t       height;
    uint8_t        pixel_step; /* 1 for NV21/NV12/I420, 2 for YUYV/UYVY */
    uint8_t        y_offset;   /* 0 for NV21/YUYV, 1 for UYVY */
} fc_luma_view_t;

typedef enum {
    FC_GATE_WAIT           = 0,
    FC_GATE_SAVE_CANDIDATE = 1,
    FC_GATE_COMMIT_CURRENT = 2,
    FC_GATE_COMMIT_SAVED   = 3
} fc_gate_action_t;

typedef struct {
    uint32_t start_ms;
    uint32_t best_score;
    uint32_t prev_score;
    uint16_t settle_ms;       /* Observe initial button-press jolt (e.g. 60 ms) */
    uint16_t timeout_ms;      /* Hard deadline so shutter never stalls (e.g. 160 ms) */
    uint8_t  max_frames;      /* Max frames to inspect (e.g. 5) */
    uint8_t  seen_frames;
    uint8_t  has_scratch_buf; /* 0 = zero-copy peak gate, 1 = best-of-N with copy */
    uint8_t  has_saved;
    uint8_t  noise_floor;     /* Deadzone in Laplacian units (recommended: 6..8) */
    uint8_t  sample_step;     /* Spatial stride in pixels (recommended: 4) */
} fc_sharp_gate_t;

/* 48-byte (8x6) frame-to-frame shake detector (<500 cycles on 100 MHz OR1K) */
#define FC_SHAKE_GRID_W 8u
#define FC_SHAKE_GRID_H 6u
#define FC_SHAKE_POINTS 48u
#define FC_SHAKE_STEADY_SAD_MAX 240u /* <= 5 LSB avg diff across 48 points -> steady */

typedef struct {
    uint8_t  prev_sig[FC_SHAKE_POINTS];
    uint16_t last_sad;
    uint8_t  avg_luma;
    bool     has_prev;
    bool     is_steady;
} fc_shake_detector_t;

/* Integer center-ROI Laplacian energy. Returns 0 on invalid view. */
uint32_t fc_luma_sharpness_score(const fc_luma_view_t *view,
                                 uint8_t sample_step,
                                 uint8_t noise_floor);

void fc_sharp_gate_begin(fc_sharp_gate_t *gate,
                         uint32_t now_ms,
                         uint8_t max_frames,
                         uint16_t settle_ms,
                         uint16_t timeout_ms,
                         uint8_t has_scratch_buf);

fc_gate_action_t fc_sharp_gate_feed(fc_sharp_gate_t *gate,
                                    const fc_luma_view_t *view,
                                    uint32_t now_ms);

/* 48-byte shake detector (also outputs avg_luma for Sunlight Mode CLUT!) */
void fc_shake_init(fc_shake_detector_t *sd);
bool fc_shake_update(fc_shake_detector_t *sd, const fc_luma_view_t *view);

#endif /* FC_SHARPNESS_GATE_H */
