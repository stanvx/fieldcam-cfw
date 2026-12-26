/*
 * FieldCam CFW — Native XYX-4M Explorer Application (EXPLORER.BIN)
 *
 * Runs directly on the camera's OR1K-LE CPU in true-color 320x240 NV21 (YUV420).
 * Implements:
 *   1. FIELD DEX  — Illustrated 16-card discovery journal with real studio .YCA artwork from SD
 *   2. COLOR LAB  — Hungry Monster & Color Alchemy crafting lab (uses MONSTER.YCA + color_engine)
 *   3. PARENT     — Gatekept Parent Settings (Resolution, Games Policy, Sound, Sleep) -> STATE.BIN
 *   4. ARCADE     — Parent-gated stock mini-game launcher (locked off by default)
 */
#include "xyx_svc.h"
#include "explorer_state.h"
#include "color_engine.h"

/* ---------- YUV420 (NV21) True-Color Palette (BT.601) ---------- */
typedef struct {
    uint8_t y;
    uint8_t u;
    uint8_t v;
} yuv_t;

/* Design tokens: Deep Slate #12161F, Card #1E2536, Cream #F8F6F0, Gold #F5C542 */
static const yuv_t COL_BG      = {  21u, 134u, 124u }; /* #12161F */
static const yuv_t COL_SURFACE = {  37u, 138u, 123u }; /* #1E2536 */
static const yuv_t COL_BORDER  = {  64u, 138u, 124u }; /* #384359 */
static const yuv_t COL_CREAM   = { 246u, 125u, 129u }; /* #F8F6F0 */
static const yuv_t COL_GOLD    = { 201u,  67u, 159u }; /* #F5C542 */
static const yuv_t COL_TEXT    = { 244u, 127u, 128u }; /* #F4F4F4 */
static const yuv_t COL_MUTED   = { 150u, 135u, 124u }; /* #8D99AE */
static const yuv_t COL_GREEN   = { 154u,  96u,  76u }; /* #2ECC71 */
static const yuv_t COL_RED     = { 109u, 102u, 204u }; /* #E74C3C */
static const yuv_t COL_PINK    = { 142u, 156u, 190u }; /* #E86CA8 */
static const yuv_t COL_DARK    = {  14u, 130u, 126u }; /* #0B0E14 */

/* ---------- Minimal 5x7 Uppercase + Digit + Symbol Font ---------- */
static const uint8_t FONT5X7[48][5] = {
    /* 0..9 */
    {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39},
    {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E},
    /* A..Z (indices 10..35) */
    {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36},
    {0x3E,0x41,0x41,0x41,0x22}, {0x7F,0x41,0x41,0x22,0x1C},
    {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01},
    {0x3E,0x41,0x49,0x49,0x7A}, {0x7F,0x08,0x08,0x08,0x7F},
    {0x00,0x41,0x7F,0x41,0x00}, {0x20,0x40,0x41,0x3F,0x01},
    {0x7F,0x08,0x14,0x22,0x41}, {0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F},
    {0x3E,0x41,0x41,0x41,0x3E}, {0x7F,0x09,0x09,0x09,0x06},
    {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31}, {0x01,0x01,0x7F,0x01,0x01},
    {0x3F,0x40,0x40,0x40,0x3F}, {0x1F,0x20,0x40,0x20,0x1F},
    {0x3F,0x40,0x38,0x40,0x3F}, {0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43},
    /* 36..47: space, '#', '/', '-', '+', '=', ':', '!', '*', '.', '(', ')' */
    {0x00,0x00,0x00,0x00,0x00}, {0x14,0x7F,0x14,0x7F,0x14},
    {0x20,0x10,0x08,0x04,0x02}, {0x08,0x08,0x08,0x08,0x08},
    {0x08,0x08,0x3E,0x08,0x08}, {0x14,0x14,0x14,0x14,0x14},
    {0x00,0x36,0x36,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00},
    {0x14,0x08,0x3E,0x08,0x14}, {0x00,0x60,0x60,0x00,0x00},
    {0x00,0x1C,0x22,0x41,0x00}, {0x00,0x41,0x22,0x1C,0x00}
};

static int glyph_idx(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'Z') return 10 + (c - 'A');
    if (c >= 'a' && c <= 'z') return 10 + (c - 'a');
    switch (c) {
        case '#': return 37;
        case '/': return 38;
        case '-': return 39;
        case '+': return 40;
        case '=': return 41;
        case ':': return 42;
        case '!': return 43;
        case '*': return 44;
        case '.': return 45;
        case '(': return 46;
        case ')': return 47;
        default:  return 36;
    }
}

