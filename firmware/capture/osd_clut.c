#include "osd_clut.h"

static uint8_t clamp_u8(int32_t v) {
    if (v < 0) return 0u;
    if (v > 255) return 255u;
    return (uint8_t)v;
}

static uint8_t rgb_to_cube_index_no_key(uint8_t r, uint8_t g, uint8_t b) {
    uint8_t ri = (uint8_t)(((uint16_t)r * 5u + 127u) / 255u);
    uint8_t gi = (uint8_t)(((uint16_t)g * 5u + 127u) / 255u);
    uint8_t bi = (uint8_t)(((uint16_t)b * 5u + 127u) / 255u);
    uint8_t idx = (uint8_t)(40u + ri * 36u + gi * 6u + bi);
    /* Never emit 0x8C (140), the XYX-4M chroma key! Shift to nearest neighbour 141. */
    if (idx == 0x8Cu) {
        idx = 0x8Du;
    }
    return idx;
}

bool fc_sunlight_update(fc_sunlight_state_t *st, uint8_t avg_luma, fc_rgb8_t palette[256]) {
    if (st == NULL || palette == NULL) {
        return false;
    }
    if (!st->sunlight_active && avg_luma >= FC_SUNLIGHT_ENTER_Y) {
        st->sunlight_active = true;
        /* High-contrast outdoor Sunlight Mode CLUT: pure black/white/vivid yellow */
        palette[1]  = (fc_rgb8_t){0u, 0u, 0u};
        palette[3]  = (fc_rgb8_t){255u, 255u, 255u};
        palette[5]  = (fc_rgb8_t){255u, 224u, 0u};
        palette[11] = (fc_rgb8_t){30u, 30u, 30u};
        return true;
    }
    if (st->sunlight_active && avg_luma <= FC_SUNLIGHT_EXIT_Y) {
        st->sunlight_active = false;
        /* Warm indoor Field Journal CLUT */
        palette[1]  = (fc_rgb8_t){18u, 22u, 31u};
        palette[3]  = (fc_rgb8_t){248u, 246u, 240u};
        palette[5]  = (fc_rgb8_t){245u, 197u, 66u};
        palette[11] = (fc_rgb8_t){71u, 85u, 105u};
        return true;
    }
    return false;
}

void fc_clut_set_reticle_charge(fc_rgb8_t palette[256], uint8_t charge_pct) {
    if (charge_pct > 100u) charge_pct = 100u;
    /* Smooth ramp: muted slate (110,120,136) -> warm gold (245,197,66) -> emerald (46,204,113) */
    if (charge_pct >= 100u) {
        palette[FC_CLUT_DYN_RETICLE] = (fc_rgb8_t){46u, 204u, 113u};
    } else {
        uint16_t p = charge_pct;
        palette[FC_CLUT_DYN_RETICLE].r = (uint8_t)(110u + (135u * p) / 100u);
        palette[FC_CLUT_DYN_RETICLE].g = (uint8_t)(120u + (77u * p) / 100u);
        palette[FC_CLUT_DYN_RETICLE].b = (uint8_t)(136u - (70u * p) / 100u);
    }
}

void fc_clut_set_steady_brackets(fc_rgb8_t palette[256], bool is_steady) {
    palette[FC_CLUT_DYN_BRACKET] = is_steady
        ? (fc_rgb8_t){46u, 204u, 113u}   /* Calm solid emerald when steady */
        : (fc_rgb8_t){245u, 176u, 65u};  /* Gentle amber when shaking */
}

void fc_clut_step_discovery_shimmer(fc_rgb8_t palette[256], uint8_t frame_idx) {
    static const fc_rgb8_t SHIMMER[3] = {
        {245u, 197u, 66u},
        {255u, 245u, 190u},
        {230u, 145u, 38u}
    };
    palette[FC_CLUT_DYN_SHIMMER_0] = SHIMMER[(frame_idx + 0u) % 3u];
    palette[FC_CLUT_DYN_SHIMMER_1] = SHIMMER[(frame_idx + 1u) % 3u];
    palette[FC_CLUT_DYN_SHIMMER_2] = SHIMMER[(frame_idx + 2u) % 3u];
}

bool fc_capture_polaroid_thumb_nv21(
    uint8_t out_thumb[FC_THUMB_W * FC_THUMB_H],
    const uint8_t *y_plane,
    const uint8_t *vu_plane,
    uint16_t width,
    uint16_t height,
    uint16_t y_stride,
    uint16_t vu_stride
) {
    uint32_t ty, tx;
    if (!out_thumb || !y_plane || !vu_plane || width < FC_THUMB_W || height < FC_THUMB_H) {
        return false;
    }
    for (ty = 0u; ty < FC_THUMB_H; ++ty) {
        uint32_t sy = (ty * (uint32_t)height) / FC_THUMB_H;
        const uint8_t *y_row  = y_plane + sy * (uint32_t)y_stride;
        const uint8_t *vu_row = vu_plane + (sy >> 1u) * (uint32_t)vu_stride;
        for (tx = 0u; tx < FC_THUMB_W; ++tx) {
            uint32_t sx = (tx * (uint32_t)width) / FC_THUMB_W;
            int32_t Y = (int32_t)y_row[sx];
            int32_t V = (int32_t)vu_row[sx & ~1u] - 128;
            int32_t U = (int32_t)vu_row[(sx & ~1u) + 1u] - 128;
            /* Integer BT.601 YUV -> RGB (scaled by 256) */
            uint8_t r = clamp_u8(Y + ((359 * V) >> 8));
            uint8_t g = clamp_u8(Y - ((88 * U + 183 * V) >> 8));
            uint8_t b = clamp_u8(Y + ((454 * U) >> 8));
            out_thumb[ty * FC_THUMB_W + tx] = rgb_to_cube_index_no_key(r, g, b);
        }
    }
    return true;
}
