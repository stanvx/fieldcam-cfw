#include "explorer_state.h"
#include "fallback_pack.h"
#include "gatekeeper.h"
#include "hud_renderer.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_state_checksum_and_corruption(void) {
    fieldcam_state_t st;
    fc_state_init_default(&st);
    assert(sizeof(st) == 512);
    assert(fc_state_validate(&st));
    assert(st.camera_mode == FC_MODE_POINT_AND_SHOOT);
    assert(st.photo_res == FC_RES_NATIVE_VGA);

    /* Corrupt a single byte and confirm checksum rejects it */
    st.dex_caught_bits[0] ^= 0x01u;
    assert(!fc_state_validate(&st));
}

static void test_owner_name_and_config_txt(void) {
    fieldcam_state_t st;
    char title[32];
    fc_state_init_default(&st);

    fc_state_format_boot_title(&st, title, sizeof(title));
    assert(strcmp(title, "FIELD CAM") == 0);

    const char *cfg =
        "# Parent config\n"
        "owner = sam\n"
        "mode = FILM_ROLL\n"
        "games = HIDDEN_HOLD\n"
        "photo_res = CLEAN_2X\n"
        "sound = SILENT\n"
        "look = SUNNY_FILM\n"
        "frame = BOTANICAL\n"
        "film_roll_limit = 18\n";

    fc_state_apply_config_txt(&st, cfg);
    assert(fc_state_validate(&st));
    assert(strcmp(st.owner_name, "SAM") == 0);
    assert(st.camera_mode == FC_MODE_FILM_ROLL);
    assert(st.game_policy == FC_GAMES_HIDDEN_HOLD);
    assert(st.photo_res == FC_RES_CLEAN_2X);
    fc_settings_cycle_photo_res(&st);
    assert(st.photo_res == FC_RES_NATIVE_VGA);
    fc_state_apply_config_txt(&st, "PHOTO_RES=CLEAN_2X\nPHOTO_RES=5MP\n");
    assert(st.photo_res == FC_RES_NATIVE_VGA);
    fc_state_apply_config_txt(&st, "PHOTO_RES=CLEAN_2X\nPHOTO_RES=4MP\n");
    assert(st.photo_res == FC_RES_NATIVE_VGA);
    assert(st.sound_profile == FC_SOUND_SILENT);
    assert(st.creative_look == FC_LOOK_SUNNY_FILM);
    assert(st.photo_frame == FC_FRAME_BOTANICAL);
    assert(st.film_roll_limit == 18);

    /* Unterminated 16-byte owner_name must fail validation and never OOB-read on format */
    memset(st.owner_name, 'A', sizeof(st.owner_name));
    fc_state_seal(&st);
    assert(!fc_state_validate(&st));
    fc_state_format_boot_title(&st, title, sizeof(title));
    assert(title[0] == 'A');
}

static void test_field_dex_collection_and_gatekeeper(void) {
    fieldcam_state_t st;
    fc_state_init_default(&st);
    assert(!fc_gatekeeper_can_open_games(&st, false));
    assert(fc_gatekeeper_can_open_games(&st, true));

    fieldcam_state_t plain = st;
    assert(fc_state_record_capture(&plain, 0) == FC_CAPTURE_PLAIN);
    assert(fc_state_dex_caught_count(&plain) == 0);
    st.camera_mode = FC_MODE_EXPLORER;
    /* Discovering a Field Dex entry for the first time vs upgrading its photo */
    assert(fc_state_record_capture(&st, 0) == FC_CAPTURE_NEW_DISCOVERY);
    assert(fc_state_is_dex_caught(&st, 0));
    assert(fc_state_dex_caught_count(&st) == 1);

    /* Retaking the same entry upgrades the photo instead of duplicating count */
    assert(fc_state_record_capture(&st, 0) == FC_CAPTURE_UPGRADED_SHOT);
    assert(fc_state_dex_caught_count(&st) == 1);

    /* Catching 5 entries does NOT unlock games (games stay parent-controlled) */
    for (uint8_t i = 1; i < 5; ++i) {
        assert(fc_state_record_capture(&st, i) == FC_CAPTURE_NEW_DISCOVERY);
    }
    assert(fc_state_dex_caught_count(&st) == 5);
    assert(!fc_gatekeeper_can_open_games(&st, false));

    /* LOCKED_OFF blocks games even with parent override */
    st.game_policy = FC_GAMES_LOCKED_OFF;
    assert(!fc_gatekeeper_can_open_games(&st, true));

    /* 3-second parent hold combo timing */
    fc_gatekeeper_t gk;
    fc_gatekeeper_init(&gk);
    assert(!fc_gatekeeper_update(&gk, FC_KEY_SHUTTER, true, 1000));
    assert(!fc_gatekeeper_update(&gk, FC_KEY_SHUTTER, true, 1500));
    assert(gk.progress_pct == 0); /* Still hidden under 600ms */
    assert(!fc_gatekeeper_update(&gk, FC_KEY_SHUTTER, true, 2800));
    assert(gk.progress_pct == 50);
    assert(!fc_gatekeeper_update(&gk, FC_KEY_SHUTTER, true, 3400));
    assert(gk.progress_pct > 50 && gk.progress_pct < 100);
    assert(fc_gatekeeper_update(&gk, FC_KEY_SHUTTER, true, 4000)); /* Rising edge at 3000ms */
    assert(!fc_gatekeeper_update(&gk, FC_KEY_SHUTTER, true, 4500)); /* No repeat trigger */
}

