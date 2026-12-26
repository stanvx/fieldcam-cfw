#include "color_engine.h"
#include "uv_lut.h"

#include <string.h>

fc_color_t fc_classify_yuv_pixel(uint8_t y, uint8_t u, uint8_t v, fc_lighting_t lighting) {
    if (y < 28u) {
        return FC_COL_DARK;
    }
    if (y > 235u) {
        return FC_COL_BRIGHT;
    }
    const uint8_t *lut = (lighting == FC_LIGHT_INDOOR) ? FC_UV_LUT_INDOOR : FC_UV_LUT_DAYLIGHT;
    return (fc_color_t)lut[(u & 0xF0u) | (v >> 4u)];
}

void fc_scan_roi_64(
    const uint8_t yuv_samples[FC_ROI_SAMPLE_COUNT * 3],
    fc_lighting_t lighting,
    fc_roi_scan_t *out
) {
    memset(out, 0, sizeof(*out));
    const uint8_t *lut = (lighting == FC_LIGHT_INDOOR) ? FC_UV_LUT_INDOOR : FC_UV_LUT_DAYLIGHT;
    uint32_t y_sum = 0;

    for (uint32_t i = 0; i < FC_ROI_SAMPLE_COUNT; ++i) {
        uint8_t y = yuv_samples[i * 3u + 0u];
        uint8_t u = yuv_samples[i * 3u + 1u];
        uint8_t v = yuv_samples[i * 3u + 2u];
        y_sum += y;
        fc_color_t c = (y < 28u) ? FC_COL_DARK
                     : (y > 235u) ? FC_COL_BRIGHT
                     : (fc_color_t)lut[(u & 0xF0u) | (v >> 4u)];
        out->votes[c]++;
    }

    out->avg_y    = (uint8_t)(y_sum / FC_ROI_SAMPLE_COUNT);
    out->too_dark = (out->avg_y < FC_SHADOW_Y_MIN);

    fc_color_t best = FC_COL_NONE;
    uint8_t best_votes = 0;
    for (uint32_t c = 1u; c < FC_COL_COUNT; ++c) {
        if (out->votes[c] > best_votes) {
            best_votes = out->votes[c];
            best = (fc_color_t)c;
        }
    }
    if (best_votes >= FC_HOLD_VOTES_MIN) {
        out->dominant       = best;
        out->dominant_votes = best_votes;
    } else {
        out->dominant       = FC_COL_NONE;
        out->dominant_votes = 0;
    }
}

void fc_scan_nv21_roi_64(
    const uint8_t *y_plane,
    const uint8_t *vu_plane,
    uint16_t width,
    uint16_t height,
    uint16_t y_stride,
    uint16_t vu_stride,
    fc_lighting_t lighting,
    fc_roi_scan_t *out
) {
    memset(out, 0, sizeof(*out));
    if (!y_plane || !vu_plane || width < 16u || height < 16u) {
        return;
    }
    const uint8_t *lut = (lighting == FC_LIGHT_INDOOR) ? FC_UV_LUT_INDOOR : FC_UV_LUT_DAYLIGHT;
    uint32_t x0 = (uint32_t)width * 3u / 8u;
    uint32_t y0 = (uint32_t)height * 3u / 8u;
    uint32_t dx = (uint32_t)width / 32u;
    uint32_t dy = (uint32_t)height / 32u;
    if (dx == 0u) dx = 1u;
    if (dy == 0u) dy = 1u;

    uint32_t y_sum = 0u;
    for (uint32_t gy = 0u; gy < FC_ROI_GRID_N; ++gy) {
        uint32_t py = y0 + gy * dy;
        const uint8_t *y_row  = y_plane + py * y_stride;
        const uint8_t *vu_row = vu_plane + (py >> 1u) * vu_stride;
        for (uint32_t gx = 0u; gx < FC_ROI_GRID_N; ++gx) {
            uint32_t px = x0 + gx * dx;
            uint8_t y = y_row[px];
            uint32_t uv_x = px & ~1u;
            uint8_t v = vu_row[uv_x];
            uint8_t u = vu_row[uv_x + 1u];
            y_sum += y;
            fc_color_t c = (y < 28u) ? FC_COL_DARK
                         : (y > 235u) ? FC_COL_BRIGHT
                         : (fc_color_t)lut[(u & 0xF0u) | (v >> 4u)];
            out->votes[c]++;
        }
    }

    out->avg_y    = (uint8_t)(y_sum / FC_ROI_SAMPLE_COUNT);
    out->too_dark = (out->avg_y < FC_SHADOW_Y_MIN);

    fc_color_t best = FC_COL_NONE;
    uint8_t best_votes = 0u;
    for (uint32_t c = 1u; c < FC_COL_COUNT; ++c) {
        if (out->votes[c] > best_votes) {
            best_votes = out->votes[c];
            best = (fc_color_t)c;
        }
    }
    if (best_votes >= FC_HOLD_VOTES_MIN) {
        out->dominant       = best;
        out->dominant_votes = best_votes;
    }
}

