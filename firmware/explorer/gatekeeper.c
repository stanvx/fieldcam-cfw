#include "gatekeeper.h"

#include <string.h>

void fc_gatekeeper_init(fc_gatekeeper_t *gk) {
    memset(gk, 0, sizeof(*gk));
}

bool fc_gatekeeper_update(
    fc_gatekeeper_t *gk,
    uint32_t held_keys,
    bool on_main_menu,
    uint32_t now_ms
) {
    bool combo =
        ((held_keys & (FC_KEY_UP | FC_KEY_DOWN)) == (FC_KEY_UP | FC_KEY_DOWN)) ||
        (on_main_menu && (held_keys & FC_KEY_SHUTTER) != 0);

    if (!combo) {
        gk->holding       = false;
        gk->triggered     = false;
        gk->progress_pct  = 0;
        return false;
    }

    if (!gk->holding) {
        gk->holding       = true;
        gk->hold_start_ms = now_ms;
        gk->triggered     = false;
        gk->progress_pct  = 0;
        return false;
    }

    uint32_t elapsed = now_ms - gk->hold_start_ms;
    if (elapsed < FC_PARENT_HINT_DELAY_MS) {
        gk->progress_pct = 0;
        return false;
    }

    if (elapsed >= FC_PARENT_HOLD_MS) {
        gk->progress_pct = 100;
        if (!gk->triggered) {
            gk->triggered = true;
            return true;
        }
        return false;
    }

    uint32_t vis_elapsed = elapsed - FC_PARENT_HINT_DELAY_MS;
    uint32_t vis_total   = FC_PARENT_HOLD_MS - FC_PARENT_HINT_DELAY_MS;
    gk->progress_pct     = (uint8_t)((vis_elapsed * 100u) / vis_total);
    return false;
}

bool fc_gatekeeper_can_open_games(
    const fieldcam_state_t *st,
    bool parent_override_active
) {
    if (st->game_policy == FC_GAMES_LOCKED_OFF) {
        return false;
    }
    if (parent_override_active) {
        return true;
    }
    return st->game_policy == FC_GAMES_OPEN;
}

bool fc_gatekeeper_can_open_parent_settings(bool parent_override_active) {
    return parent_override_active;
}

void fc_settings_cycle_mode(fieldcam_state_t *st) {
    st->camera_mode = (uint8_t)((st->camera_mode + 1u) % FC_MODE_COUNT);
    fc_state_seal(st);
}

void fc_settings_cycle_game_policy(fieldcam_state_t *st) {
    st->game_policy = (uint8_t)((st->game_policy + 1u) % FC_GAMES_POLICY_COUNT);
    fc_state_seal(st);
}

void fc_settings_cycle_photo_res(fieldcam_state_t *st) {
    st->photo_res = (uint8_t)((st->photo_res + 1u) % (FC_RES_CLEAN_2X + 1u));
    fc_state_seal(st);
}

void fc_settings_cycle_sound(fieldcam_state_t *st) {
    st->sound_profile = (uint8_t)((st->sound_profile + 1u) % FC_SOUND_COUNT);
    fc_state_seal(st);
}

void fc_settings_cycle_look(fieldcam_state_t *st) {
    st->creative_look = (uint8_t)((st->creative_look + 1u) % FC_LOOK_COUNT);
    fc_state_seal(st);
}

void fc_settings_cycle_frame(fieldcam_state_t *st) {
    st->photo_frame = (uint8_t)((st->photo_frame + 1u) % FC_FRAME_COUNT);
    fc_state_seal(st);
}
