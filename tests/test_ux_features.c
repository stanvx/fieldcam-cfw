#include "ux_features.h"

#include <assert.h>
#include <stdio.h>

static void test_buttons(void) {
    for (int s = 0; s < FC_SCREEN_COUNT; ++s) {
        assert(fc_button_action(s, FC_KEY_POWER_TAP) == FC_ACTION_BACK_HOME);
        assert(fc_button_action(s, FC_KEY_POWER_HOLD_2S) == FC_ACTION_SLEEP_OFF);
        assert(fc_button_action(s, FC_KEY_UP | FC_KEY_DOWN) == FC_ACTION_NONE);
    }
    assert(fc_button_action(FC_SCREEN_COUNT, FC_KEY_SHUTTER) == FC_ACTION_NONE);
    assert(fc_button_action(FC_SCREEN_MENU, FC_KEY_SHUTTER) == FC_ACTION_SELECT);
    assert(fc_button_action(FC_SCREEN_DEX, FC_KEY_UP) == FC_ACTION_UP);
    assert(fc_button_action(FC_SCREEN_SETTINGS, FC_KEY_DOWN) == FC_ACTION_DOWN);
    assert(fc_button_action(FC_SCREEN_VIEWFINDER, FC_KEY_LEFT) == FC_ACTION_FLIP_LENS);
    assert(fc_button_action(FC_SCREEN_VIEWFINDER, FC_KEY_RIGHT) == FC_ACTION_PEEK);
    assert(fc_button_action(FC_SCREEN_VIEWFINDER, FC_KEY_SHUTTER) == FC_ACTION_CAPTURE);
    assert(fc_button_action(FC_SCREEN_ALBUM, FC_KEY_SHUTTER) == FC_ACTION_TOGGLE_FAVOURITE);
    assert(fc_button_action(FC_SCREEN_MUSIC, FC_KEY_SHUTTER) == FC_ACTION_PLAY_PAUSE);
    assert(fc_button_action(FC_SCREEN_VIDEO, FC_KEY_SHUTTER) == FC_ACTION_TOGGLE_RECORDING);
    assert(fc_button_action(FC_SCREEN_STOPMOTION, FC_KEY_LEFT) == FC_ACTION_UNDO_FRAME);
    assert(fc_button_action(FC_SCREEN_STOPMOTION, FC_KEY_RIGHT) == FC_ACTION_TOGGLE_GHOST);
}

static void test_selfie(void) {
    fc_selfie_timer_t t = {0};
    uint32_t start = UINT32_MAX - 500u;
    assert(!fc_selfie_timer_update(&t, true, true, start) && t.seconds_left == 3);
    assert(!fc_selfie_timer_update(&t, true, false, start + 999) && t.seconds_left == 3);
    assert(!fc_selfie_timer_update(&t, true, true, start + 1000) && t.seconds_left == 2);
    assert(!fc_selfie_timer_update(&t, true, true, start + 2000) && t.seconds_left == 1);
    assert(!fc_selfie_timer_update(&t, true, true, start + 2999));
    assert(fc_selfie_timer_update(&t, true, true, start + 3000) && !t.seconds_left);
    assert(!fc_selfie_timer_update(&t, true, true, start + 6000));
    assert(!fc_selfie_timer_update(&t, false, false, start + 6001));
    assert(fc_selfie_timer_update(&t, false, true, start + 6002));
    assert(!fc_selfie_timer_update(&t, false, true, start + 6003));
}

static void test_music(void) {
    fc_music_dimmer_t d = {0};
    assert(!fc_music_dimmer_update(&d, true, false, 50000));
    assert(!fc_music_dimmer_update(&d, true, false, 59999));
    assert(fc_music_dimmer_update(&d, true, false, 60000) && d.playing);
    assert(!fc_music_dimmer_update(&d, true, true, 60001));
    assert(!fc_music_dimmer_update(&d, true, false, 70000));
    assert(fc_music_dimmer_update(&d, true, false, 70001));
    assert(!fc_music_dimmer_update(&d, false, false, 70002));
    assert(!fc_music_dimmer_update(&d, true, false, 90000));
}

static void test_sleep(void) {
    fc_sleep_timer_t t;
    fc_sleep_timer_init(&t, 100);
    assert(fc_sleep_timer_update(&t, false, false, false, 180099) == FC_AWAKE);
    assert(fc_sleep_timer_update(&t, false, false, false, 180100) == FC_SLEEPING);
    assert(fc_sleep_timer_update(&t, true, false, false, 180101) == FC_AWAKE);
    assert(fc_sleep_timer_update(&t, false, false, false, 360100) == FC_AWAKE);
    assert(fc_sleep_timer_update(&t, false, true, false, 360101) == FC_AWAKE);
    assert(fc_sleep_timer_update(&t, false, false, true, 540101) == FC_AWAKE);
    assert(fc_sleep_timer_update(&t, false, false, false, 720100) == FC_AWAKE);
    assert(fc_sleep_timer_update(&t, false, false, false, 720101) == FC_SLEEPING);
}

static void test_stopmotion(void) {
    fc_stopmotion_t m = {0};
    assert(!fc_stopmotion_undo(&m));
    fc_stopmotion_toggle_ghost(&m);
    assert(fc_stopmotion_ghost_pct(&m) == 0);
    assert(fc_stopmotion_add(&m) && fc_stopmotion_ghost_pct(&m) == 25);
    assert(fc_stopmotion_undo(&m) && fc_stopmotion_ghost_pct(&m) == 0);
    for (int i = 0; i < 999; ++i) assert(fc_stopmotion_add(&m));
    assert(!fc_stopmotion_add(&m) && m.frame_count == 999);
    fc_stopmotion_toggle_ghost(&m);
    assert(fc_stopmotion_ghost_pct(&m) == 0);
    assert(fc_stopmotion_undo(&m) && m.frame_count == 998);
}

int main(void) {
    test_buttons();
    test_selfie();
    test_music();
    test_sleep();
    test_stopmotion();
    puts("PASS: buttons, selfie countdown, music dimmer, idle sleep, stop-motion");
    return 0;
}