/* ---------- NV21 Framebuffer Drawing Primitives ---------- */
static void fb_fill_rect(uint8_t *fb, int x, int y, int w, int h, yuv_t c)
{
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = (x + w) > 320 ? 320 : (x + w);
    int y1 = (y + h) > 240 ? 240 : (y + h);
    int j, i;
    uint8_t *uv = fb + XYX_FB_Y_SIZE;

    for (j = y0; j < y1; j++) {
        uint8_t *row = fb + j * 320;
        for (i = x0; i < x1; i++) {
            row[i] = c.y;
        }
    }
    for (j = (y0 & ~1); j < y1; j += 2) {
        uint8_t *urow = uv + (j >> 1) * 320;
        for (i = (x0 & ~1); i < x1; i += 2) {
            urow[i]     = c.v;
            urow[i + 1] = c.u;
        }
    }
}

static void fb_draw_border(uint8_t *fb, int x, int y, int w, int h, int t, yuv_t c)
{
    fb_fill_rect(fb, x, y, w, t, c);
    fb_fill_rect(fb, x, y + h - t, w, t, c);
    fb_fill_rect(fb, x, y, t, h, c);
    fb_fill_rect(fb, x + w - t, y, t, h, c);
}

static void fb_draw_char(uint8_t *fb, int x, int y, char ch, yuv_t c, int scale)
{
    const uint8_t *g = FONT5X7[glyph_idx(ch)];
    int col, row;
    for (col = 0; col < 5; col++) {
        uint8_t bits = g[col];
        for (row = 0; row < 7; row++) {
            if (bits & (1u << row)) {
                fb_fill_rect(fb, x + col * scale, y + row * scale, scale, scale, c);
            }
        }
    }
}

static void fb_draw_text(uint8_t *fb, int x, int y, const char *s, yuv_t c, int scale)
{
    int cx = x;
    while (*s) {
        fb_draw_char(fb, cx, y, *s, c, scale);
        cx += 6 * scale;
        s++;
    }
}

static void fb_draw_num(uint8_t *fb, int x, int y, uint32_t v, yuv_t c, int scale)
{
    char buf[12];
    int n = 0;
    if (v == 0u) {
        buf[n++] = '0';
    } else {
        char tmp[12];
        int k = 0;
        while (v > 0u && k < 10) {
            tmp[k++] = (char)('0' + (v % 10u));
            v /= 10u;
        }
        while (k > 0) {
            buf[n++] = tmp[--k];
        }
    }
    buf[n] = '\0';
    fb_draw_text(fb, x, y, buf, c, scale);
}

static void fb_blit_yca(uint8_t *fb, int dx, int dy, const uint8_t *yca, uint32_t yca_len)
{
    uint16_t w, h;
    uint32_t y_sz, uv_sz;
    const uint8_t *src_y, *src_uv;
    uint8_t *dst_uv = fb + XYX_FB_Y_SIZE;
    int j, i;

    if (!yca || yca_len < 8u) return;
    if (yca[0] != 'F' || yca[1] != 'C' || yca[2] != 'Y' || yca[3] != 'C') return;
    w = (uint16_t)(yca[4] | ((uint16_t)yca[5] << 8));
    h = (uint16_t)(yca[6] | ((uint16_t)yca[7] << 8));
    y_sz = (uint32_t)w * (uint32_t)h;
    uv_sz = y_sz >> 1;
    if (8u + y_sz + uv_sz > yca_len) return;

    src_y = yca + 8u;
    src_uv = src_y + y_sz;

    /* Align destination to even coordinates for clean NV21 chroma */
    dx &= ~1;
    dy &= ~1;

    for (j = 0; j < (int)h; j++) {
        int py = dy + j;
        if (py < 0 || py >= 240) continue;
        for (i = 0; i < (int)w; i++) {
            int px = dx + i;
            if (px >= 0 && px < 320) {
                fb[py * 320 + px] = src_y[j * w + i];
            }
        }
    }
    for (j = 0; j < (int)(h >> 1); j++) {
        int py = (dy >> 1) + j;
        if (py < 0 || py >= 120) continue;
        for (i = 0; i < (int)w; i += 2) {
            int px = dx + i;
            if (px >= 0 && px + 1 < 320) {
                dst_uv[py * 320 + px]     = src_uv[j * w + i];
                dst_uv[py * 320 + px + 1] = src_uv[j * w + i + 1];
            }
        }
    }
}

