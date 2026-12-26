#ifndef FIELDCAM_EXPLORER_STATE_H
#define FIELDCAM_EXPLORER_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FC_STATE_MAGIC    0x32574346u /* "FCW2" little-endian */
#define FC_STATE_VERSION  2u
#define FC_OWNER_MAX_LEN  12u
#define FC_DEX_MAX_ITEMS  32u
#define FC_PACK_TARGETS   5u

typedef enum {
    FC_MODE_EXPLORER        = 0, /* Instant viewfinder + Field Dex HUD */
    FC_MODE_POINT_AND_SHOOT = 1, /* Instant clean viewfinder, zero HUD */
    FC_MODE_FILM_ROLL       = 2, /* Screen-free 24-shot mystery roll */
    FC_MODE_STOCK_MENU      = 3, /* Clean 4-icon illustrated menu on boot */
    FC_MODE_COUNT           = 4
} fc_camera_mode_t;

typedef enum {
    FC_GAMES_HIDDEN_HOLD  = 0, /* Hidden from menu; 3s parent hold opens Games */
    FC_GAMES_LOCKED_OFF   = 1, /* Disabled completely */
    FC_GAMES_OPEN         = 2, /* Visible on menu */
    FC_GAMES_POLICY_COUNT = 3
} fc_game_policy_t;

typedef enum {
    FC_RES_NATIVE_VGA = 0, /* 640x480 crisp native sensor */
    FC_RES_CLEAN_2X   = 1, /* 1280x960 clean 2x */
    FC_RES_COUNT      = 2
} fc_photo_res_t;

typedef enum {
    FC_SOUND_SOFT   = 0, /* Gentle shutter + discovery chime, no key beeps */
    FC_SOUND_SILENT = 1, /* Completely mute */
    FC_SOUND_STOCK  = 2, /* Factory audio */
    FC_SOUND_COUNT  = 3
} fc_sound_profile_t;

typedef enum {
    FC_LOOK_NATURAL   = 0,
    FC_LOOK_WARM_FILM = 1,
    FC_LOOK_RETRO_BW  = 2,
    FC_LOOK_COUNT     = 3
} fc_creative_look_t;

typedef enum {
    FC_CAPTURE_PLAIN         = 0, /* Plain photo (Point & Shoot / Film Roll) */
    FC_CAPTURE_NEW_DISCOVERY = 1, /* First time catching this Field Dex entry! */
    FC_CAPTURE_UPGRADED_SHOT = 2  /* Replaced an existing Dex entry with a better shot */
} fc_capture_result_t;

/* Fixed 512-byte atomic STATE.BIN layout (matches 512-byte flash/SD sector). */
typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t flags;

    /* Parent-customizable identity & mode settings (persisted across reboots) */
    char     owner_name[16];     /* NUL-terminated uppercase, max 12 chars */
    uint8_t  camera_mode;        /* fc_camera_mode_t */
    uint8_t  game_policy;        /* fc_game_policy_t (decoupled from photo count!) */
    uint8_t  photo_res;          /* fc_photo_res_t */
    uint8_t  sound_profile;      /* fc_sound_profile_t */
    uint8_t  creative_look;      /* fc_creative_look_t */
    uint8_t  hud_enabled;        /* 1 = show Field Dex HUD in explorer mode */
    uint8_t  film_roll_limit;    /* default 24 */
    uint8_t  film_roll_count;    /* shots taken in current roll */

    /* Field Dex collection state (Pokemon Snap style: collect & upgrade shots) */
    uint8_t  active_pack_idx;
    uint8_t  active_target_idx;  /* 0..4 within active habitat pack */
    uint16_t total_photos_taken;
    uint32_t dex_caught_mask;    /* 32-bit bitmask of discovered Field Dex entries */

    uint8_t  reserved[468];
    uint32_t checksum;           /* 32-bit additive sum of bytes [0..507] */
} fieldcam_state_t;

_Static_assert(sizeof(fieldcam_state_t) == 512, "STATE.BIN must be exactly 512 bytes");

void                fc_state_init_default(fieldcam_state_t *st);
uint32_t            fc_state_compute_checksum(const fieldcam_state_t *st);
void                fc_state_seal(fieldcam_state_t *st);
bool                fc_state_validate(const fieldcam_state_t *st);

/* Field Dex & Film Roll actions */
fc_capture_result_t fc_state_record_capture(fieldcam_state_t *st, uint8_t dex_entry_id);
bool                fc_state_is_dex_caught(const fieldcam_state_t *st, uint8_t dex_entry_id);
uint8_t             fc_state_dex_caught_count(const fieldcam_state_t *st);
void                fc_state_reset_dex(fieldcam_state_t *st);
void                fc_state_reset_film_roll(fieldcam_state_t *st);

/* Customization helpers (no recompile needed) */
void                fc_state_set_owner_name(fieldcam_state_t *st, const char *name);
void                fc_state_format_boot_title(const fieldcam_state_t *st, char *out, size_t out_len);
void                fc_state_apply_config_txt(fieldcam_state_t *st, const char *config_text);

#endif /* FIELDCAM_EXPLORER_STATE_H */
