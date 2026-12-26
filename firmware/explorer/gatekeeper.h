#ifndef FIELDCAM_GATEKEEPER_H
#define FIELDCAM_GATEKEEPER_H

#include "explorer_state.h"
#include <stdbool.h>
#include <stdint.h>

#define FC_PARENT_HOLD_MS          3000u
#define FC_PARENT_HINT_DELAY_MS    600u

#define FC_KEY_SHUTTER (1u << 0)
#define FC_KEY_UP      (1u << 1)
#define FC_KEY_DOWN    (1u << 2)
#define FC_KEY_LEFT    (1u << 3)
#define FC_KEY_RIGHT   (1u << 4)

typedef struct {
    bool     holding;
    uint32_t hold_start_ms;
    bool     triggered;
    uint8_t  progress_pct; /* 0..100, stays 0 during first 600ms */
} fc_gatekeeper_t;

void fc_gatekeeper_init(fc_gatekeeper_t *gk);

/* Returns true on the rising edge when 3-second parent override completes. */
bool fc_gatekeeper_update(
    fc_gatekeeper_t *gk,
    uint32_t held_keys,
    bool on_main_menu,
    uint32_t now_ms
);

/* Checks whether Games may be entered right now under current policy. */
bool fc_gatekeeper_can_open_games(
    const fieldcam_state_t *st,
    bool parent_override_active
);

/* Checks whether destructive actions (Delete All / Format / Settings) are allowed. */
bool fc_gatekeeper_can_open_parent_settings(bool parent_override_active);

/* On-device Parent Settings customization helpers */
void fc_settings_cycle_mode(fieldcam_state_t *st);
void fc_settings_cycle_game_policy(fieldcam_state_t *st);
void fc_settings_cycle_photo_res(fieldcam_state_t *st);
void fc_settings_cycle_sound(fieldcam_state_t *st);
void fc_settings_cycle_look(fieldcam_state_t *st);
void fc_settings_cycle_frame(fieldcam_state_t *st);

#endif /* FIELDCAM_GATEKEEPER_H */
