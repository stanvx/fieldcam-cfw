#include "dqt_vga.h"
#include "osd_clut.h"
#include "sharpness_gate.h"
#include "synth_audio.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_dqt_tables_and_scaling(void) {
    assert(FC_DQT_VGA_LUMA_ZZ[0] == 3u);
    assert(FC_DQT_VGA_LUMA_ZZ[63] == 38u);
    assert(FC_DQT_VGA_CHROMA_ZZ[0] == 4u);
    assert(FC_DQT_VGA_CHROMA_ZZ[63] == 64u);

    uint8_t scaled[64];
    fc_dqt_scale(scaled, FC_DQT_VGA_LUMA_ZZ, 5u, 4u); /* 1.25x */
    assert(scaled[0] == 4u);
    assert(scaled[63] == 48u);
}

static void test_blur_discrimination_and_noise_rejection(void) {
    static uint8_t sharp[640 * 480];
    static uint8_t blurred[640 * 480];
    static uint8_t noisy[640 * 480];

    /* 1. High-contrast checkerboard vs 3x3 box blur */
    for (uint32_t y = 0; y < 480; ++y) {
        for (uint32_t x = 0; x < 640; ++x) {
            sharp[y * 640 + x] = (((x >> 2) ^ (y >> 2)) & 1u) ? 220u : 30u;
            noisy[y * 640 + x] = (uint8_t)(128u + (((x + y) & 1u) ? 1u : 0u));
        }
    }
    memcpy(blurred, sharp, sizeof(blurred));
    for (uint32_t y = 1; y < 479; ++y) {
        for (uint32_t x = 1; x < 639; ++x) {
            uint32_t s = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    s += sharp[(y + (uint32_t)dy) * 640 + (x + (uint32_t)dx)];
                }
            }
            blurred[y * 640 + x] = (uint8_t)(s / 9u);
        }
    }

    fc_luma_view_t v_sharp   = {sharp,   sizeof(sharp),   640, 640, 480, 1, 0};
    fc_luma_view_t v_blurred = {blurred, sizeof(blurred), 640, 640, 480, 1, 0};
    fc_luma_view_t v_noisy   = {noisy,   sizeof(noisy),   640, 640, 480, 1, 0};

    uint32_t s_sharp = fc_luma_sharpness_score(&v_sharp, 4u, 6u);
    uint32_t s_blur  = fc_luma_sharpness_score(&v_blurred, 4u, 6u);
    uint32_t s_noise = fc_luma_sharpness_score(&v_noisy, 4u, 6u);

    assert(s_sharp > 0u);
    assert(s_sharp > s_blur * 4u);
    assert(s_noise == 0u);
}

static void test_stride_and_packed_yuv_parity(void) {
    /* Compare NV21 (stride=672), YUYV (stride=1280, off=0), UYVY (stride=1280, off=1) */
    static uint8_t nv21[672 * 64];
    static uint8_t yuyv[1280 * 64];
    static uint8_t uyvy[1280 * 64];
    memset(nv21, 0xAA, sizeof(nv21));
    memset(yuyv, 0x80, sizeof(yuyv));
    memset(uyvy, 0x80, sizeof(uyvy));

    for (uint32_t y = 0; y < 64; ++y) {
        for (uint32_t x = 0; x < 640; ++x) {
            uint8_t lv = (uint8_t)(((x * 7u + y * 13u) & 0x7Fu) + 40u);
            nv21[y * 672 + x]          = lv;
            yuyv[y * 1280 + x * 2]     = lv;
            uyvy[y * 1280 + x * 2 + 1] = lv;
        }
    }

    fc_luma_view_t v_nv21 = {nv21, sizeof(nv21),  672, 640, 64, 1, 0};
    fc_luma_view_t v_yuyv = {yuyv, sizeof(yuyv), 1280, 640, 64, 2, 0};
    fc_luma_view_t v_uyvy = {uyvy, sizeof(uyvy), 1280, 640, 64, 2, 1};

    uint32_t s1 = fc_luma_sharpness_score(&v_nv21, 4u, 6u);
    uint32_t s2 = fc_luma_sharpness_score(&v_yuyv, 4u, 6u);
    uint32_t s3 = fc_luma_sharpness_score(&v_uyvy, 4u, 6u);
    assert(s1 > 0u && s1 == s2 && s2 == s3);
}

