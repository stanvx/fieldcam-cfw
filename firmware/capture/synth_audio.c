#include "synth_audio.h"

/* Render one integer triangle-wave tone segment with linear decay (zero floats!) */
static size_t render_tone(
    int16_t *out, size_t cap, uint32_t freq_hz, uint32_t dur_ms, int32_t peak_amp
) {
    size_t count = (size_t)((FC_AUDIO_SR_HZ * dur_ms) / 1000u);
    if (count > cap) {
        count = cap;
    }
    if (count == 0u || freq_hz == 0u) {
        return 0u;
    }
    uint32_t phase = 0u;
    /* 16-bit phase accumulator step = (freq * 65536) / 16000 */
    uint32_t step = (freq_hz << 16u) / FC_AUDIO_SR_HZ;
    for (size_t i = 0u; i < count; ++i) {
        uint16_t p = (uint16_t)(phase & 0xFFFFu);
        /* Triangle wave in [-32768, 32767] */
        int32_t tri = (p < 32768u) ? ((int32_t)p * 2 - 32768) : (98303 - (int32_t)p * 2);
        int32_t env = (int32_t)(((count - i) * (size_t)peak_amp) / count);
        out[i] = (int16_t)((tri * env) >> 15);
        phase += step;
    }
    return count;
}

size_t fc_synth_sfx_pcm16(fc_sfx_id_t sfx, int16_t *out_pcm, size_t max_samples) {
    if (!out_pcm || max_samples == 0u) {
        return 0u;
    }
    size_t n = 0u;
    switch (sfx) {
        case FC_SFX_TICK:
            return render_tone(out_pcm, max_samples, 1180u, 15u, 9000);
        case FC_SFX_LOCK_CHIRP:
            n += render_tone(out_pcm + n, max_samples - n, 660u, 30u, 11000);
            n += render_tone(out_pcm + n, max_samples - n, 880u, 30u, 12000);
            return n;
        case FC_SFX_DISCOVERY:
            /* Warm C5 -> E5 -> G5 major arpeggio (180 ms) */
            n += render_tone(out_pcm + n, max_samples - n, 523u, 60u, 12000);
            n += render_tone(out_pcm + n, max_samples - n, 659u, 60u, 12000);
            n += render_tone(out_pcm + n, max_samples - n, 784u, 60u, 13000);
            return n;
        case FC_SFX_BLOCKED:
            return render_tone(out_pcm, max_samples, 180u, 40u, 10000);
        default:
            return 0u;
    }
}

void fc_sd_space_init(fc_sd_space_cache_t *sc, uint64_t free_bytes) {
    if (!sc) return;
    uint64_t shots = free_bytes / (uint64_t)FC_EST_VGA_BYTES_PER_SHOT;
    sc->shots_remaining = (shots > 0xFFFFFFFFu) ? 0xFFFFFFFFu : (uint32_t)shots;
    sc->needs_resync = (sc->shots_remaining < FC_SD_RESYNC_LOW_SHOTS);
}

bool fc_sd_space_on_shot_saved(fc_sd_space_cache_t *sc) {
    if (!sc) return false;
    if (sc->shots_remaining > 0u) {
        sc->shots_remaining--;
    }
    if (sc->shots_remaining < FC_SD_RESYNC_LOW_SHOTS) {
        sc->needs_resync = true;
    }
    return sc->shots_remaining > 0u;
}

fc_chunk_plan_t fc_plan_aligned_write(size_t total_bytes) {
    fc_chunk_plan_t p;
    p.aligned_bytes = total_bytes & ~(size_t)(FC_SD_WRITE_CHUNK_BYTES - 1u);
    p.tail_bytes    = total_bytes - p.aligned_bytes;
    return p;
}
