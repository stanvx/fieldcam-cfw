#ifndef FC_DQT_VGA_H
#define FC_DQT_VGA_H

#include <stdint.h>

/* FieldCam Native 640x480 VGA Psychovisual Luma DQT (8-bit, JPEG zigzag order).
   MozJPEG/JPEGli-style slope: fine DC/low-AC (3..8) eliminates 8x8 blocking and
   gradient banding; smooth high-diagonal roll-off (29..38) drops lens shot noise. */
static const uint8_t FC_DQT_VGA_LUMA_ZZ[64] = {
     3u,  3u,  3u,  3u,  3u,  3u,  4u,  4u,
     4u,  4u,  6u,  5u,  5u,  5u,  6u,  8u,
     7u,  6u,  6u,  7u,  8u, 11u, 10u,  8u,
     8u,  8u, 10u, 11u, 14u, 13u, 12u, 11u,
    11u, 12u, 13u, 14u, 16u, 15u, 14u, 14u,
    14u, 15u, 16u, 18u, 18u, 18u, 18u, 18u,
    18u, 21u, 22u, 22u, 22u, 21u, 25u, 26u,
    26u, 25u, 29u, 30u, 29u, 34u, 34u, 38u
};

/* FieldCam Native 640x480 VGA Psychovisual Chroma DQT (8-bit, JPEG zigzag order).
   Tight DC=4 and low AC=5..12 prevent sky/skin banding (ideal with YUV422). */
static const uint8_t FC_DQT_VGA_CHROMA_ZZ[64] = {
     4u,  5u,  5u,  7u,  6u,  7u, 10u,  8u,
     8u, 10u, 14u, 12u, 11u, 12u, 14u, 19u,
    16u, 15u, 15u, 16u, 19u, 24u, 21u, 20u,
    19u, 20u, 21u, 24u, 30u, 27u, 25u, 24u,
    24u, 25u, 27u, 30u, 33u, 31u, 30u, 30u,
    30u, 31u, 33u, 37u, 36u, 36u, 36u, 36u,
    37u, 42u, 42u, 42u, 42u, 42u, 48u, 48u,
    48u, 48u, 54u, 54u, 54u, 60u, 60u, 64u
};

/* Scale a 64-entry DQT by num/den (e.g. 5/4 = 1.25x for tight ring buffers),
   rounding up and clamping to [1, 255] while preserving the psychovisual slope. */
static inline void fc_dqt_scale(
    uint8_t out[64], const uint8_t src[64], uint16_t num, uint16_t den
) {
    uint32_t i;
    if (den == 0u) {
        den = 1u;
    }
    for (i = 0u; i < 64u; ++i) {
        uint32_t v = ((uint32_t)src[i] * (uint32_t)num + (uint32_t)(den - 1u)) / (uint32_t)den;
        if (v < 1u) v = 1u;
        if (v > 255u) v = 255u;
        out[i] = (uint8_t)v;
    }
}

#endif /* FC_DQT_VGA_H */