static void test_dirty_rect_hud_zero_idle_work(void) {
    static uint8_t osd[FC_SCREEN_W * FC_SCREEN_H];
    memset(osd, 0, sizeof(osd));

    fieldcam_state_t st;
    fc_state_init_default(&st);

    fc_hud_t hud;
    fc_hud_init(&hud);

    assert(!fc_hud_render(&hud, &st, osd, 0));
    st.camera_mode = FC_MODE_EXPLORER;
    /* First hunt frame paints top bar + brackets */
    assert(fc_hud_render(&hud, &st, osd, 100));
    assert(hud.pixels_written_last_frame > 0);

    /* Next idle frame does ZERO pixel writes */
    assert(!fc_hud_render(&hud, &st, osd, 116));
    assert(hud.pixels_written_last_frame == 0);

    /* Missing SD photo -> top bar stays ink, no placeholder box drawn */
    assert(osd[10 * FC_SCREEN_W + 10] == 1);

    /* Real SD photo present -> isolated badge update writes only 576 px (44x reduction!) */
    fc_hud_set_target_has_photo(&hud, true);
    assert(fc_hud_render(&hud, &st, osd, 500));
    assert(hud.pixels_written_last_frame == 576u);
    assert(osd[10 * FC_SCREEN_W + 10] == 4u); /* Unified FCRD PAL_WHITE = 4 */

    fc_hud_trigger_peek(&hud, 1000);
    assert(fc_hud_render(&hud, &st, osd, 1000));
    assert(!fc_hud_render(&hud, &st, osd, 2000));
    assert(fc_hud_render(&hud, &st, osd, 3000)); /* Auto-cleared */
    assert(!hud.peek_visible);

    /* Switching to a target without a photo clears ONLY the 24x24 badge (576 px) */
    fc_hud_set_target_has_photo(&hud, false);
    assert(fc_hud_render(&hud, &st, osd, 3100));
    assert(hud.pixels_written_last_frame == 576u);
    assert(osd[10 * FC_SCREEN_W + 10] == 1u);

    /* Unsigned wrap-around timer check across UINT32_MAX */
    fc_hud_trigger_peek(&hud, 0xFFFFFE00u);
    assert(fc_hud_render(&hud, &st, osd, 0xFFFFFE00u));
    assert(!fc_hud_render(&hud, &st, osd, 0x00000400u)); /* 1536ms elapsed < 2000ms */
    assert(fc_hud_render(&hud, &st, osd, 0x00000600u));  /* 2048ms elapsed >= 2000ms */
    assert(!hud.peek_visible);
}

static void test_flash_fallback_pack_budget(void) {
    assert(FALLBACK_SPRITE_COUNT == 10);
    assert(FALLBACK_TOTAL_BYTES <= 15 * 1024);
}

int main(void) {
    test_state_checksum_and_corruption();
    test_owner_name_and_config_txt();
    test_field_dex_collection_and_gatekeeper();
    test_dirty_rect_hud_zero_idle_work();
    test_flash_fallback_pack_budget();
    printf("All native C FieldCam explorer tests passed (fallback=%u bytes <= 15360).\n",
           (unsigned)FALLBACK_TOTAL_BYTES);
    return 0;
}