void fc_color_meter_init(fc_color_meter_t *m, fc_color_t target) {
    memset(m, 0, sizeof(*m));
    m->target = target;
}

bool fc_color_meter_update(fc_color_meter_t *m, const fc_roi_scan_t *scan) {
    m->seen_color = scan->dominant;
    m->too_dark   = scan->too_dark;

    uint8_t target_votes = (m->target < FC_COL_COUNT) ? scan->votes[m->target] : 0u;
    bool was_locked = m->locked;

    if (target_votes >= FC_MATCH_VOTES_MIN) {
        m->charge = (m->charge + 6u >= 100u) ? 100u : (uint8_t)(m->charge + 6u);
    } else if (target_votes >= FC_HOLD_VOTES_MIN) {
        /* Hold band: prevents frustrating flicker on noisy frames */
    } else {
        m->charge = (m->charge <= 4u) ? 0u : (uint8_t)(m->charge - 4u);
    }

    m->locked = (m->charge == 100u);
    return (!was_locked && m->locked);
}

fc_alchemy_result_t fc_alchemy_mix(fc_color_t a, fc_color_t b) {
    if ((a == FC_COL_RED && b == FC_COL_YELLOW) || (a == FC_COL_YELLOW && b == FC_COL_RED)) {
        return FC_ALCHEMY_ORANGE;
    }
    if ((a == FC_COL_BLUE && b == FC_COL_YELLOW) || (a == FC_COL_YELLOW && b == FC_COL_BLUE)) {
        return FC_ALCHEMY_GREEN;
    }
    if ((a == FC_COL_RED && b == FC_COL_BRIGHT) || (a == FC_COL_BRIGHT && b == FC_COL_RED)) {
        return FC_ALCHEMY_PINK;
    }
    if ((a == FC_COL_BLUE && b == FC_COL_RED) || (a == FC_COL_RED && b == FC_COL_BLUE)) {
        return FC_ALCHEMY_PURPLE;
    }
    return FC_ALCHEMY_NONE;
}

void fc_paint_by_world_apply_mask(
    uint8_t *poster_buf,
    const uint8_t *live_tex,
    const uint8_t *bitmask,
    size_t pixel_count
) {
    size_t i = 0u;
    size_t full_bytes = pixel_count >> 3u;
    for (size_t b = 0u; b < full_bytes; ++b, i += 8u) {
        uint8_t bits = bitmask[b];
        if (bits == 0x00u) {
            continue;
        }
        if (bits == 0xFFu) {
            memcpy(poster_buf + i, live_tex + i, 8u);
            continue;
        }
        for (uint8_t k = 0u; k < 8u; ++k) {
            uint8_t m = (uint8_t)(0u - ((bits >> k) & 1u));
            poster_buf[i + k] = (uint8_t)((poster_buf[i + k] & (uint8_t)~m) | (live_tex[i + k] & m));
        }
    }
    for (; i < pixel_count; ++i) {
        if (bitmask[i >> 3u] & (uint8_t)(1u << (i & 7u))) {
            poster_buf[i] = live_tex[i];
        }
    }
}
