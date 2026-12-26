#include "ux_features.h"

fc_button_action_t fc_button_action(fc_screen_t screen, uint32_t key) {
    static const struct {
        fc_button_action_t shutter, up, down, left, right;
    } actions[FC_SCREEN_COUNT] = {
        [FC_SCREEN_MENU] = { FC_ACTION_SELECT, FC_ACTION_UP, FC_ACTION_DOWN,
                             FC_ACTION_LEFT, FC_ACTION_RIGHT },
        [FC_SCREEN_VIEWFINDER] = { FC_ACTION_CAPTURE, FC_ACTION_PREV_TARGET,
                                   FC_ACTION_NEXT_TARGET, FC_ACTION_FLIP_LENS, FC_ACTION_PEEK },
        [FC_SCREEN_ALBUM] = { FC_ACTION_TOGGLE_FAVOURITE, FC_ACTION_NONE, FC_ACTION_NONE,
                              FC_ACTION_PREVIOUS, FC_ACTION_NEXT },
        [FC_SCREEN_MUSIC] = { FC_ACTION_PLAY_PAUSE, FC_ACTION_VOLUME_UP, FC_ACTION_VOLUME_DOWN,
                              FC_ACTION_PREVIOUS, FC_ACTION_NEXT },
        [FC_SCREEN_VIDEO] = { FC_ACTION_TOGGLE_RECORDING, FC_ACTION_NONE, FC_ACTION_NONE,
                              FC_ACTION_NONE, FC_ACTION_NONE },
        [FC_SCREEN_STOPMOTION] = { FC_ACTION_ADD_FRAME, FC_ACTION_NONE, FC_ACTION_NONE,
                                   FC_ACTION_UNDO_FRAME, FC_ACTION_TOGGLE_GHOST }
    };

    if (key == FC_KEY_POWER_TAP) return FC_ACTION_BACK_HOME;
    if (key == FC_KEY_POWER_HOLD_2S) return FC_ACTION_SLEEP_OFF;
    if ((unsigned)screen >= FC_SCREEN_COUNT) return FC_ACTION_NONE;
    if (screen == FC_SCREEN_DEX || screen == FC_SCREEN_SETTINGS) screen = FC_SCREEN_MENU;
    switch (key) {
        case FC_KEY_SHUTTER: return actions[screen].shutter;
        case FC_KEY_UP:      return actions[screen].up;
        case FC_KEY_DOWN:    return actions[screen].down;
        case FC_KEY_LEFT:    return actions[screen].left;
        case FC_KEY_RIGHT:   return actions[screen].right;
        default:             return FC_ACTION_NONE;
    }
}

bool fc_selfie_timer_update(fc_selfie_timer_t *timer, bool enabled,
                            bool shutter_down, uint32_t now_ms) {
    bool pressed = shutter_down && !timer->shutter_down;
    timer->shutter_down = shutter_down;
    if (!timer->seconds_left) {
        if (!pressed) return false;
        if (!enabled) return true;
        timer->start_ms = now_ms;
    }
    uint32_t seconds = (now_ms - timer->start_ms) / 1000u;
    timer->seconds_left = seconds >= 3u ? 0u : 3u - seconds;
    return timer->seconds_left == 0;
}

bool fc_music_dimmer_update(fc_music_dimmer_t *dimmer, bool playing,
                           bool key_pressed, uint32_t now_ms) {
    if (!dimmer->playing || key_pressed) dimmer->last_activity_ms = now_ms;
    dimmer->playing = playing;
    dimmer->dimmed = playing && now_ms - dimmer->last_activity_ms >= FC_MUSIC_DIM_MS;
    return dimmer->dimmed;
}

void fc_sleep_timer_init(fc_sleep_timer_t *timer, uint32_t now_ms) {
    timer->last_activity_ms = now_ms;
    timer->timeout_ms = FC_SLEEP_DEFAULT_MS;
    timer->state = FC_AWAKE;
}

fc_sleep_state_t fc_sleep_timer_update(fc_sleep_timer_t *timer, bool key_pressed,
                                       bool video_active, bool music_active, uint32_t now_ms) {
    if (key_pressed || video_active || music_active) {
        timer->last_activity_ms = now_ms;
        timer->state = FC_AWAKE;
    } else if (now_ms - timer->last_activity_ms >= timer->timeout_ms) {
        timer->state = FC_SLEEPING;
    }
    return timer->state;
}

bool fc_stopmotion_add(fc_stopmotion_t *motion) {
    if (motion->frame_count >= FC_STOPMOTION_MAX) return false;
    motion->frame_count++;
    return true;
}

bool fc_stopmotion_undo(fc_stopmotion_t *motion) {
    if (!motion->frame_count) return false;
    motion->frame_count--;
    return true;
}

void fc_stopmotion_toggle_ghost(fc_stopmotion_t *motion) {
    motion->ghost_enabled = !motion->ghost_enabled;
}

uint8_t fc_stopmotion_ghost_pct(const fc_stopmotion_t *motion) {
    return motion->ghost_enabled && motion->frame_count ? 25u : 0u;
}