/* ---------- Field Dex Built-in Catalog (16 Featured Cards) ---------- */
typedef struct {
    uint8_t     id;
    const char *name;
    const char *yca_path;
    yuv_t       swatch;
    uint8_t     is_color;
} dex_card_t;

static const dex_card_t DEX_CARDS[16] = {
    { 11u, "LEAF",   "CARDS/C011.YCA", { 154u,  96u,  76u }, 0u },
    { 12u, "BUG",    "CARDS/C012.YCA", { 109u, 102u, 204u }, 0u },
    { 13u, "FLOWER", "CARDS/C013.YCA", { 201u,  67u, 159u }, 0u },
    { 14u, "BARK",   "CARDS/C014.YCA", { 102u, 112u, 146u }, 0u },
    { 15u, "CLOUD",  "CARDS/C015.YCA", { 220u, 140u, 120u }, 0u },
    { 19u, "TOY",    "CARDS/C019.YCA", { 121u, 189u,  83u }, 0u },
    { 20u, "WHEEL",  "CARDS/C020.YCA", { 156u,  68u, 184u }, 0u },
    { 21u, "BOOK",   "CARDS/C021.YCA", { 142u, 156u, 190u }, 0u },
    { 23u, "SHINY",  "CARDS/C023.YCA", { 215u,  78u, 145u }, 0u },
    { 24u, "SOFT",   "CARDS/C024.YCA", { 235u, 128u, 128u }, 0u },
    {  1u, "RED",    0,                { 109u, 102u, 204u }, 1u },
    {  2u, "YELLOW", 0,                { 201u,  67u, 159u }, 1u },
    {  3u, "GREEN",  0,                { 154u,  96u,  76u }, 1u },
    {  4u, "BLUE",   0,                { 121u, 189u,  83u }, 1u },
    {  5u, "ORANGE", 0,                { 156u,  68u, 184u }, 1u },
    {  6u, "PINK",   0,                { 142u, 156u, 190u }, 1u }
};

/* ---------- SD File Helpers ---------- */
static uint32_t sd_read_file(const fc_xyx_svc_t *svc, const char *path, uint8_t *buf, uint32_t max_len)
{
    int fd = svc->f_open(path, 1);
    uint32_t sz;
    int got;
    if (fd < 0) return 0u;
    sz = svc->f_size(fd);
    if (sz == 0u || sz > max_len) {
        svc->f_close(fd);
        return 0u;
    }
    got = svc->f_read(fd, buf, sz);
    svc->f_close(fd);
    return (got > 0) ? (uint32_t)got : 0u;
}

static void sd_save_state(const fc_xyx_svc_t *svc, fieldcam_state_t *st)
{
    int fd;
    fc_state_seal(st);
    fd = svc->f_open("STATE.BIN", 0xB);
    if (fd >= 0) {
        svc->f_write(fd, st, (uint32_t)sizeof(fieldcam_state_t));
        svc->f_close(fd);
    }
}

static void sd_load_state(const fc_xyx_svc_t *svc, fieldcam_state_t *st)
{
    fieldcam_state_t tmp;
    fc_state_init_default(st);
    if (sd_read_file(svc, "STATE.BIN", (uint8_t *)&tmp, (uint32_t)sizeof(tmp)) == (uint32_t)sizeof(tmp)) {
        if (fc_state_validate(&tmp)) {
            svc->memcpy_fn(st, &tmp, (uint32_t)sizeof(tmp));
        }
    }
}

/* ---------- Card Artwork Cache (holds up to 6 visible 64x64 cards + Monster) ---------- */
#define YCA_CARD_MAX 6200u
#define YCA_MON_MAX  9700u

typedef struct {
    int      card_idx;
    uint32_t len;
    uint8_t  data[YCA_CARD_MAX];
} card_slot_t;

typedef struct {
    fieldcam_state_t state;
    uint8_t          tab;          /* 0=Field Dex, 1=Color Lab, 2=Parent, 3=Arcade */
    uint8_t          dex_sel;      /* 0..15 */
    uint8_t          dex_detail;   /* 0=grid, 1=detail view */
    uint8_t          lab_slot_a;   /* 0..3 (Red,Yellow,Green,Blue) */
    uint8_t          lab_slot_b;   /* 0..3 */
    uint8_t          lab_cursor;   /* 0=slot A, 1=slot B, 2=mix */
    uint8_t          lab_crafted;  /* bitmask of 4 alchemy recipes */
    uint8_t          parent_unlock;/* 0..2 = presses needed, 3 = unlocked */
    uint8_t          parent_row;   /* 0..3 */
    uint8_t          arcade_sel;   /* 0..3 */
    uint8_t          dirty_state;
    card_slot_t      slots[6];
    uint32_t         mon_len;
    uint8_t          mon_data[YCA_MON_MAX];
} app_ctx_t;

