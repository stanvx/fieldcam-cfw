#ifndef FIELDCAM_EXPLORER_STATE_H
#define FIELDCAM_EXPLORER_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FC_STATE_MAGIC    0x33574346u /* "FCW3" little-endian */
#define FC_STATE_VERSION  3u
#define FC_OWNER_MAX_LEN  12u
#define FC_DEX_MAX_ITEMS  256u
#define FC_PACK_TARGETS   5u
#define FC_PHOTO_LINKS    144u

typedef enum {
    FC_MODE_EXPLORER        = 0, /* Instant viewfinder + Field Dex HUD */
    FC_MODE_POINT_AND_SHOOT = 1, /* Instant clean viewfinder (with Styles & Frames) */
    FC_MODE_VIDEO           = 2, /* Native 640x480 @ 30fps video recorder */
    FC_MODE_FILM_ROLL       = 3, /* Screen-free 24-shot mystery roll */
    FC_MODE_STOCK_MENU      = 4, /* Clean 6-icon illustrated menu on boot */
    FC_MODE_COUNT           = 5
} fc_camera_mode_t;

typedef enum {
    FC_GAMES_HIDDEN_HOLD  = 0, /* Separate from Field Dex; 3s parent hold opens Games */
    FC_GAMES_LOCKED_OFF   = 1, /* Disabled completely */
    FC_GAMES_OPEN         = 2, /* Visible in its own separate slot */
    FC_GAMES_POLICY_COUNT = 3
} fc_game_policy_t;

typedef enum {
    FC_RES_NATIVE_VGA = 0, /* 640x480 crisp native GC0310 sensor */
    FC_RES_CLEAN_2X   = 1, /* 1280x960 clean 2x */
    FC_RES_UPSCALE_5M = 2, /* 2560x1920 stock 5MP output */
    FC_RES_COUNT      = 3
} fc_photo_res_t;

typedef enum {
    FC_SOUND_SOFT   = 0, /* Gentle shutter + discovery chime, no key beeps */
    FC_SOUND_SILENT = 1, /* Completely mute */
    FC_SOUND_STOCK  = 2, /* Factory audio */
    FC_SOUND_COUNT  = 3
} fc_sound_profile_t;

/* 6 curated 30x-quality photo styles (inspired by godox_c100 real LUTs) */
typedef enum {
    FC_LOOK_NATURAL    = 0, /* True-color GC0310 tuned */
    FC_LOOK_SUNNY_FILM = 1, /* Warm golden Kodak-style afternoon */
    FC_LOOK_COMIC_POP  = 2, /* Punchy storybook colors */
    FC_LOOK_GAME_BOY   = 3, /* Classic 4-tone olive retro dither */
    FC_LOOK_NOIR_BW    = 4, /* High-contrast black & white */
    FC_LOOK_CYANOTYPE  = 5, /* Deep explorer blueprint blue */
    FC_LOOK_COUNT      = 6
} fc_creative_look_t;

/* 6 curated 30x-quality photo frames (/EXPLORER/FRAMES/) */
typedef enum {
    FC_FRAME_NONE          = 0, /* Clean borderless keepsake photo */
    FC_FRAME_POLAROID      = 1, /* Warm cream instant-film border */
    FC_FRAME_FIELD_JOURNAL = 2, /* Brass rivets & compass notebook frame */
    FC_FRAME_BOTANICAL     = 3, /* Storybook leaves & wildflowers */
    FC_FRAME_SPACE_VISOR   = 4, /* Retro astronaut visor HUD */
    FC_FRAME_COMIC_STRIP   = 5, /* Bold comic-book panel border */
    FC_FRAME_COUNT         = 6
} fc_photo_frame_t;

typedef enum {
    FC_CAPTURE_PLAIN         = 0,
    FC_CAPTURE_NEW_DISCOVERY = 1,
    FC_CAPTURE_UPGRADED_SHOT = 2
} fc_capture_result_t;

/* Fixed 512-byte FCW3 layout shared by STATE.BIN and DEX.BIN. */
typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t flags;

    /* Parent-customizable identity & mode settings (persisted across reboots) */
    char     owner_name[16];     /* NUL-terminated uppercase, max 12 chars */
    uint8_t  camera_mode;        /* fc_camera_mode_t */
    uint8_t  game_policy;        /* fc_game_policy_t (separate & decoupled!) */
    uint8_t  photo_res;          /* fc_photo_res_t */
    uint8_t  sound_profile;      /* fc_sound_profile_t */
    uint8_t  creative_look;      /* fc_creative_look_t (6 styles) */
    uint8_t  photo_frame;        /* fc_photo_frame_t (6 frames) */
    uint8_t  hud_enabled;        /* 1 = show Field Dex HUD in explorer mode */
    uint8_t  film_roll_limit;    /* default 24 */
    uint8_t  film_roll_count;    /* shots taken in current roll */

    /* Field Dex collection state (supports up to 256 discoveries on SD!) */
    uint8_t  active_pack_idx;
    uint8_t  active_target_idx;  /* 0..4 within active page */
    uint8_t  pad0;
    uint16_t total_photos_taken;
    uint16_t pad1;
    uint8_t  dex_caught_bits[32]; /* 256-bit bitmask of discovered Field Dex entries */

    uint8_t  photo_ref[FC_PHOTO_LINKS][3]; /* DEX.BIN holds PHO number + 1, little endian. Zero means no link. */
    uint16_t week;
    uint8_t  week_stars;
    uint8_t  reserved;
    uint32_t checksum;           /* 32-bit additive sum of bytes [0..507] */
} fieldcam_state_t;

/* Strict C99 compile-time size assertion (passes -std=c99 -pedantic-errors). */
typedef char fc_state_size_must_be_512[(sizeof(fieldcam_state_t) == 512) ? 1 : -1];

void                fc_state_init_default(fieldcam_state_t *st);
uint32_t            fc_state_compute_checksum(const fieldcam_state_t *st);
void                fc_state_seal(fieldcam_state_t *st);
bool                fc_state_validate(const fieldcam_state_t *st);

/* Field Dex & Film Roll actions */
fc_capture_result_t fc_state_record_capture(fieldcam_state_t *st, uint16_t dex_entry_id);
bool                fc_state_is_dex_caught(const fieldcam_state_t *st, uint16_t dex_entry_id);
uint16_t            fc_state_dex_caught_count(const fieldcam_state_t *st);
void                fc_state_reset_dex(fieldcam_state_t *st);
void                fc_state_reset_film_roll(fieldcam_state_t *st);

/* Customization helpers (no recompile needed) */
void                fc_state_set_owner_name(fieldcam_state_t *st, const char *name);
void                fc_state_format_boot_title(const fieldcam_state_t *st, char *out, size_t out_len);
void                fc_state_apply_config_txt(fieldcam_state_t *st, const char *config_text);

#endif /* FIELDCAM_EXPLORER_STATE_H */
