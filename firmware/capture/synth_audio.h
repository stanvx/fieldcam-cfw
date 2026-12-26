#ifndef FC_SYNTH_AUDIO_H
#define FC_SYNTH_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FC_AUDIO_SR_HZ 16000u

typedef enum {
    FC_SFX_TICK       = 0, /* 15 ms soft high tick (menu move / clue switch) */
    FC_SFX_LOCK_CHIRP = 1, /* 60 ms rising two-note chirp (Color Lab lock) */
    FC_SFX_DISCOVERY  = 2, /* 180 ms 3-note major arpeggio (new Dex catch) */
    FC_SFX_BLOCKED    = 3  /* 40 ms low muted thud (blocked delete / full roll) */
} fc_sfx_id_t;

/* Zero-float integer 16 kHz PCM triangle-wave synthesizer with linear decay.
   Returns number of int16_t samples written (<= max_samples). */
size_t fc_synth_sfx_pcm16(fc_sfx_id_t sfx, int16_t *out_pcm, size_t max_samples);

/* Cached SD free-space shot counter (avoids 200-500ms pre-shot FAT scans!) */
#define FC_EST_VGA_BYTES_PER_SHOT (120u * 1024u)
#define FC_SD_RESYNC_LOW_SHOTS    20u

typedef struct {
    uint32_t shots_remaining;
    bool     needs_resync;
} fc_sd_space_cache_t;

void fc_sd_space_init(fc_sd_space_cache_t *sc, uint64_t free_bytes);
bool fc_sd_space_on_shot_saved(fc_sd_space_cache_t *sc);

/* 4 KiB sector-aligned chunked JPEG write planner (avoids SD RMW stalls) */
#define FC_SD_WRITE_CHUNK_BYTES 4096u

typedef struct {
    size_t aligned_bytes; /* Multiple of 4096 bytes */
    size_t tail_bytes;    /* Trailing remainder < 4096 bytes */
} fc_chunk_plan_t;

fc_chunk_plan_t fc_plan_aligned_write(size_t total_bytes);

#endif /* FC_SYNTH_AUDIO_H */