static void test_gate_timer_wraparound_and_shake_detector(void) {
    static uint8_t frame_a[64 * 64];
    static uint8_t frame_b[64 * 64];
    for (uint32_t y = 0; y < 64; ++y) {
        for (uint32_t x = 0; x < 64; ++x) {
            frame_a[y * 64 + x] = (x & 1u) ? 200u : 50u;
            frame_b[y * 64 + x] = (x & 1u) ? 50u : 200u; /* Shifted! */
        }
    }
    fc_luma_view_t va = {frame_a, sizeof(frame_a), 64, 64, 64, 1, 0};
    fc_luma_view_t vb = {frame_b, sizeof(frame_b), 64, 64, 64, 1, 0};

    /* Zero-copy timer wraparound across UINT32_MAX - 40 */
    fc_sharp_gate_t gate;
    fc_sharp_gate_begin(&gate, 0xFFFFFFFFu - 40u, 5u, 60u, 160u, 0u);
    assert(fc_sharp_gate_feed(&gate, &va, 0xFFFFFFFFu - 10u) == FC_GATE_WAIT); /* 30ms < 60ms settle */
    assert(fc_sharp_gate_feed(&gate, &va, 20u) == FC_GATE_COMMIT_CURRENT);    /* 61ms >= 60ms & >= best */

    /* 48-byte shake detector */
    fc_shake_detector_t sd;
    fc_shake_init(&sd);
    assert(!fc_shake_update(&sd, &va)); /* First frame establishes baseline */
    assert(fc_shake_update(&sd, &va));  /* Identical frame -> SAD=0 -> steady */
    assert(sd.last_sad == 0u);
    assert(!fc_shake_update(&sd, &vb)); /* Shifted frame -> high SAD -> shaking */
    assert(sd.last_sad > FC_SHAKE_STEADY_SAD_MAX);
}

static void test_clut_sunlight_polaroid_synth_and_sd_cache(void) {
    fc_rgb8_t pal[256];
    memset(pal, 0, sizeof(pal));

    /* Sunlight Mode hysteresis */
    fc_sunlight_state_t sun = {false};
    assert(!fc_sunlight_update(&sun, 160u, pal));
    assert(fc_sunlight_update(&sun, 180u, pal));
    assert(sun.sunlight_active);
    assert(!fc_sunlight_update(&sun, 155u, pal)); /* Hysteresis prevents flicker */
    assert(fc_sunlight_update(&sun, 140u, pal));
    assert(!sun.sunlight_active);

    /* Zero-write CLUT dynamic slots */
    fc_clut_set_reticle_charge(pal, 100u);
    assert(pal[FC_CLUT_DYN_RETICLE].g == 204u);
    fc_clut_set_steady_brackets(pal, true);
    assert(pal[FC_CLUT_DYN_BRACKET].g == 204u);
    fc_clut_step_discovery_shimmer(pal, 1u);
    assert(pal[FC_CLUT_DYN_SHIMMER_0].r == 255u);

    /* Zero-decode 40x30 Polaroid thumb never emits 0x8C chroma key */
    static uint8_t y_p[80 * 60];
    static uint8_t vu_p[80 * 30];
    uint8_t thumb[FC_THUMB_W * FC_THUMB_H];
    memset(y_p, 140, sizeof(y_p));
    memset(vu_p, 128, sizeof(vu_p));
    assert(fc_capture_polaroid_thumb_nv21(thumb, y_p, vu_p, 80, 60, 80, 80));
    for (size_t i = 0; i < sizeof(thumb); ++i) {
        assert(thumb[i] != 0x8Cu && thumb[i] >= 40u);
    }

    /* Integer PCM synth */
    int16_t pcm[3200];
    size_t n = fc_synth_sfx_pcm16(FC_SFX_DISCOVERY, pcm, 3200u);
    assert(n == 2880u); /* 180ms @ 16kHz */
    int32_t energy = 0;
    for (size_t i = 0; i < n; ++i) {
        energy += (pcm[i] < 0) ? -pcm[i] : pcm[i];
    }
    assert(energy > 0);

    /* Cached SD free space & 4 KiB chunked write planner */
    fc_sd_space_cache_t sc;
    fc_sd_space_init(&sc, 21u * FC_EST_VGA_BYTES_PER_SHOT);
    assert(sc.shots_remaining == 21u && !sc.needs_resync);
    assert(fc_sd_space_on_shot_saved(&sc));
    assert(sc.shots_remaining == 20u && !sc.needs_resync);
    assert(fc_sd_space_on_shot_saved(&sc));
    assert(sc.shots_remaining == 19u && sc.needs_resync);

    fc_chunk_plan_t plan = fc_plan_aligned_write(85000u);
    assert(plan.aligned_bytes == 81920u && plan.tail_bytes == 3080u);
}

int main(void) {
    test_dqt_tables_and_scaling();
    test_blur_discrimination_and_noise_rejection();
    test_stride_and_packed_yuv_parity();
    test_gate_timer_wraparound_and_shake_detector();
    test_clut_sunlight_polaroid_synth_and_sd_cache();
    printf("All native C capture/DQT/sharpness/CLUT/synth/SD tests passed.\n");
    return 0;
}