static const uint8_t *get_card_yca(const fc_xyx_svc_t *svc, app_ctx_t *app, int idx, uint32_t *out_len)
{
    int slot = idx % 6;
    if (idx < 0 || idx >= 16 || !DEX_CARDS[idx].yca_path) {
        *out_len = 0u;
        return 0;
    }
    if (app->slots[slot].card_idx != idx) {
        app->slots[slot].card_idx = idx;
        app->slots[slot].len = sd_read_file(svc, DEX_CARDS[idx].yca_path, app->slots[slot].data, YCA_CARD_MAX);
    }
    *out_len = app->slots[slot].len;
    return (app->slots[slot].len > 0u) ? app->slots[slot].data : 0;
}

/* ---------- Screen Renderers ---------- */
static void draw_top_bar(uint8_t *fb, const app_ctx_t *app)
{
    static const char *TABS[4] = { "DEX", "LAB", "PARENT", "ARCADE" };
    int i;
    fb_fill_rect(fb, 0, 0, 320, 28, COL_DARK);
    fb_fill_rect(fb, 0, 27, 320, 1, COL_BORDER);
    for (i = 0; i < 4; i++) {
        int tx = 8 + i * 76;
        int active = (app->tab == (uint8_t)i);
        fb_fill_rect(fb, tx, 4, 72, 20, active ? COL_GOLD : COL_SURFACE);
        fb_draw_text(fb, tx + 8, 10, TABS[i], active ? COL_DARK : COL_MUTED, 1);
    }
}

static void draw_footer(uint8_t *fb, const char *hint)
{
    fb_fill_rect(fb, 0, 222, 320, 18, COL_DARK);
    fb_fill_rect(fb, 0, 221, 320, 1, COL_BORDER);
    fb_draw_text(fb, 10, 227, hint, COL_MUTED, 1);
}

static void render_field_dex(const fc_xyx_svc_t *svc, uint8_t *fb, app_ctx_t *app)
{
    uint16_t found_cnt = fc_state_dex_caught_count(&app->state);
    int page = app->dex_sel / 6;
    int start = page * 6;
    int i;

    draw_top_bar(fb, app);

    if (app->dex_detail) {
        const dex_card_t *c = &DEX_CARDS[app->dex_sel];
        int col = fc_state_is_dex_caught(&app->state, c->id) ? 1 : 0;
        uint32_t ylen = 0u;
        const uint8_t *yca = get_card_yca(svc, app, app->dex_sel, &ylen);

        fb_fill_rect(fb, 20, 38, 280, 174, COL_SURFACE);
        fb_draw_border(fb, 20, 38, 280, 174, 2, col ? COL_GOLD : COL_BORDER);

        fb_fill_rect(fb, 36, 56, 80, 80, c->is_color ? c->swatch : COL_CREAM);
        if (yca) {
            fb_blit_yca(fb, 44, 64, yca, ylen);
        }
        fb_draw_border(fb, 36, 56, 80, 80, 2, col ? COL_GOLD : COL_BORDER);

        fb_draw_text(fb, 132, 58, "#", COL_GOLD, 2);
        fb_draw_num(fb, 148, 58, (uint32_t)(app->dex_sel + 1), COL_GOLD, 2);
        fb_draw_text(fb, 132, 82, c->name, COL_TEXT, 2);
        fb_draw_text(fb, 132, 114, col ? "DISCOVERED *" : "UNFOUND", col ? COL_GREEN : COL_MUTED, 1);
        fb_draw_text(fb, 36, 156, "OK: TOGGLE FOUND", COL_GOLD, 1);
        fb_draw_text(fb, 36, 176, "BACK: RETURN TO GRID", COL_MUTED, 1);
        draw_footer(fb, "FIELDCAM DEX - COLLECT BY EXPLORING");
        return;
    }

    /* Progress strip */
    fb_draw_text(fb, 12, 33, "FIELD DEX", COL_GOLD, 1);
    fb_draw_text(fb, 224, 33, "FOUND:", COL_MUTED, 1);
    fb_draw_num(fb, 266, 33, found_cnt, COL_GREEN, 1);
    fb_draw_text(fb, 286, 33, "/16", COL_MUTED, 1);

    for (i = 0; i < 6; i++) {
        int idx = start + i;
        int col_i = i % 3;
        int row_i = i / 3;
        int cx = 12 + col_i * 100;
        int cy = 46 + row_i * 86;
        if (idx >= 16) break;

        {
            const dex_card_t *c = &DEX_CARDS[idx];
            int sel = (idx == (int)app->dex_sel);
            int got = fc_state_is_dex_caught(&app->state, c->id) ? 1 : 0;
            uint32_t ylen = 0u;
            const uint8_t *yca = get_card_yca(svc, app, idx, &ylen);

            fb_fill_rect(fb, cx, cy, 94, 80, COL_SURFACE);
            if (yca) {
                fb_blit_yca(fb, cx + 15, cy + 4, yca, ylen);
            } else {
                fb_fill_rect(fb, cx + 16, cy + 8, 62, 52, c->swatch);
            }
            if (got) {
                fb_fill_rect(fb, cx + 74, cy + 4, 16, 14, COL_GOLD);
                fb_draw_text(fb, cx + 78, cy + 7, "*", COL_DARK, 1);
            }
            fb_draw_text(fb, cx + 8, cy + 70, c->name, sel ? COL_GOLD : COL_TEXT, 1);
            fb_draw_border(fb, cx, cy, 94, 80, sel ? 3 : 1,
                           sel ? COL_GOLD : (got ? COL_GREEN : COL_BORDER));
        }
    }
    draw_footer(fb, "ARROWS:MOVE  OK:VIEW  UP@TOP:TABS  BACK:EXIT");
}

