#include "sharpness_gate.h"

#include <string.h>

typedef char fc_gate_size_check[(sizeof(fc_sharp_gate_t) <= 32u) ? 1 : -1];

static bool validate_luma_view(const fc_luma_view_t *view) {
    size_t min_bytes;
    if (view == NULL || view->y_plane == NULL) {
        return false;
    }
    if (view->width < 4u || view->height < 4u) {
        return false;
    }
    if (view->pixel_step != 1u && view->pixel_step != 2u) {
        return false;
    }
    if (view->y_offset >= view->pixel_step) {
        return false;
    }
    if (view->y_stride < (uint32_t)view->width * (uint32_t)view->pixel_step) {
        return false;
    }
    min_bytes = (size_t)(view->height - 1u) * (size_t)view->y_stride
              + (size_t)view->width * (size_t)view->pixel_step;
    return view->y_len >= min_bytes;
}

uint32_t fc_luma_sharpness_score(const fc_luma_view_t *view,
                                 uint8_t sample_step,
                                 uint8_t noise_floor)
{
    uint32_t step, pstep, y_off;
    uint32_t x0, x1, y0, y1;
    uint32_t y, x;
    uint32_t sum = 0u;

    if (!validate_luma_view(view)) {
        return 0u;
    }

    pstep = (uint32_t)view->pixel_step;
    y_off = (uint32_t)view->y_offset;
    step  = (sample_step == 0u) ? 4u : (uint32_t)sample_step;

    x0 = (uint32_t)view->width >> 2u;
    x1 = (uint32_t)view->width - x0;
    y0 = (uint32_t)view->height >> 2u;
    y1 = (uint32_t)view->height - y0;

    if (x0 < 1u) { x0 = 1u; }
    if (y0 < 1u) { y0 = 1u; }
    if (x1 > (uint32_t)view->width - 1u)  { x1 = (uint32_t)view->width - 1u; }
    if (y1 > (uint32_t)view->height - 1u) { y1 = (uint32_t)view->height - 1u; }

    for (y = y0; y < y1; y += step) {
        const uint8_t *row_up  = view->y_plane + (size_t)(y - 1u) * view->y_stride + y_off;
        const uint8_t *row_cur = view->y_plane + (size_t)y        * view->y_stride + y_off;
        const uint8_t *row_dn  = view->y_plane + (size_t)(y + 1u) * view->y_stride + y_off;

        for (x = x0; x < x1; x += step) {
            uint32_t col = x * pstep;
            int32_t  c   = (int32_t)row_cur[col];
            int32_t  lap = (int32_t)row_up[col]
                         + (int32_t)row_dn[col]
                         + (int32_t)row_cur[col - pstep]
                         + (int32_t)row_cur[col + pstep]
                         - (c << 2);
            uint32_t abs_lap = (lap < 0) ? (uint32_t)(-lap) : (uint32_t)lap;

            if (abs_lap > (uint32_t)noise_floor) {
                uint32_t v = (abs_lap - (uint32_t)noise_floor) >> 2u;
                sum += v * v;
            }
        }
    }
    return sum;
}

void fc_sharp_gate_begin(fc_sharp_gate_t *gate,
                         uint32_t now_ms,
                         uint8_t max_frames,
                         uint16_t settle_ms,
                         uint16_t timeout_ms,
                         uint8_t has_scratch_buf)
{
    if (gate == NULL) {
        return;
    }
    gate->start_ms        = now_ms;
    gate->best_score      = 0u;
    gate->prev_score      = 0u;
    gate->settle_ms       = settle_ms;
    gate->timeout_ms      = timeout_ms;
    gate->max_frames      = (max_frames == 0u) ? 1u : max_frames;
    gate->seen_frames     = 0u;
    gate->has_scratch_buf = (has_scratch_buf != 0u) ? 1u : 0u;
    gate->has_saved       = 0u;
    gate->noise_floor     = 6u;
    gate->sample_step     = 4u;
}

fc_gate_action_t fc_sharp_gate_feed(fc_sharp_gate_t *gate,
                                    const fc_luma_view_t *view,
                                    uint32_t now_ms)
{
    uint32_t elapsed_ms;
    uint32_t score;
    uint8_t  is_last;

    if (gate == NULL) {
        return FC_GATE_COMMIT_CURRENT;
    }

    elapsed_ms = now_ms - gate->start_ms;
    score = fc_luma_sharpness_score(view, gate->sample_step, gate->noise_floor);
    gate->seen_frames++;

    is_last = (gate->seen_frames >= gate->max_frames)
           || (elapsed_ms >= (uint32_t)gate->timeout_ms);

    if (gate->has_scratch_buf) {
        if (!gate->has_saved || score > gate->best_score) {
            gate->best_score = score;
            gate->has_saved  = 1u;
            return is_last ? FC_GATE_COMMIT_CURRENT : FC_GATE_SAVE_CANDIDATE;
        }
        return is_last ? FC_GATE_COMMIT_SAVED : FC_GATE_WAIT;
    }

    if (elapsed_ms < (uint32_t)gate->settle_ms && !is_last) {
        if (score > gate->best_score) {
            gate->best_score = score;
        }
        gate->prev_score = score;
        return FC_GATE_WAIT;
    }

    if (is_last || score >= gate->best_score) {
        gate->best_score = score;
        gate->prev_score = score;
        return FC_GATE_COMMIT_CURRENT;
    }

    gate->prev_score = score;
    return FC_GATE_WAIT;
}

void fc_shake_init(fc_shake_detector_t *sd) {
    if (sd != NULL) {
        memset(sd, 0, sizeof(*sd));
    }
}

bool fc_shake_update(fc_shake_detector_t *sd, const fc_luma_view_t *view) {
    uint8_t  cur_sig[FC_SHAKE_POINTS];
    uint32_t sum_y = 0u;
    uint32_t sad   = 0u;
    uint32_t gy, gx, idx = 0u;

    if (sd == NULL || !validate_luma_view(view)) {
        return false;
    }

    for (gy = 0u; gy < FC_SHAKE_GRID_H; ++gy) {
        uint32_t py = ((gy * 2u + 1u) * (uint32_t)view->height) / (FC_SHAKE_GRID_H * 2u);
        const uint8_t *row = view->y_plane + (size_t)py * view->y_stride + view->y_offset;
        for (gx = 0u; gx < FC_SHAKE_GRID_W; ++gx) {
            uint32_t px = ((gx * 2u + 1u) * (uint32_t)view->width) / (FC_SHAKE_GRID_W * 2u);
            uint8_t yv = row[px * (uint32_t)view->pixel_step];
            cur_sig[idx] = yv;
            sum_y += yv;
            if (sd->has_prev) {
                int32_t diff = (int32_t)yv - (int32_t)sd->prev_sig[idx];
                sad += (diff < 0) ? (uint32_t)(-diff) : (uint32_t)diff;
            }
            idx++;
        }
    }

    memcpy(sd->prev_sig, cur_sig, FC_SHAKE_POINTS);
    sd->avg_luma = (uint8_t)(sum_y / FC_SHAKE_POINTS);
    if (!sd->has_prev) {
        sd->has_prev  = true;
        sd->last_sad  = 0xFFFFu;
        sd->is_steady = false;
    } else {
        sd->last_sad  = (sad > 0xFFFFu) ? 0xFFFFu : (uint16_t)sad;
        sd->is_steady = (sd->last_sad <= FC_SHAKE_STEADY_SAD_MAX);
    }
    return sd->is_steady;
}
