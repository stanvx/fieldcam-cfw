#ifndef FIELDCAM_UX_FEATURES_H
#define FIELDCAM_UX_FEATURES_H

#include "gatekeeper.h"

#define FC_KEY_POWER_TAP     (1u << 5)
#define FC_KEY_POWER_HOLD_2S (1u << 6)
#define FC_MUSIC_DIM_MS      10000u
#define FC_SLEEP_DEFAULT_MS  180000u
#define FC_STOPMOTION_MAX    999u

typedef enum {
    FC_SCREEN_MENU, FC_SCREEN_VIEWFINDER, FC_SCREEN_DEX, FC_SCREEN_SETTINGS,
    FC_SCREEN_ALBUM, FC_SCREEN_MUSIC, FC_SCREEN_VIDEO, FC_SCREEN_STOPMOTION,
    FC_SCREEN_COUNT
} fc_screen_t;

typedef enum {
    FC_ACTION_NONE, FC_ACTION_BACK_HOME, FC_ACTION_SLEEP_OFF,
    FC_ACTION_SELECT, FC_ACTION_UP, FC_ACTION_DOWN, FC_ACTION_LEFT, FC_ACTION_RIGHT,
    FC_ACTION_CAPTURE, FC_ACTION_PREV_TARGET, FC_ACTION_NEXT_TARGET,
    FC_ACTION_FLIP_LENS, FC_ACTION_PEEK, FC_ACTION_TOGGLE_FAVOURITE,
    FC_ACTION_PREVIOUS, FC_ACTION_NEXT, FC_ACTION_PLAY_PAUSE,
    FC_ACTION_VOLUME_UP, FC_ACTION_VOLUME_DOWN, FC_ACTION_TOGGLE_RECORDING,
    FC_ACTION_ADD_FRAME, FC_ACTION_UNDO_FRAME, FC_ACTION_TOGGLE_GHOST
} fc_button_action_t;

/* Pass one resolved key event after gatekeeper consumes holds and chords. */
fc_button_action_t fc_button_action(fc_screen_t screen, uint32_t key);

typedef struct {
    uint32_t start_ms;
    uint8_t seconds_left;
    bool shutter_down;
} fc_selfie_timer_t;

/* Zero-initialize. Sample enabled on press. True requests exactly one capture. */
bool fc_selfie_timer_update(fc_selfie_timer_t *timer, bool enabled,
                            bool shutter_down, uint32_t now_ms);

typedef struct {
    uint32_t last_activity_ms;
    bool playing;
    bool dimmed;
} fc_music_dimmer_t;

/* Zero-initialize. Returns the desired backlight state (true = dim). */
bool fc_music_dimmer_update(fc_music_dimmer_t *dimmer, bool playing,
                           bool key_pressed, uint32_t now_ms);

typedef enum { FC_AWAKE, FC_SLEEPING } fc_sleep_state_t;
typedef struct {
    uint32_t last_activity_ms;
    uint32_t timeout_ms;
    fc_sleep_state_t state;
} fc_sleep_timer_t;

void fc_sleep_timer_init(fc_sleep_timer_t *timer, uint32_t now_ms);
fc_sleep_state_t fc_sleep_timer_update(fc_sleep_timer_t *timer, bool key_pressed,
                                       bool video_active, bool music_active, uint32_t now_ms);

typedef struct {
    uint16_t frame_count;
    bool ghost_enabled;
} fc_stopmotion_t;

/* Start at zero. Add after a successful save. False means no frame count change. */
bool fc_stopmotion_add(fc_stopmotion_t *motion);
bool fc_stopmotion_undo(fc_stopmotion_t *motion);
void fc_stopmotion_toggle_ghost(fc_stopmotion_t *motion);
uint8_t fc_stopmotion_ghost_pct(const fc_stopmotion_t *motion);

#endif
