#include "explorer_state.h"

#include <string.h>

static char to_upper_ascii(char c) {
    if (c >= 'a' && c <= 'z') {
        return (char)(c - 'a' + 'A');
    }
    return c;
}

static bool is_allowed_owner_char(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '\'';
}

void fc_state_init_default(fieldcam_state_t *st) {
    memset(st, 0, sizeof(*st));
    st->magic           = FC_STATE_MAGIC;
    st->version         = FC_STATE_VERSION;
    st->camera_mode     = FC_MODE_POINT_AND_SHOOT;
    st->game_policy     = FC_GAMES_HIDDEN_HOLD;
    st->photo_res       = FC_RES_NATIVE_VGA;
    st->sound_profile   = FC_SOUND_SOFT;
    st->creative_look   = FC_LOOK_NATURAL;
    st->photo_frame     = FC_FRAME_NONE;
    st->hud_enabled     = 1;
    st->film_roll_limit = 24;
    fc_state_seal(st);
}

uint32_t fc_state_compute_checksum(const fieldcam_state_t *st) {
    const uint8_t *bytes = (const uint8_t *)st;
    uint32_t sum = 0;
    for (size_t i = 0; i < offsetof(fieldcam_state_t, checksum); ++i) {
        sum += bytes[i];
    }
    return sum;
}

void fc_state_seal(fieldcam_state_t *st) {
    st->checksum = fc_state_compute_checksum(st);
}

bool fc_state_validate(const fieldcam_state_t *st) {
    if (st->magic != FC_STATE_MAGIC || st->version != FC_STATE_VERSION) {
        return false;
    }
    if (st->camera_mode >= FC_MODE_COUNT || st->game_policy >= FC_GAMES_POLICY_COUNT) {
        return false;
    }
    if (st->photo_res >= FC_RES_COUNT || st->sound_profile >= FC_SOUND_COUNT ||
        st->creative_look >= FC_LOOK_COUNT || st->photo_frame >= FC_FRAME_COUNT) {
        return false;
    }
    if (st->active_target_idx >= FC_PACK_TARGETS) {
        return false;
    }
    if (memchr(st->owner_name, '\0', sizeof(st->owner_name)) == NULL) {
        return false;
    }
    return st->checksum == fc_state_compute_checksum(st);
}

bool fc_state_is_dex_caught(const fieldcam_state_t *st, uint16_t dex_entry_id) {
    if (dex_entry_id >= FC_DEX_MAX_ITEMS) {
        return false;
    }
    return (st->dex_caught_bits[dex_entry_id >> 3u] & (uint8_t)(1u << (dex_entry_id & 7u))) != 0;
}

static const uint8_t NIBBLE_POPCOUNT[16] = {
    0, 1, 1, 2, 1, 2, 2, 3,
    1, 2, 2, 3, 2, 3, 3, 4
};

uint16_t fc_state_dex_caught_count(const fieldcam_state_t *st) {
    uint16_t count = 0;
    for (uint8_t i = 0; i < 32u; ++i) {
        uint8_t b = st->dex_caught_bits[i];
        count += (uint16_t)(NIBBLE_POPCOUNT[b & 0x0Fu] + NIBBLE_POPCOUNT[b >> 4u]);
    }
    return count;
}

fc_capture_result_t fc_state_record_capture(fieldcam_state_t *st, uint16_t dex_entry_id) {
    if (st->camera_mode == FC_MODE_FILM_ROLL) {
        if (st->film_roll_count < st->film_roll_limit) {
            st->film_roll_count++;
            st->total_photos_taken++;
        }
        fc_state_seal(st);
        return FC_CAPTURE_PLAIN;
    }

    st->total_photos_taken++;
    if (st->camera_mode == FC_MODE_EXPLORER && dex_entry_id < FC_DEX_MAX_ITEMS) {
        bool already_caught = fc_state_is_dex_caught(st, dex_entry_id);
        st->dex_caught_bits[dex_entry_id >> 3u] |= (uint8_t)(1u << (dex_entry_id & 7u));
        fc_state_seal(st);
        return already_caught ? FC_CAPTURE_UPGRADED_SHOT : FC_CAPTURE_NEW_DISCOVERY;
    }

    fc_state_seal(st);
    return FC_CAPTURE_PLAIN;
}

void fc_state_reset_dex(fieldcam_state_t *st) {
    memset(st->dex_caught_bits, 0, sizeof(st->dex_caught_bits));
    memset(st->photo_ref, 0, sizeof(st->photo_ref));
    st->week = st->week_stars = 0;
    st->active_target_idx = 0;
    fc_state_seal(st);
}

void fc_state_reset_film_roll(fieldcam_state_t *st) {
    st->film_roll_count = 0;
    fc_state_seal(st);
}

void fc_state_set_owner_name(fieldcam_state_t *st, const char *name) {
    memset(st->owner_name, 0, sizeof(st->owner_name));
    if (!name) {
        fc_state_seal(st);
        return;
    }
    size_t dst = 0;
    for (size_t i = 0; name[i] != '\0' && dst < FC_OWNER_MAX_LEN; ++i) {
        char up = to_upper_ascii(name[i]);
        if (is_allowed_owner_char(up)) {
            st->owner_name[dst++] = up;
        }
    }
    while (dst > 0 && st->owner_name[dst - 1] == ' ') {
        st->owner_name[--dst] = '\0';
    }
    fc_state_seal(st);
}