static void render_color_lab(uint8_t *fb, const app_ctx_t *app)
{
    static const yuv_t BASE_COLS[4] = {
        { 109u, 102u, 204u }, /* RED */
        { 201u,  67u, 159u }, /* YELLOW */
        { 154u,  96u,  76u }, /* GREEN */
        { 121u, 189u,  83u }  /* BLUE */
    };
    static const char *BASE_NAMES[4] = { "RED", "YELLOW", "GREEN", "BLUE" };
    static const char *RECIPES[4] = {
        "RED+YEL=ORANGE FOX",
        "BLU+YEL=GREEN FROG",
        "RED+BLU=PURPLE BUG",
        "GRN+YEL=LIME GECKO"
    };
    int i;

    draw_top_bar(fb, app);
    fb_draw_text(fb, 14, 34, "COLOR ALCHEMY LAB", COL_GOLD, 1);

    /* Studio Monster artwork on the left */
    fb_fill_rect(fb, 14, 48, 84, 84, COL_SURFACE);
    if (app->mon_len > 0u) {
        fb_blit_yca(fb, 16, 50, app->mon_data, app->mon_len);
    } else {
        fb_fill_rect(fb, 26, 60, 60, 60, COL_PINK);
    }
    fb_draw_border(fb, 14, 48, 84, 84, 2, COL_GOLD);

    /* Mixing slots on the right */
    fb_fill_rect(fb, 110, 48, 60, 56, BASE_COLS[app->lab_slot_a]);
    fb_draw_border(fb, 110, 48, 60, 56, app->lab_cursor == 0u ? 3 : 1,
                   app->lab_cursor == 0u ? COL_GOLD : COL_BORDER);
    fb_draw_text(fb, 116, 108, BASE_NAMES[app->lab_slot_a], COL_TEXT, 1);

    fb_draw_text(fb, 178, 70, "+", COL_GOLD, 2);

    fb_fill_rect(fb, 198, 48, 60, 56, BASE_COLS[app->lab_slot_b]);
    fb_draw_border(fb, 198, 48, 60, 56, app->lab_cursor == 1u ? 3 : 1,
                   app->lab_cursor == 1u ? COL_GOLD : COL_BORDER);
    fb_draw_text(fb, 204, 108, BASE_NAMES[app->lab_slot_b], COL_TEXT, 1);

    fb_fill_rect(fb, 266, 60, 44, 32, app->lab_cursor == 2u ? COL_GOLD : COL_SURFACE);
    fb_draw_text(fb, 274, 72, "MIX", app->lab_cursor == 2u ? COL_DARK : COL_TEXT, 1);

    /* Crafted creature log */
    fb_fill_rect(fb, 14, 140, 292, 74, COL_SURFACE);
    fb_draw_border(fb, 14, 140, 292, 74, 1, COL_BORDER);
    for (i = 0; i < 4; i++) {
        int got = (app->lab_crafted & (1u << i)) != 0u;
        fb_draw_text(fb, 22, 148 + i * 16, got ? "*" : "-", got ? COL_GOLD : COL_MUTED, 1);
        fb_draw_text(fb, 36, 148 + i * 16, got ? RECIPES[i] : "??? MIX TO DISCOVER",
                     got ? COL_GREEN : COL_MUTED, 1);
    }

    draw_footer(fb, "L/R:SLOT  OK:CHANGE/MIX  UP:TABS  BACK:EXIT");
}

