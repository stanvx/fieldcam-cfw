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
    st->camera_mode     = FC_MODE_EXPLORER;
    st->game_policy     = FC_GAMES_QUEST_REWARD;
    st->photo_res       = FC_RES_NATIVE_VGA;
    st->sound_profile   = FC_SOUND_SOFT;
    st->creative_look   = FC_LOOK_NATURAL;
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
        st->creative_look >= FC_LOOK_COUNT) {
        return false;
    }
    if (st->active_target_idx >= FC_QUEST_TARGETS) {
        return false;
    }
    return st->checksum == fc_state_compute_checksum(st);
}

uint8_t fc_state_star_count(const fieldcam_state_t *st) {
    uint8_t count = 0;
    for (uint8_t i = 0; i < FC_QUEST_TARGETS; ++i) {
        if (st->star_mask & (uint8_t)(1u << i)) {
            count++;
        }
    }
    return count;
}

bool fc_state_record_capture(fieldcam_state_t *st) {
    bool newly_completed_quest = false;

    if (st->camera_mode == FC_MODE_FILM_ROLL) {
        if (st->film_roll_count < st->film_roll_limit) {
            st->film_roll_count++;
            st->total_photos_taken++;
        }
        fc_state_seal(st);
        return false;
    }

    st->total_photos_taken++;
    if (st->camera_mode == FC_MODE_EXPLORER && st->active_target_idx < FC_QUEST_TARGETS) {
        uint8_t prev_mask = st->star_mask;
        st->star_mask |= (uint8_t)(1u << st->active_target_idx);
        if (prev_mask != FC_ALL_STARS_MASK && st->star_mask == FC_ALL_STARS_MASK) {
            st->quests_completed++;
            newly_completed_quest = true;
            if (st->game_policy == FC_GAMES_QUEST_REWARD) {
                st->arcade_unlocked = 1;
            }
        }
        /* Advance to next uncaptured target if one exists */
        for (uint8_t step = 1; step <= FC_QUEST_TARGETS; ++step) {
            uint8_t cand = (uint8_t)((st->active_target_idx + step) % FC_QUEST_TARGETS);
            if (!(st->star_mask & (uint8_t)(1u << cand))) {
                st->active_target_idx = cand;
                break;
            }
        }
    }
    fc_state_seal(st);
    return newly_completed_quest;
}

void fc_state_reset_quest(fieldcam_state_t *st) {
    st->star_mask         = 0;
    st->active_target_idx = 0;
    st->arcade_unlocked   = 0;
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
    /* Trim trailing spaces */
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
    /* Format "<NAME>'S CAM" */
    size_t pos = 0;
    for (size_t i = 0; st->owner_name[i] != '\0' && pos + 1 < out_len; ++i) {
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
            else if (str_eq(val, "FILM_ROLL")) st->camera_mode = FC_MODE_FILM_ROLL;
            else if (str_eq(val, "STOCK_MENU")) st->camera_mode = FC_MODE_STOCK_MENU;
        } else if (str_eq(key, "GAMES")) {
            if (str_eq(val, "HIDDEN_HOLD")) st->game_policy = FC_GAMES_HIDDEN_HOLD;
            else if (str_eq(val, "QUEST_REWARD")) st->game_policy = FC_GAMES_QUEST_REWARD;
            else if (str_eq(val, "LOCKED_OFF")) st->game_policy = FC_GAMES_LOCKED_OFF;
            else if (str_eq(val, "OPEN")) st->game_policy = FC_GAMES_OPEN;
        } else if (str_eq(key, "PHOTO_RES")) {
            if (str_eq(val, "NATIVE_VGA")) st->photo_res = FC_RES_NATIVE_VGA;
            else if (str_eq(val, "CLEAN_2X")) st->photo_res = FC_RES_CLEAN_2X;
        } else if (str_eq(key, "SOUND")) {
            if (str_eq(val, "SOFT") || str_eq(val, "SOFT_SHUTTER")) st->sound_profile = FC_SOUND_SOFT;
            else if (str_eq(val, "SILENT")) st->sound_profile = FC_SOUND_SILENT;
            else if (str_eq(val, "STOCK")) st->sound_profile = FC_SOUND_STOCK;
        } else if (str_eq(key, "LOOK")) {
            if (str_eq(val, "NATURAL")) st->creative_look = FC_LOOK_NATURAL;
            else if (str_eq(val, "WARM_FILM")) st->creative_look = FC_LOOK_WARM_FILM;
            else if (str_eq(val, "RETRO_BW")) st->creative_look = FC_LOOK_RETRO_BW;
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