void fc_state_format_boot_title(const fieldcam_state_t *st, char *out, size_t out_len) {
    if (out_len == 0) {
        return;
    }
    if (st->owner_name[0] == '\0') {
        const char *fallback = "FIELD CAM";
        size_t i = 0;
        while (fallback[i] && i + 1 < out_len) {
            out[i] = fallback[i];
            i++;
        }
        out[i] = '\0';
        return;
    }
    size_t pos = 0;
    for (size_t i = 0; i < sizeof(st->owner_name) && st->owner_name[i] != '\0' && pos + 1 < out_len; ++i) {
        out[pos++] = st->owner_name[i];
    }
    const char *suffix = "'S CAM";
    for (size_t i = 0; suffix[i] != '\0' && pos + 1 < out_len; ++i) {
        out[pos++] = suffix[i];
    }
    out[pos] = '\0';
}

static bool str_eq(const char *a, const char *b) {
    return strcmp(a, b) == 0;
}

void fc_state_apply_config_txt(fieldcam_state_t *st, const char *config_text) {
    if (!config_text) {
        return;
    }
    const char *p = config_text;
    while (*p) {
        char key[24] = {0};
        char val[32] = {0};
        size_t ki = 0, vi = 0;

        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        if (*p == '#' || *p == ';') {
            while (*p && *p != '\n') {
                p++;
            }
            continue;
        }
        while (*p && *p != '=' && *p != '\n' && *p != '\r') {
            if (ki + 1 < sizeof(key) && *p != ' ' && *p != '\t') {
                key[ki++] = to_upper_ascii(*p);
            }
            p++;
        }
        if (*p == '=') {
            p++;
            while (*p == ' ' || *p == '\t') {
                p++;
            }
            while (*p && *p != '\n' && *p != '\r') {
                if (vi + 1 < sizeof(val)) {
                    val[vi++] = to_upper_ascii(*p);
                }
                p++;
            }
            while (vi > 0 && (val[vi - 1] == ' ' || val[vi - 1] == '\t')) {
                val[--vi] = '\0';
            }
        }
        if (str_eq(key, "OWNER") || str_eq(key, "NAME")) {
            fc_state_set_owner_name(st, val);
        } else if (str_eq(key, "MODE")) {
            if (str_eq(val, "EXPLORER")) st->camera_mode = FC_MODE_EXPLORER;
            else if (str_eq(val, "POINT_AND_SHOOT")) st->camera_mode = FC_MODE_POINT_AND_SHOOT;
            else if (str_eq(val, "VIDEO")) st->camera_mode = FC_MODE_VIDEO;
            else if (str_eq(val, "FILM_ROLL")) st->camera_mode = FC_MODE_FILM_ROLL;
            else if (str_eq(val, "STOCK_MENU")) st->camera_mode = FC_MODE_STOCK_MENU;
        } else if (str_eq(key, "GAMES")) {
            if (str_eq(val, "HIDDEN_HOLD")) st->game_policy = FC_GAMES_HIDDEN_HOLD;
            else if (str_eq(val, "LOCKED_OFF")) st->game_policy = FC_GAMES_LOCKED_OFF;
            else if (str_eq(val, "OPEN")) st->game_policy = FC_GAMES_OPEN;
        } else if (str_eq(key, "PHOTO_RES")) {
            if (str_eq(val, "NATIVE_VGA")) st->photo_res = FC_RES_NATIVE_VGA;
            else if (str_eq(val, "CLEAN_2X")) st->photo_res = FC_RES_CLEAN_2X;
            else if (str_eq(val, "5MP") || str_eq(val, "4MP") || str_eq(val, "UPSCALE_5M")) st->photo_res = FC_RES_NATIVE_VGA;
        } else if (str_eq(key, "SOUND")) {
            if (str_eq(val, "SOFT") || str_eq(val, "SOFT_SHUTTER")) st->sound_profile = FC_SOUND_SOFT;
            else if (str_eq(val, "SILENT")) st->sound_profile = FC_SOUND_SILENT;
            else if (str_eq(val, "STOCK")) st->sound_profile = FC_SOUND_STOCK;
        } else if (str_eq(key, "LOOK") || str_eq(key, "STYLE")) {
            if (str_eq(val, "NATURAL")) st->creative_look = FC_LOOK_NATURAL;
            else if (str_eq(val, "SUNNY_FILM") || str_eq(val, "WARM_FILM")) st->creative_look = FC_LOOK_SUNNY_FILM;
            else if (str_eq(val, "COMIC_POP")) st->creative_look = FC_LOOK_COMIC_POP;
            else if (str_eq(val, "GAME_BOY")) st->creative_look = FC_LOOK_GAME_BOY;
            else if (str_eq(val, "NOIR_BW") || str_eq(val, "RETRO_BW")) st->creative_look = FC_LOOK_NOIR_BW;
            else if (str_eq(val, "CYANOTYPE")) st->creative_look = FC_LOOK_CYANOTYPE;
        } else if (str_eq(key, "FRAME")) {
            if (str_eq(val, "NONE")) st->photo_frame = FC_FRAME_NONE;
            else if (str_eq(val, "POLAROID")) st->photo_frame = FC_FRAME_POLAROID;
            else if (str_eq(val, "FIELD_JOURNAL")) st->photo_frame = FC_FRAME_FIELD_JOURNAL;
            else if (str_eq(val, "BOTANICAL")) st->photo_frame = FC_FRAME_BOTANICAL;
            else if (str_eq(val, "SPACE_VISOR")) st->photo_frame = FC_FRAME_SPACE_VISOR;
            else if (str_eq(val, "COMIC_STRIP")) st->photo_frame = FC_FRAME_COMIC_STRIP;
        } else if (str_eq(key, "FILM_ROLL_LIMIT")) {
            unsigned int lim = 0;
            for (size_t i = 0; val[i] >= '0' && val[i] <= '9'; ++i) {
                lim = lim * 10u + (unsigned int)(val[i] - '0');
            }
            if (lim >= 6 && lim <= 99) {
                st->film_roll_limit = (uint8_t)lim;
            }
        }
    }
    fc_state_seal(st);
}