static void render_parent_settings(uint8_t *fb, const app_ctx_t *app)
{
    static const char *RES_STR[3] = { "VGA 640X480", "CLEAN 2X", "5MP" };
    static const char *GAM_STR[3] = { "LOCKED OFF", "PARENT ONLY", "OPEN" };
    int i;

    draw_top_bar(fb, app);
    fb_draw_text(fb, 14, 36, "PARENT SETTINGS", COL_GOLD, 1);

    if (app->parent_unlock < 3u) {
        fb_fill_rect(fb, 30, 62, 260, 124, COL_SURFACE);
        fb_draw_border(fb, 30, 62, 260, 124, 2, COL_GOLD);
        fb_draw_text(fb, 68, 84, "PARENT GATE LOCKED", COL_TEXT, 1);
        fb_draw_text(fb, 54, 108, "PRESS OK 3 TIMES TO UNLOCK", COL_MUTED, 1);
        for (i = 0; i < 3; i++) {
            fb_fill_rect(fb, 108 + i * 38, 134, 28, 28,
                         (uint8_t)i < app->parent_unlock ? COL_GOLD : COL_DARK);
            fb_draw_border(fb, 108 + i * 38, 134, 28, 28, 1, COL_BORDER);
        }
        draw_footer(fb, "OK:UNLOCK  LEFT/RIGHT:SWITCH TAB  BACK:EXIT");
        return;
    }

    {
        const char *labels[4] = { "PHOTO QUALITY", "GAMES POLICY", "SHUTTER SOUND", "CAMERA MODE" };
        const char *vals[4];
        static const char *SND_STR[3] = { "SOFT CLICK", "SILENT", "STOCK" };
        static const char *MOD_STR[5] = { "EXPLORER", "SHOOT", "VIDEO", "FILM ROLL", "MENU" };
        uint8_t q = app->state.photo_res % FC_RES_COUNT;
        uint8_t g = app->state.game_policy % FC_GAMES_POLICY_COUNT;
        uint8_t snd = app->state.sound_profile % FC_SOUND_COUNT;
        uint8_t mod = app->state.camera_mode % FC_MODE_COUNT;
        vals[0] = RES_STR[q];
        vals[1] = GAM_STR[g];
        vals[2] = SND_STR[snd];
        vals[3] = MOD_STR[mod];

        for (i = 0; i < 4; i++) {
            int ry = 54 + i * 38;
            int sel = (app->parent_row == (uint8_t)i);
            fb_fill_rect(fb, 14, ry, 292, 32, COL_SURFACE);
            fb_draw_border(fb, 14, ry, 292, 32, sel ? 2 : 1, sel ? COL_GOLD : COL_BORDER);
            fb_draw_text(fb, 24, ry + 12, labels[i], COL_TEXT, 1);
            fb_draw_text(fb, 174, ry + 12, vals[i], sel ? COL_GOLD : COL_GREEN, 1);
        }
    }
    draw_footer(fb, "UP/DOWN:SELECT  OK:TOGGLE  BACK:SAVE & EXIT");
}

static void render_arcade(uint8_t *fb, const app_ctx_t *app)
{
    static const char *GNAMES[4] = { "PUSHBOX", "MAZE RUN", "STAR FLIGHT", "BLOCK DROP" };
    int i;

    draw_top_bar(fb, app);
    fb_draw_text(fb, 14, 36, "ARCADE (PARENT GATED)", COL_GOLD, 1);

    if (app->state.game_policy == FC_GAMES_LOCKED_OFF) {
        fb_fill_rect(fb, 30, 68, 260, 114, COL_SURFACE);
        fb_draw_border(fb, 30, 68, 260, 114, 2, COL_RED);
        fb_draw_text(fb, 76, 98, "ARCADE IS LOCKED OFF", COL_TEXT, 1);
        fb_draw_text(fb, 54, 126, "ENABLE IN PARENT SETTINGS", COL_MUTED, 1);
        draw_footer(fb, "LEFT/RIGHT:SWITCH TAB  BACK:EXIT");
        return;
    }

    for (i = 0; i < 4; i++) {
        int ry = 54 + i * 38;
        int sel = (app->arcade_sel == (uint8_t)i);
        fb_fill_rect(fb, 14, ry, 292, 32, COL_SURFACE);
        fb_draw_border(fb, 14, ry, 292, 32, sel ? 2 : 1, sel ? COL_GOLD : COL_BORDER);
        fb_draw_text(fb, 26, ry + 12, GNAMES[i], sel ? COL_GOLD : COL_TEXT, 1);
        fb_draw_text(fb, 232, ry + 12, "PLAY >", sel ? COL_GREEN : COL_MUTED, 1);
    }
    draw_footer(fb, "UP/DOWN:PICK  OK:LAUNCH  BACK:EXIT");
}

