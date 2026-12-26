#ifndef FIELDCAM_COLOR_ENGINE_H
#define FIELDCAM_COLOR_ENGINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Bulletproof color buckets for cheap Bayer CMOS sensors (GC0310 / AX329x).
   Purple, Brown, and Teal are intentionally excluded from direct sensing
   (Purple is crafted via Color Alchemy: BLUE + RED). */
typedef enum {
    FC_COL_NONE   = 0,
    FC_COL_RED    = 1, /* Tier 1: Rock solid */
    FC_COL_YELLOW = 2, /* Tier 1: Rock solid */
    FC_COL_GREEN  = 3, /* Tier 1: Rock solid */
    FC_COL_BLUE   = 4, /* Tier 1: Rock solid */
    FC_COL_ORANGE = 5, /* Tier 2: Secondary */
    FC_COL_PINK   = 6, /* Tier 2: Secondary */
    FC_COL_DARK   = 7, /* Luminance gated (Y < 28) */
    FC_COL_BRIGHT = 8, /* Luminance gated (Y > 235) */
    FC_COL_COUNT  = 9
} fc_color_t;

typedef enum {
    FC_LIGHT_DAYLIGHT = 0,
    FC_LIGHT_INDOOR   = 1
} fc_lighting_t;

typedef enum {
    FC_ALCHEMY_NONE   = 0,
    FC_ALCHEMY_ORANGE = 1, /* RED + YELLOW */
    FC_ALCHEMY_GREEN  = 2, /* BLUE + YELLOW */
    FC_ALCHEMY_PINK   = 3, /* RED + BRIGHT */
    FC_ALCHEMY_PURPLE = 4  /* BLUE + RED */
} fc_alchemy_result_t;

#define FC_ROI_GRID_N        8u
#define FC_ROI_SAMPLE_COUNT  64u
#define FC_MATCH_VOTES_MIN   30u /* >45% of 64 pixels -> charge up */
#define FC_HOLD_VOTES_MIN    18u /* 18..29 -> hold steady (anti-flicker) */
#define FC_SHADOW_Y_MIN      42u /* avg_y below this triggers shadow/pull-back hint */

typedef struct {
    fc_color_t dominant;       /* Live "What I See" inner dot color */
    uint8_t    dominant_votes; /* 0..64 */
    uint8_t    votes[FC_COL_COUNT];
    uint8_t    avg_y;          /* Average ROI luminance */
    bool       too_dark;       /* True -> show sun/pull-back hint */
} fc_roi_scan_t;

typedef struct {
    fc_color_t target;
    uint8_t    charge;         /* 0..100 leaky integrator */
    bool       locked;         /* True when charge == 100 */
    fc_color_t seen_color;     /* Last live "What I See" dot */
    bool       too_dark;
} fc_color_meter_t;

/* 3-cycle YUV pixel classifier using 256-byte LUT: (u & 0xF0) | (v >> 4) */
fc_color_t fc_classify_yuv_pixel(uint8_t y, uint8_t u, uint8_t v, fc_lighting_t lighting);

/* Sparse 8x8 (64-pixel) bucket voting over a planar/packed center ROI sample array.
   Each sample is 3 bytes: [Y, U, V]. Zero floats, zero muddy averaging. */
void fc_scan_roi_64(
    const uint8_t yuv_samples[FC_ROI_SAMPLE_COUNT * 3],
    fc_lighting_t lighting,
    fc_roi_scan_t *out
);

/* Direct zero-copy 8x8 ROI sampler over a borrowed NV21 preview frame.
   Samples center 25% ROI without copying the frame; selects LUT once per scan. */
void fc_scan_nv21_roi_64(
    const uint8_t *y_plane,
    const uint8_t *vu_plane,
    uint16_t width,
    uint16_t height,
    uint16_t y_stride,
    uint16_t vu_stride,
    fc_lighting_t lighting,
    fc_roi_scan_t *out
);

/* Leaky-integrator charge meter (0..100). Returns true on rising lock-on edge. */
void fc_color_meter_init(fc_color_meter_t *m, fc_color_t target);
bool fc_color_meter_update(fc_color_meter_t *m, const fc_roi_scan_t *scan);

/* Color Alchemy physical mixing lab */
fc_alchemy_result_t fc_alchemy_mix(fc_color_t a, fc_color_t b);

/* Paint-by-World: copy live texture pixels through a 1-bit shape mask into poster buffer */
void fc_paint_by_world_apply_mask(
    uint8_t *poster_buf,
    const uint8_t *live_tex,
    const uint8_t *bitmask,
    size_t pixel_count
);

#endif /* FIELDCAM_COLOR_ENGINE_H */
