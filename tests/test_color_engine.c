#include "color_engine.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void fill_samples(uint8_t buf[FC_ROI_SAMPLE_COUNT * 3], uint8_t y, uint8_t u, uint8_t v) {
    for (uint32_t i = 0; i < FC_ROI_SAMPLE_COUNT; ++i) {
        buf[i * 3u + 0u] = y;
        buf[i * 3u + 1u] = u;
        buf[i * 3u + 2u] = v;
    }
}

static void test_bt601_tier1_colors_and_grey_rejection(void) {
    /* BT.601 YUV values for pure Red, Yellow, Green, Blue, and Neutral Grey */
    assert(fc_classify_yuv_pixel(76,  85, 255, FC_LIGHT_DAYLIGHT) == FC_COL_RED);
    assert(fc_classify_yuv_pixel(226,  0, 149, FC_LIGHT_DAYLIGHT) == FC_COL_YELLOW);
    assert(fc_classify_yuv_pixel(150, 44,  21, FC_LIGHT_DAYLIGHT) == FC_COL_GREEN);
    assert(fc_classify_yuv_pixel(80, 229,  74, FC_LIGHT_DAYLIGHT) == FC_COL_BLUE);

    /* Neutral grey near (U=128, V=128) must be rejected by saturation floor */
    assert(fc_classify_yuv_pixel(128, 128, 128, FC_LIGHT_DAYLIGHT) == FC_COL_NONE);
    assert(fc_classify_yuv_pixel(128, 134, 122, FC_LIGHT_DAYLIGHT) == FC_COL_NONE);

    /* Luminance gates */
    assert(fc_classify_yuv_pixel(15, 85, 255, FC_LIGHT_DAYLIGHT) == FC_COL_DARK);
    assert(fc_classify_yuv_pixel(245, 85, 255, FC_LIGHT_DAYLIGHT) == FC_COL_BRIGHT);
}

static void test_no_muddy_average_red_plus_green(void) {
    /* 32 Red pixels + 32 Green pixels: naive average would falsely say Yellow!
       Bucket voting must report 0 Yellow votes. */
    uint8_t samples[FC_ROI_SAMPLE_COUNT * 3];
    for (uint32_t i = 0; i < FC_ROI_SAMPLE_COUNT; ++i) {
        if (i < 32u) {
            samples[i * 3u + 0u] = 76; samples[i * 3u + 1u] = 85; samples[i * 3u + 2u] = 255;
        } else {
            samples[i * 3u + 0u] = 150; samples[i * 3u + 1u] = 44; samples[i * 3u + 2u] = 21;
        }
    }
    fc_roi_scan_t scan;
    fc_scan_roi_64(samples, FC_LIGHT_DAYLIGHT, &scan);
    assert(scan.votes[FC_COL_YELLOW] == 0);
    assert(scan.votes[FC_COL_RED] == 32);
    assert(scan.votes[FC_COL_GREEN] == 32);
}

static void test_leaky_integrator_and_shadow_warning(void) {
    uint8_t red_samples[FC_ROI_SAMPLE_COUNT * 3];
    uint8_t grey_samples[FC_ROI_SAMPLE_COUNT * 3];
    uint8_t dark_samples[FC_ROI_SAMPLE_COUNT * 3];
    fill_samples(red_samples, 90, 85, 255);
    fill_samples(grey_samples, 128, 128, 128);
    fill_samples(dark_samples, 20, 85, 255);

    fc_roi_scan_t red_scan, grey_scan, dark_scan;
    fc_scan_roi_64(red_samples, FC_LIGHT_DAYLIGHT, &red_scan);
    fc_scan_roi_64(grey_samples, FC_LIGHT_DAYLIGHT, &grey_scan);
    fc_scan_roi_64(dark_samples, FC_LIGHT_DAYLIGHT, &dark_scan);
    assert(dark_scan.too_dark);
    assert(!red_scan.too_dark);

    fc_color_meter_t meter;
    fc_color_meter_init(&meter, FC_COL_RED);

    /* 17 frames of match (+6 each -> 100 on frame 17) triggers rising lock edge */
    bool locked_edge = false;
    for (int f = 0; f < 17; ++f) {
        locked_edge = fc_color_meter_update(&meter, &red_scan);
    }
    assert(locked_edge);
    assert(meter.locked && meter.charge == 100);

    /* Wrong color drains smoothly by 4 per frame instead of snapping to 0 */
    assert(!fc_color_meter_update(&meter, &grey_scan));
    assert(meter.charge == 96 && !meter.locked);
}

static void test_alchemy_and_paint_by_world(void) {
    assert(fc_alchemy_mix(FC_COL_BLUE, FC_COL_YELLOW) == FC_ALCHEMY_GREEN);
    assert(fc_alchemy_mix(FC_COL_RED, FC_COL_BLUE) == FC_ALCHEMY_PURPLE);
    assert(fc_alchemy_mix(FC_COL_RED, FC_COL_YELLOW) == FC_ALCHEMY_ORANGE);
    assert(fc_alchemy_mix(FC_COL_RED, FC_COL_BRIGHT) == FC_ALCHEMY_PINK);

    uint8_t poster[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    uint8_t live[8]   = {10, 20, 30, 40, 50, 60, 70, 80};
    uint8_t mask[1]   = {0x55}; /* Copy even pixels only (strict C99 hex) */
    fc_paint_by_world_apply_mask(poster, live, mask, 8);
    assert(poster[0] == 10 && poster[1] == 0 && poster[2] == 30 && poster[3] == 0);
}

static void test_nv21_zero_copy_roi_and_padded_stride(void) {
    /* 64x64 NV21 frame with padded y_stride=80, vu_stride=80 filled with BT.601 Red */
    static uint8_t y_plane[64 * 80];
    static uint8_t vu_plane[32 * 80];
    memset(y_plane, 76, sizeof(y_plane));
    for (uint32_t row = 0; row < 32; ++row) {
        for (uint32_t x = 0; x < 64; x += 2) {
            vu_plane[row * 80 + x]     = 255; /* V */
            vu_plane[row * 80 + x + 1] = 85;  /* U */
        }
    }
    fc_roi_scan_t scan;
    fc_scan_nv21_roi_64(y_plane, vu_plane, 64, 64, 80, 80, FC_LIGHT_DAYLIGHT, &scan);
    assert(scan.dominant == FC_COL_RED);
    assert(scan.votes[FC_COL_RED] == 64);
    assert(!scan.too_dark);
}

int main(void) {
    test_bt601_tier1_colors_and_grey_rejection();
    test_no_muddy_average_red_plus_green();
    test_leaky_integrator_and_shadow_warning();
    test_alchemy_and_paint_by_world();
    test_nv21_zero_copy_roi_and_padded_stride();
    printf("All native C YUV Color-Sensing Engine tests passed (512B dual LUT + zero-copy NV21).\n");
    return 0;
}