static void render_all(const fc_xyx_svc_t *svc, app_ctx_t *app)
{
    uint8_t *fb = svc->get_fb(0u);
    if (!fb) return;

    fb_fill_rect(fb, 0, 0, 320, 240, COL_BG);

    if (app->tab == 0u) {
        render_field_dex(svc, fb, app);
    } else if (app->tab == 1u) {
        render_color_lab(fb, app);
    } else if (app->tab == 2u) {
        render_parent_settings(fb, app);
    } else {
        render_arcade(fb, app);
    }

    svc->present();
}

/* ---------- Main Entry Point (called by crt0.c) ---------- */
void fc_app_main(const fc_xyx_svc_t *svc)
{
    app_ctx_t *app;
    void *mq;
    int i;

    if (!svc || svc->magic != FC_XYX_SVC_MAGIC) return;

    svc->set_tick(40u);
    svc->pause_cam();
    svc->disp_en(1u);

    app = (app_ctx_t *)svc->malloc_aligned((uint32_t)sizeof(app_ctx_t), 32u);
    if (!app) return;

    {
        uint8_t *p = (uint8_t *)app;
        uint32_t k;
        for (k = 0u; k < (uint32_t)sizeof(app_ctx_t); k++) p[k] = 0u;
    }
    for (i = 0; i < 6; i++) app->slots[i].card_idx = -1;

    sd_load_state(svc, &app->state);
    app->lab_slot_a = 0u;
    app->lab_slot_b = 1u;
    app->mon_len = sd_read_file(svc, "CARDS/MONSTER.YCA", app->mon_data, YCA_MON_MAX);

    mq = svc->msg_queue_ptr();
    render_all(svc, app);

    for (;;) {
        uint8_t err = 0u;
        uint32_t ev = svc->msg_recv(mq, &err) & 0xFFu;
        int need_draw = 0;

        if (err != 0u || ev == XYX_EV_TICK) {
            continue;
        }

        if (ev == XYX_EV_POWER_OFF) {
            if (app->dirty_state) sd_save_state(svc, &app->state);
            svc->mode_request(XYX_MODE_POWEROFF, 0u);
            break;
        }

        if (ev == XYX_EV_BACK) {
            if (app->tab == 0u && app->dex_detail) {
                app->dex_detail = 0u;
                need_draw = 1;
            } else {
                if (app->dirty_state) sd_save_state(svc, &app->state);
                break;
            }
        } else if (app->tab == 0u) {
            if (app->dex_detail) {
                if (ev == XYX_EV_OK) {
                    uint8_t cid = DEX_CARDS[app->dex_sel].id;
                    if (fc_state_is_dex_caught(&app->state, cid)) {
                        app->state.dex_caught_bits[cid >> 3] &= (uint8_t)~(1u << (cid & 7u));
                    } else {
                        fc_state_record_capture(&app->state, cid);
                    }
                    app->dirty_state = 1u;
                    need_draw = 1;
                }
            } else {
                if (ev == XYX_EV_RIGHT) {
                    app->dex_sel = (uint8_t)((app->dex_sel + 1u) % 16u);
                    need_draw = 1;
                } else if (ev == XYX_EV_LEFT) {
                    app->dex_sel = (uint8_t)((app->dex_sel + 15u) % 16u);
                    need_draw = 1;
                } else if (ev == XYX_EV_DOWN) {
                    if (app->dex_sel + 3u < 16u) app->dex_sel += 3u;
                    need_draw = 1;
                } else if (ev == XYX_EV_UP) {
                    if (app->dex_sel >= 3u) {
                        app->dex_sel -= 3u;
                    } else {
                        app->tab = 1u;
                    }
                    need_draw = 1;
                } else if (ev == XYX_EV_OK) {
                    app->dex_detail = 1u;
                    need_draw = 1;
                }
            }
        } else if (app->tab == 1u) {
            if (ev == XYX_EV_UP) {
                app->tab = 2u;
                need_draw = 1;
            } else if (ev == XYX_EV_LEFT) {
                app->lab_cursor = (uint8_t)((app->lab_cursor + 2u) % 3u);
                need_draw = 1;
            } else if (ev == XYX_EV_RIGHT) {
                app->lab_cursor = (uint8_t)((app->lab_cursor + 1u) % 3u);
                need_draw = 1;
            } else if (ev == XYX_EV_OK || ev == XYX_EV_DOWN) {
                if (app->lab_cursor == 0u) {
                    app->lab_slot_a = (uint8_t)((app->lab_slot_a + 1u) & 3u);
                } else if (app->lab_cursor == 1u) {
                    app->lab_slot_b = (uint8_t)((app->lab_slot_b + 1u) & 3u);
                } else {
                    uint8_t a = app->lab_slot_a, b = app->lab_slot_b;
                    if ((a == 0u && b == 1u) || (a == 1u && b == 0u)) app->lab_crafted |= 1u;
                    if ((a == 3u && b == 1u) || (a == 1u && b == 3u)) app->lab_crafted |= 2u;
                    if ((a == 0u && b == 3u) || (a == 3u && b == 0u)) app->lab_crafted |= 4u;
                    if ((a == 2u && b == 1u) || (a == 1u && b == 2u)) app->lab_crafted |= 8u;
                }
                need_draw = 1;
            }
        } else if (app->tab == 2u) {
            if (app->parent_unlock < 3u) {
                if (ev == XYX_EV_OK) {
                    app->parent_unlock++;
                    need_draw = 1;
                } else if (ev == XYX_EV_RIGHT || ev == XYX_EV_UP) {
                    app->tab = 3u;
                    need_draw = 1;
                } else if (ev == XYX_EV_LEFT) {
                    app->tab = 1u;
                    need_draw = 1;
                }
            } else {
                if (ev == XYX_EV_UP) {
                    if (app->parent_row > 0u) app->parent_row--;
                    else app->tab = 3u;
                    need_draw = 1;
                } else if (ev == XYX_EV_DOWN) {
                    app->parent_row = (uint8_t)((app->parent_row + 1u) & 3u);
                    need_draw = 1;
                } else if (ev == XYX_EV_OK || ev == XYX_EV_RIGHT) {
                    if (app->parent_row == 0u) {
                        app->state.photo_res = (uint8_t)((app->state.photo_res + 1u) % FC_RES_COUNT);
                    } else if (app->parent_row == 1u) {
                        app->state.game_policy = (uint8_t)((app->state.game_policy + 1u) % FC_GAMES_POLICY_COUNT);
                    } else if (app->parent_row == 2u) {
                        app->state.sound_profile = (uint8_t)((app->state.sound_profile + 1u) % FC_SOUND_COUNT);
                    } else {
                        app->state.camera_mode = (uint8_t)((app->state.camera_mode + 1u) % FC_MODE_COUNT);
                    }
                    app->dirty_state = 1u;
                    need_draw = 1;
                } else if (ev == XYX_EV_LEFT) {
                    app->tab = 1u;
                    need_draw = 1;
                }
            }
        } else { /* tab == 3: Arcade */
            if (ev == XYX_EV_LEFT || ev == XYX_EV_UP) {
                if (app->state.game_policy != FC_GAMES_LOCKED_OFF && ev == XYX_EV_UP && app->arcade_sel > 0u) {
                    app->arcade_sel--;
                } else {
                    app->tab = 0u;
                }
                need_draw = 1;
            } else if (ev == XYX_EV_RIGHT) {
                app->tab = 0u;
                need_draw = 1;
            } else if (app->state.game_policy != FC_GAMES_LOCKED_OFF) {
                if (ev == XYX_EV_DOWN) {
                    app->arcade_sel = (uint8_t)((app->arcade_sel + 1u) & 3u);
                    need_draw = 1;
                } else if (ev == XYX_EV_OK && svc->stock_games[app->arcade_sel]) {
                    svc->stock_games[app->arcade_sel]();
                    svc->set_tick(40u);
                    svc->pause_cam();
                    svc->disp_en(1u);
                    need_draw = 1;
                }
            }
        }

        if (need_draw) {
            render_all(svc, app);
        }
    }

    svc->free_mem(app);
}
