/*
 * FieldCam CFW — Native XYX-4M Full Live Explorer Application (EXPLORER.BIN)
 *
 * Runs directly on the camera's OR1K-LE CPU in true-color 320x240 NV21 (YUV420).
 *   Tab 0: LIVE SHOOT     — Real live GC0310 viewfinder + redesigned HUD + 5 live Styles
 *                           + Field Dex clue peek + lens flip + REAL JPEG photo capture to SD!
 *   Tab 1: LIVE COLOR LAB — Real live 64-pixel BT.601 UV LUT color-sensing engine +
 *                           outer charge reticle + inner "What I See" dot + Hungry Monster + photo capture!
 *   Tab 2: FIELD DEX      — 16-card illustrated discovery journal with real studio .YCA art
 *   Tab 3: PARENT         — 3-press parent gate -> Quality, Games Policy, Sound, Mode -> STATE.BIN
 *   Tab 4: ARCADE         — Parent-gated stock mini-game launcher (locked off by default)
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

static const yuv_t COL_BG      = {  21u, 134u, 124u }; /* #12161F Deep Slate */
static const yuv_t COL_SURFACE = {  37u, 138u, 123u }; /* #1E2536 Card Surface */
static const yuv_t COL_BORDER  = {  64u, 138u, 124u }; /* #384359 Subtle Border */
static const yuv_t COL_CREAM   = { 246u, 125u, 129u }; /* #F8F6F0 Storybook Cream */
static const yuv_t COL_GOLD    = { 201u,  67u, 159u }; /* #F5C542 Warm Gold */
static const yuv_t COL_TEXT    = { 244u, 127u, 128u }; /* #F4F4F4 Crisp White */
static const yuv_t COL_MUTED   = { 150u, 135u, 124u }; /* #8D99AE Muted Slate */
static const yuv_t COL_GREEN   = { 154u,  96u,  76u }; /* #2ECC71 Emerald */
static const yuv_t COL_RED     = { 109u, 102u, 204u }; /* #E74C3C Coral Red */
static const yuv_t COL_BLUE    = { 121u, 189u,  83u }; /* #3498DB Sky Blue */
static const yuv_t COL_ORANGE  = { 156u,  68u, 184u }; /* #F39C12 Tangerine */
static const yuv_t COL_PINK    = { 142u, 156u, 190u }; /* #E86CA8 Berry Pink */
static const yuv_t COL_DARK    = {  14u, 130u, 126u }; /* #0B0E14 Deep Bar */

/* ---------- Minimal 5x7 Uppercase + Digit + Symbol Font ---------- */
static const uint8_t FONT5X7[48][5] = {
    {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39},
    {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E},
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

/* ---------- NV21 Planar Drawing Primitives (works on BOTH live cam & static fb!) ---------- */
static void nv21_fill_rect(uint8_t *y_plane, uint8_t *uv_plane, int x, int y, int w, int h, yuv_t c)
{
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = (x + w) > 320 ? 320 : (x + w);
    int y1 = (y + h) > 240 ? 240 : (y + h);
    int j, i;

    for (j = y0; j < y1; j++) {
        uint8_t *row = y_plane + j * 320;
        for (i = x0; i < x1; i++) row[i] = c.y;
    }
    for (j = (y0 & ~1); j < y1; j += 2) {
        uint8_t *urow = uv_plane + (j >> 1) * 320;
        for (i = (x0 & ~1); i < x1; i += 2) {
            urow[i]     = c.v;
            urow[i + 1] = c.u;
        }
    }
}

static void nv21_dim_rect(uint8_t *y_plane, int x, int y, int w, int h)
{
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = (x + w) > 320 ? 320 : (x + w);
    int y1 = (y + h) > 240 ? 240 : (y + h);
    int j, i;
    for (j = y0; j < y1; j++) {
        uint8_t *row = y_plane + j * 320;
        for (i = x0; i < x1; i++) row[i] = (uint8_t)(row[i] >> 2);
    }
}

static void nv21_draw_border(uint8_t *yp, uint8_t *uv, int x, int y, int w, int h, int t, yuv_t c)
{
    nv21_fill_rect(yp, uv, x, y, w, t, c);
    nv21_fill_rect(yp, uv, x, y + h - t, w, t, c);
    nv21_fill_rect(yp, uv, x, y, t, h, c);
    nv21_fill_rect(yp, uv, x + w - t, y, t, h, c);
}

static void nv21_draw_char(uint8_t *yp, uint8_t *uv, int x, int y, char ch, yuv_t c, int scale)
{
    const uint8_t *g = FONT5X7[glyph_idx(ch)];
    int col, row;
    for (col = 0; col < 5; col++) {
        uint8_t bits = g[col];
        for (row = 0; row < 7; row++) {
            if (bits & (1u << row)) {
                nv21_fill_rect(yp, uv, x + col * scale, y + row * scale, scale, scale, c);
            }
        }
    }
}

static void nv21_draw_text(uint8_t *yp, uint8_t *uv, int x, int y, const char *s, yuv_t c, int scale)
{
    int cx = x;
    while (*s) {
        nv21_draw_char(yp, uv, cx, y, *s, c, scale);
        cx += 6 * scale;
        s++;
    }
}

static void nv21_draw_num(uint8_t *yp, uint8_t *uv, int x, int y, uint32_t v, yuv_t c, int scale)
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
        while (k > 0) buf[n++] = tmp[--k];
    }
    buf[n] = '\0';
    nv21_draw_text(yp, uv, x, y, buf, c, scale);
}

static void nv21_blit_yca(uint8_t *yp, uint8_t *uv, int dx, int dy, const uint8_t *yca, uint32_t yca_len)
{
    uint16_t w, h;
    uint32_t y_sz, uv_sz;
    const uint8_t *src_y, *src_uv;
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
    dx &= ~1;
    dy &= ~1;

    for (j = 0; j < (int)h; j++) {
        int py = dy + j;
        if (py < 0 || py >= 240) continue;
        for (i = 0; i < (int)w; i++) {
            int px = dx + i;
            if (px >= 0 && px < 320) yp[py * 320 + px] = src_y[j * w + i];
        }
    }
    for (j = 0; j < (int)(h >> 1); j++) {
        int py = (dy >> 1) + j;
        if (py < 0 || py >= 120) continue;
        for (i = 0; i < (int)w; i += 2) {
            int px = dx + i;
            if (px >= 0 && px + 1 < 320) {
                uv[py * 320 + px]     = src_uv[j * w + i];
                uv[py * 320 + px + 1] = src_uv[j * w + i + 1];
            }
        }
    }
}

/* ---------- Live Creative Style Filter (Zero-Float NV21 In-Place) ---------- */
static void apply_live_style(uint8_t *yp, uint8_t *uv, uint8_t style)
{
    uint32_t i;
    if (style == 0u) return; /* NATURAL */
    if (style == 1u) { /* SUNNY FILM: warm golden highlights */
        for (i = 0u; i < XYX_FB_UV_SIZE; i += 2u) {
            int v = (int)uv[i] + 10;
            int u = (int)uv[i + 1] - 12;
            uv[i]     = (uint8_t)(v > 255 ? 255 : v);
            uv[i + 1] = (uint8_t)(u < 0 ? 0 : u);
        }
    } else if (style == 2u) { /* COMIC POP: punchy chroma boost */
        for (i = 0u; i < XYX_FB_UV_SIZE; i++) {
            int d = ((int)uv[i] - 128) * 3 / 2 + 128;
            uv[i] = (uint8_t)(d < 0 ? 0 : (d > 255 ? 255 : d));
        }
    } else if (style == 3u) { /* NOIR B&W */
        for (i = 0u; i < XYX_FB_UV_SIZE; i++) uv[i] = 128u;
    } else { /* CYANOTYPE BLUEPRINT */
        for (i = 0u; i < XYX_FB_UV_SIZE; i += 2u) {
            uv[i]     = 96u;
            uv[i + 1] = 172u;
        }
    }
    (void)yp;
}

/* ---------- Color Bucket -> Display YUV & Name ---------- */
static yuv_t color_bucket_yuv(fc_color_t c)
{
    switch (c) {
        case FC_COL_RED:    return COL_RED;
        case FC_COL_YELLOW: return COL_GOLD;
        case FC_COL_GREEN:  return COL_GREEN;
        case FC_COL_BLUE:   return COL_BLUE;
        case FC_COL_ORANGE: return COL_ORANGE;
        case FC_COL_PINK:   return COL_PINK;
        case FC_COL_BRIGHT: return COL_CREAM;
        case FC_COL_DARK:   return COL_DARK;
        default:            return COL_MUTED;
    }
}

static const char *color_bucket_name(fc_color_t c)
{
    switch (c) {
        case FC_COL_RED:    return "RED";
        case FC_COL_YELLOW: return "YELLOW";
        case FC_COL_GREEN:  return "GREEN";
        case FC_COL_BLUE:   return "BLUE";
        case FC_COL_ORANGE: return "ORANGE";
        case FC_COL_PINK:   return "PINK";
        case FC_COL_BRIGHT: return "WHITE";
        case FC_COL_DARK:   return "DARK";
        default:            return "---";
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

/* ---------- App Context ---------- */
#define YCA_CARD_MAX 6200u
#define YCA_MON_MAX  9700u

typedef struct {
    int      card_idx;
    uint32_t len;
    uint8_t  data[YCA_CARD_MAX];
} card_slot_t;

typedef struct {
    fieldcam_state_t state;
    uint8_t          tab;           /* 0=SHOOT, 1=COLOR LAB, 2=DEX, 3=PARENT, 4=ARCADE */
    uint8_t          cam_live;      /* 1 = sensor preview active */
    uint8_t          dex_sel;       /* 0..15 */
    uint8_t          dex_detail;    /* 0=grid, 1=detail */
    uint8_t          live_style;    /* 0..4 */
    uint8_t          toast_ticks;   /* >0 shows capture toast */
    char             toast_msg[28];
    fc_color_meter_t meter;
    fc_lighting_t    lighting;
    uint8_t          lab_target_i;  /* 0..3 -> RED, YELLOW, GREEN, BLUE */
    uint16_t         lab_streak;
    uint8_t          parent_unlock; /* 0..2 locked, 3 unlocked */
    uint8_t          parent_row;
    uint8_t          arcade_sel;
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

static void set_toast(app_ctx_t *app, const char *msg)
{
    int i = 0;
    while (msg[i] && i < 27) {
        app->toast_msg[i] = msg[i];
        i++;
    }
    app->toast_msg[i] = '\0';
    app->toast_ticks = 22u;
}

static void enter_live_cam(const fc_xyx_svc_t *svc, app_ctx_t *app)
{
    if (!app->cam_live && svc->version >= 2u && svc->cam_sensor_init) {
        svc->cam_sensor_init();
        svc->cam_preview_en(1u);
        svc->cam_isp_start();
        svc->disp_en(0u);
        *(volatile uint8_t *)0x02075e94u = 0u; /* sys_state + 92: live preview active */
        app->cam_live = 1u;
    }
}

static void leave_live_cam(const fc_xyx_svc_t *svc, app_ctx_t *app)
{
    if (app->cam_live) {
        svc->pause_cam();
        svc->disp_en(1u);
        app->cam_live = 0u;
    }
}

static void snap_real_photo(const fc_xyx_svc_t *svc, app_ctx_t *app)
{
    if (svc->version < 2u || !svc->take_photo_sd) return;
    if (app->state.sound_profile != FC_SOUND_SILENT && svc->play_sound) {
        svc->play_sound(48u);
    }
    if (*(volatile uint8_t *)0x02075e3du == 4u) { /* sys_state + 5 == 4: SD mounted */
        svc->take_photo_sd();
    } else if (svc->take_photo_spi) {
        svc->take_photo_spi();
    }
}

/* ---------- Live Camera Overlays (Tab 0 & Tab 1) ---------- */
static void render_live_frame(const fc_xyx_svc_t *svc, app_ctx_t *app)
{
    void *frame;
    uint8_t *yp;
    uint8_t *uv;
    uint32_t ya, uva;

    if (svc->version < 2u || !svc->cam_get_live_frame) return;
    /* Exact Photo Encode DMA handshake on sys_state+92 (0x02075e94) */
    if (*(volatile uint8_t *)0x02075e94u != 0u) return;
    *(volatile uint8_t *)0x02075e94u = 1u;
    frame = svc->cam_get_live_frame();
    if (!frame) {
        *(volatile uint8_t *)0x02075e94u = 0u;
        return;
    }

    yp = *(uint8_t *const *)((const uint8_t *)frame + 4);
    uv = *(uint8_t *const *)((const uint8_t *)frame + 8);
    ya = (uint32_t)yp;
    uva = (uint32_t)uv;
    if (ya < 0x02000000u || ya > 0x02200000u || uva < 0x02000000u || uva > 0x02200000u) {
        *(volatile uint8_t *)0x02075e94u = 2u;
        svc->cam_display_frame(frame);
        svc->cam_display_kick();
        return;
    }

    if (app->tab == 0u) {
        /* TAB 0: LIVE FIELDCAM SHOOT VIEWFINDER */
        static const char *STYLES[5] = { "NATURAL", "SUNNY", "COMIC", "NOIR BW", "BLUEPRINT" };
        const dex_card_t *c = &DEX_CARDS[app->dex_sel];
        int got = fc_state_is_dex_caught(&app->state, c->id) ? 1 : 0;
        uint32_t ylen = 0u;
        const uint8_t *yca = get_card_yca(svc, app, app->dex_sel, &ylen);

        apply_live_style(yp, uv, app->live_style);

        /* Subtle corner framing brackets */
        nv21_fill_rect(yp, uv, 12, 30, 16, 2, COL_CREAM);
        nv21_fill_rect(yp, uv, 12, 30, 2, 16, COL_CREAM);
        nv21_fill_rect(yp, uv, 292, 30, 16, 2, COL_CREAM);
        nv21_fill_rect(yp, uv, 306, 30, 2, 16, COL_CREAM);
        nv21_fill_rect(yp, uv, 292, 210, 16, 2, COL_CREAM);
        nv21_fill_rect(yp, uv, 306, 196, 2, 16, COL_CREAM);

        /* Translucent top HUD bar */
        nv21_dim_rect(yp, 0, 0, 320, 24);
        nv21_draw_text(yp, uv, 8, 8, "SHOOT", COL_GOLD, 1);
        nv21_draw_text(yp, uv, 56, 8, STYLES[app->live_style], COL_TEXT, 1);
        nv21_draw_text(yp, uv, 232, 8, "DEX:", COL_MUTED, 1);
        nv21_draw_num(yp, uv, 260, 8, fc_state_dex_caught_count(&app->state), COL_GREEN, 1);
        nv21_draw_text(yp, uv, 280, 8, "/16", COL_MUTED, 1);

        /* Bottom-left Field Dex Clue Card Peek */
        nv21_fill_rect(yp, uv, 8, 148, 72, 84, COL_SURFACE);
        if (yca) {
            nv21_blit_yca(yp, uv, 12, 152, yca, ylen);
        } else {
            nv21_fill_rect(yp, uv, 14, 154, 60, 56, c->swatch);
        }
        nv21_draw_text(yp, uv, 12, 220, c->name, got ? COL_GREEN : COL_GOLD, 1);
        nv21_draw_border(yp, uv, 8, 148, 72, 84, 2, got ? COL_GREEN : COL_GOLD);

        /* Bottom-right compact key hint */
        nv21_dim_rect(yp, 92, 218, 222, 18);
        nv21_draw_text(yp, uv, 98, 223, "OK:SNAP L:FLIP U/D:CARD R:LAB", COL_TEXT, 1);
    } else {
        /* TAB 1: LIVE 64-PIXEL COLOR LAB (HUNGRY MONSTER) */
        fc_roi_scan_t scan;
        yuv_t t_yuv = color_bucket_yuv(app->meter.target);
        yuv_t s_yuv;
        int ring_t;

        fc_scan_nv21_roi_64(yp, uv, 320u, 240u, 320u, 320u, app->lighting, &scan);
        fc_color_meter_update(&app->meter, &scan);
        s_yuv = color_bucket_yuv(app->meter.seen_color);

        /* Top bar */
        nv21_dim_rect(yp, 0, 0, 320, 24);
        nv21_draw_text(yp, uv, 8, 8, "COLOR LAB", COL_GOLD, 1);
        nv21_draw_text(yp, uv, 84, 8, "FIND:", COL_MUTED, 1);
        nv21_draw_text(yp, uv, 118, 8, color_bucket_name(app->meter.target), t_yuv, 1);
        nv21_draw_text(yp, uv, 198, 8, app->lighting == FC_LIGHT_DAYLIGHT ? "DAY" : "IND", COL_TEXT, 1);
        nv21_draw_text(yp, uv, 236, 8, "STK:", COL_MUTED, 1);
        nv21_draw_num(yp, uv, 266, 8, app->lab_streak, COL_GOLD, 1);

        /* Outer Target Reticle (center 72x72 ROI) */
        ring_t = (app->meter.charge >= 100u) ? 5 : (2 + (int)(app->meter.charge / 35u));
        nv21_draw_border(yp, uv, 124, 84, 72, 72, ring_t, t_yuv);

        /* Charge progress bar under reticle */
        nv21_fill_rect(yp, uv, 124, 160, 72, 8, COL_DARK);
        if (app->meter.charge > 0u) {
            int bw = (int)((uint32_t)app->meter.charge * 70u / 100u);
            nv21_fill_rect(yp, uv, 125, 161, bw, 6, app->meter.locked ? COL_GREEN : t_yuv);
        }

        /* Inner Live "What I See" Dot */
        nv21_fill_rect(yp, uv, 152, 112, 16, 16, s_yuv);
        nv21_draw_border(yp, uv, 152, 112, 16, 16, 2, COL_CREAM);

        /* Studio Monster in bottom-left */
        nv21_fill_rect(yp, uv, 6, 146, 84, 86, COL_SURFACE);
        if (app->mon_len > 0u) {
            nv21_blit_yca(yp, uv, 8, 148, app->mon_data, app->mon_len);
        }
        nv21_draw_border(yp, uv, 6, 146, 84, 86, 2, t_yuv);

        if (app->meter.too_dark) {
            nv21_fill_rect(yp, uv, 108, 34, 104, 18, COL_DARK);
            nv21_draw_text(yp, uv, 118, 39, "MORE LIGHT!", COL_GOLD, 1);
        } else if (app->meter.locked) {
            nv21_fill_rect(yp, uv, 104, 34, 112, 18, COL_GREEN);
            nv21_draw_text(yp, uv, 114, 39, "LOCKED! OK!", COL_DARK, 1);
        }

        nv21_dim_rect(yp, 96, 218, 218, 18);
        nv21_draw_text(yp, uv, 102, 223, "OK:FEED U:LIGHT D:COLOR R:DEX", COL_TEXT, 1);
    }

    /* Capture toast overlay */
    if (app->toast_ticks > 0u) {
        nv21_fill_rect(yp, uv, 68, 104, 184, 28, COL_DARK);
        nv21_draw_border(yp, uv, 68, 104, 184, 28, 2, COL_GOLD);
        nv21_draw_text(yp, uv, 80, 114, app->toast_msg, COL_GOLD, 1);
        app->toast_ticks--;
    }

    *(volatile uint8_t *)0x02075e94u = 2u;
    svc->dcache_wb(yp, XYX_FB_TOTAL_SIZE);
    svc->cam_display_frame(frame);
    svc->cam_display_kick();
}

/* ---------- Static UI Tabs (Tab 2: DEX, Tab 3: PARENT, Tab 4: ARCADE) ---------- */
static void draw_top_bar(uint8_t *yp, uint8_t *uv, const app_ctx_t *app)
{
    static const char *TABS[5] = { "CAM", "LAB", "DEX", "PAR", "ARC" };
    int i;
    nv21_fill_rect(yp, uv, 0, 0, 320, 28, COL_DARK);
    nv21_fill_rect(yp, uv, 0, 27, 320, 1, COL_BORDER);
    for (i = 0; i < 5; i++) {
        int tx = 6 + i * 62;
        int active = (app->tab == (uint8_t)i);
        nv21_fill_rect(yp, uv, tx, 4, 58, 20, active ? COL_GOLD : COL_SURFACE);
        nv21_draw_text(yp, uv, tx + 10, 10, TABS[i], active ? COL_DARK : COL_MUTED, 1);
    }
}

static void draw_footer(uint8_t *yp, uint8_t *uv, const char *hint)
{
    nv21_fill_rect(yp, uv, 0, 222, 320, 18, COL_DARK);
    nv21_fill_rect(yp, uv, 0, 221, 320, 1, COL_BORDER);
    nv21_draw_text(yp, uv, 8, 227, hint, COL_MUTED, 1);
}

static void render_static_ui(const fc_xyx_svc_t *svc, app_ctx_t *app)
{
    uint8_t *yp = svc->get_fb(0u);
    uint8_t *uv;
    int i;
    if (!yp) return;
    uv = yp + XYX_FB_Y_SIZE;

    nv21_fill_rect(yp, uv, 0, 0, 320, 240, COL_BG);
    draw_top_bar(yp, uv, app);

    if (app->tab == 2u) {
        /* FIELD DEX */
        uint16_t found_cnt = fc_state_dex_caught_count(&app->state);
        if (app->dex_detail) {
            const dex_card_t *c = &DEX_CARDS[app->dex_sel];
            int col = fc_state_is_dex_caught(&app->state, c->id) ? 1 : 0;
            uint32_t ylen = 0u;
            const uint8_t *yca = get_card_yca(svc, app, app->dex_sel, &ylen);

            nv21_fill_rect(yp, uv, 20, 38, 280, 174, COL_SURFACE);
            nv21_draw_border(yp, uv, 20, 38, 280, 174, 2, col ? COL_GOLD : COL_BORDER);
            nv21_fill_rect(yp, uv, 36, 56, 80, 80, c->is_color ? c->swatch : COL_CREAM);
            if (yca) nv21_blit_yca(yp, uv, 44, 64, yca, ylen);
            nv21_draw_border(yp, uv, 36, 56, 80, 80, 2, col ? COL_GOLD : COL_BORDER);
            nv21_draw_text(yp, uv, 132, 58, "#", COL_GOLD, 2);
            nv21_draw_num(yp, uv, 148, 58, (uint32_t)(app->dex_sel + 1), COL_GOLD, 2);
            nv21_draw_text(yp, uv, 132, 82, c->name, COL_TEXT, 2);
            nv21_draw_text(yp, uv, 132, 114, col ? "DISCOVERED *" : "UNFOUND", col ? COL_GREEN : COL_MUTED, 1);
            nv21_draw_text(yp, uv, 36, 156, "OK: HUNT THIS IN LIVE CAM", COL_GOLD, 1);
            nv21_draw_text(yp, uv, 36, 176, "BACK: RETURN TO GRID", COL_MUTED, 1);
            draw_footer(yp, uv, "FIELDCAM DEX - OK TO HUNT LIVE");
        } else {
            int page = app->dex_sel / 6;
            int start = page * 6;
            nv21_draw_text(yp, uv, 12, 33, "FIELD DEX", COL_GOLD, 1);
            nv21_draw_text(yp, uv, 224, 33, "FOUND:", COL_MUTED, 1);
            nv21_draw_num(yp, uv, 266, 33, found_cnt, COL_GREEN, 1);
            nv21_draw_text(yp, uv, 286, 33, "/16", COL_MUTED, 1);
            for (i = 0; i < 6; i++) {
                int idx = start + i;
                int cx = 12 + (i % 3) * 100;
                int cy = 46 + (i / 3) * 86;
                if (idx >= 16) break;
                {
                    const dex_card_t *c = &DEX_CARDS[idx];
                    int sel = (idx == (int)app->dex_sel);
                    int got = fc_state_is_dex_caught(&app->state, c->id) ? 1 : 0;
                    uint32_t ylen = 0u;
                    const uint8_t *yca = get_card_yca(svc, app, idx, &ylen);
                    nv21_fill_rect(yp, uv, cx, cy, 94, 80, COL_SURFACE);
                    if (yca) nv21_blit_yca(yp, uv, cx + 15, cy + 4, yca, ylen);
                    else nv21_fill_rect(yp, uv, cx + 16, cy + 8, 62, 52, c->swatch);
                    if (got) {
                        nv21_fill_rect(yp, uv, cx + 74, cy + 4, 16, 14, COL_GOLD);
                        nv21_draw_text(yp, uv, cx + 78, cy + 7, "*", COL_DARK, 1);
                    }
                    nv21_draw_text(yp, uv, cx + 8, cy + 70, c->name, sel ? COL_GOLD : COL_TEXT, 1);
                    nv21_draw_border(yp, uv, cx, cy, 94, 80, sel ? 3 : 1,
                                     sel ? COL_GOLD : (got ? COL_GREEN : COL_BORDER));
                }
            }
            draw_footer(yp, uv, "ARROWS:MOVE  OK:VIEW  UP@TOP:PARENT  BACK:EXIT");
        }
    } else if (app->tab == 3u) {
        /* PARENT SETTINGS */
        static const char *RES_STR[3] = { "VGA 640X480", "CLEAN 2X", "5MP" };
        static const char *GAM_STR[3] = { "LOCKED OFF", "PARENT ONLY", "OPEN" };
        static const char *SND_STR[3] = { "SOFT CLICK", "SILENT", "STOCK" };
        static const char *MOD_STR[5] = { "EXPLORER", "SHOOT", "VIDEO", "FILM ROLL", "MENU" };

        nv21_draw_text(yp, uv, 14, 36, "PARENT SETTINGS", COL_GOLD, 1);
        if (app->parent_unlock < 3u) {
            nv21_fill_rect(yp, uv, 30, 62, 260, 124, COL_SURFACE);
            nv21_draw_border(yp, uv, 30, 62, 260, 124, 2, COL_GOLD);
            nv21_draw_text(yp, uv, 68, 84, "PARENT GATE LOCKED", COL_TEXT, 1);
            nv21_draw_text(yp, uv, 54, 108, "PRESS OK 3 TIMES TO UNLOCK", COL_MUTED, 1);
            for (i = 0; i < 3; i++) {
                nv21_fill_rect(yp, uv, 108 + i * 38, 134, 28, 28,
                               (uint8_t)i < app->parent_unlock ? COL_GOLD : COL_DARK);
                nv21_draw_border(yp, uv, 108 + i * 38, 134, 28, 28, 1, COL_BORDER);
            }
            draw_footer(yp, uv, "OK:UNLOCK  R:ARCADE  L:DEX  BACK:EXIT");
        } else {
            const char *labels[4] = { "PHOTO QUALITY", "GAMES POLICY", "SHUTTER SOUND", "CAMERA MODE" };
            const char *vals[4];
            vals[0] = RES_STR[app->state.photo_res % FC_RES_COUNT];
            vals[1] = GAM_STR[app->state.game_policy % FC_GAMES_POLICY_COUNT];
            vals[2] = SND_STR[app->state.sound_profile % FC_SOUND_COUNT];
            vals[3] = MOD_STR[app->state.camera_mode % FC_MODE_COUNT];
            for (i = 0; i < 4; i++) {
                int ry = 54 + i * 38;
                int sel = (app->parent_row == (uint8_t)i);
                nv21_fill_rect(yp, uv, 14, ry, 292, 32, COL_SURFACE);
                nv21_draw_border(yp, uv, 14, ry, 292, 32, sel ? 2 : 1, sel ? COL_GOLD : COL_BORDER);
                nv21_draw_text(yp, uv, 24, ry + 12, labels[i], COL_TEXT, 1);
                nv21_draw_text(yp, uv, 174, ry + 12, vals[i], sel ? COL_GOLD : COL_GREEN, 1);
            }
            draw_footer(yp, uv, "U/D:SELECT  OK:TOGGLE  R:ARCADE  BACK:SAVE");
        }
    } else {
        /* ARCADE */
        static const char *GNAMES[4] = { "PUSHBOX", "MAZE RUN", "STAR FLIGHT", "BLOCK DROP" };
        nv21_draw_text(yp, uv, 14, 36, "ARCADE (PARENT GATED)", COL_GOLD, 1);
        if (app->state.game_policy == FC_GAMES_LOCKED_OFF) {
            nv21_fill_rect(yp, uv, 30, 68, 260, 114, COL_SURFACE);
            nv21_draw_border(yp, uv, 30, 68, 260, 114, 2, COL_RED);
            nv21_draw_text(yp, uv, 76, 98, "ARCADE IS LOCKED OFF", COL_TEXT, 1);
            nv21_draw_text(yp, uv, 54, 126, "ENABLE IN PARENT SETTINGS", COL_MUTED, 1);
            draw_footer(yp, uv, "R:LIVE CAM  L:PARENT  BACK:EXIT");
        } else {
            for (i = 0; i < 4; i++) {
                int ry = 54 + i * 38;
                int sel = (app->arcade_sel == (uint8_t)i);
                nv21_fill_rect(yp, uv, 14, ry, 292, 32, COL_SURFACE);
                nv21_draw_border(yp, uv, 14, ry, 292, 32, sel ? 2 : 1, sel ? COL_GOLD : COL_BORDER);
                nv21_draw_text(yp, uv, 26, ry + 12, GNAMES[i], sel ? COL_GOLD : COL_TEXT, 1);
                nv21_draw_text(yp, uv, 232, ry + 12, "PLAY >", sel ? COL_GREEN : COL_MUTED, 1);
            }
            draw_footer(yp, uv, "U/D:PICK  OK:PLAY  R:LIVE CAM  BACK:EXIT");
        }
    }

    svc->present();
}

/* ---------- Main Entry Point (called by crt0.c) ---------- */
void fc_app_main(const fc_xyx_svc_t *svc)
{
    static const fc_color_t LAB_TARGETS[4] = { FC_COL_RED, FC_COL_YELLOW, FC_COL_GREEN, FC_COL_BLUE };
    app_ctx_t *app;
    void *mq;
    int i;

    if (!svc || svc->magic != FC_XYX_SVC_MAGIC) return;

    svc->set_tick(40u);
    /* Enable Game (11) periodic tick posting (verified in 0x02017fdc / Game 3) */
    *(volatile uint8_t  *)0x0206c752u = 0u;
    *(volatile uint16_t *)0x0206c750u = 500u;

    app = (app_ctx_t *)svc->malloc_aligned((uint32_t)sizeof(app_ctx_t), 32u);
    if (!app) return;

    {
        uint8_t *p = (uint8_t *)app;
        uint32_t k;
        for (k = 0u; k < (uint32_t)sizeof(app_ctx_t); k++) p[k] = 0u;
    }
    for (i = 0; i < 6; i++) app->slots[i].card_idx = -1;

    sd_load_state(svc, &app->state);
    app->mon_len = sd_read_file(svc, "CARDS/MONSTER.YCA", app->mon_data, YCA_MON_MAX);
    app->lighting = FC_LIGHT_DAYLIGHT;
    fc_color_meter_init(&app->meter, LAB_TARGETS[0]);

    /* Start directly in Tab 0: LIVE SHOOT VIEWFINDER! */
    app->tab = 0u;
    enter_live_cam(svc, app);

    mq = svc->msg_queue_ptr();

    for (;;) {
        uint8_t err = 0u;
        uint32_t ev = svc->msg_recv(mq, &err) & 0xFFu;
        int need_static_draw = 0;

        if (err != 0u) continue;

        if (ev == XYX_EV_TICK) {
            if (app->tab <= 1u) {
                render_live_frame(svc, app);
            }
            continue;
        }

        if (ev == XYX_EV_POWER_OFF) {
            if (app->dirty_state) sd_save_state(svc, &app->state);
            leave_live_cam(svc, app);
            svc->mode_request(XYX_MODE_POWEROFF, 0u);
            break;
        }

        if (ev == XYX_EV_BACK) {
            if (app->tab == 2u && app->dex_detail) {
                app->dex_detail = 0u;
                need_static_draw = 1;
            } else {
                if (app->dirty_state) sd_save_state(svc, &app->state);
                leave_live_cam(svc, app);
                break;
            }
        } else if (app->tab == 0u) {
            /* LIVE SHOOT */
            if (ev == XYX_EV_OK) {
                uint8_t cid = DEX_CARDS[app->dex_sel].id;
                snap_real_photo(svc, app);
                fc_state_record_capture(&app->state, cid);
                app->dirty_state = 1u;
                sd_save_state(svc, &app->state);
                set_toast(app, "SAVED + DISCOVERED *");
            } else if (ev == XYX_EV_UP) {
                app->dex_sel = (uint8_t)((app->dex_sel + 15u) % 16u);
            } else if (ev == XYX_EV_DOWN) {
                app->live_style = (uint8_t)((app->live_style + 1u) % 5u);
            } else if (ev == XYX_EV_LEFT) {
                if (svc->version >= 2u && svc->flip_lens) {
                    svc->flip_lens();
                    set_toast(app, "LENS FLIPPED");
                }
            } else if (ev == XYX_EV_RIGHT) {
                app->tab = 1u; /* -> LIVE COLOR LAB (stays live!) */
            }
        } else if (app->tab == 1u) {
            /* LIVE COLOR LAB */
            if (ev == XYX_EV_OK) {
                snap_real_photo(svc, app);
                if (app->meter.charge >= 50u) {
                    app->lab_streak++;
                    app->lab_target_i = (uint8_t)((app->lab_target_i + 1u) & 3u);
                    fc_color_meter_init(&app->meter, LAB_TARGETS[app->lab_target_i]);
                    set_toast(app, "YUM! NEXT COLOR *");
                } else {
                    set_toast(app, "KEEP HUNTING COLOR!");
                }
            } else if (ev == XYX_EV_UP) {
                app->lighting = (app->lighting == FC_LIGHT_DAYLIGHT) ? FC_LIGHT_INDOOR : FC_LIGHT_DAYLIGHT;
                set_toast(app, app->lighting == FC_LIGHT_DAYLIGHT ? "DAYLIGHT LUT" : "INDOOR LUT");
            } else if (ev == XYX_EV_DOWN) {
                app->lab_target_i = (uint8_t)((app->lab_target_i + 1u) & 3u);
                fc_color_meter_init(&app->meter, LAB_TARGETS[app->lab_target_i]);
            } else if (ev == XYX_EV_LEFT) {
                app->tab = 0u; /* <- LIVE SHOOT */
            } else if (ev == XYX_EV_RIGHT) {
                leave_live_cam(svc, app);
                app->tab = 2u; /* -> FIELD DEX */
                need_static_draw = 1;
            }
        } else if (app->tab == 2u) {
            /* FIELD DEX */
            if (app->dex_detail) {
                if (ev == XYX_EV_OK) {
                    app->dex_detail = 0u;
                    app->tab = 0u; /* Jump straight to LIVE SHOOT hunting this card! */
                    enter_live_cam(svc, app);
                }
            } else {
                if (ev == XYX_EV_RIGHT) {
                    app->dex_sel = (uint8_t)((app->dex_sel + 1u) % 16u);
                    need_static_draw = 1;
                } else if (ev == XYX_EV_LEFT) {
                    if (app->dex_sel == 0u) {
                        app->tab = 1u;
                        enter_live_cam(svc, app);
                    } else {
                        app->dex_sel--;
                        need_static_draw = 1;
                    }
                } else if (ev == XYX_EV_DOWN) {
                    if (app->dex_sel + 3u < 16u) app->dex_sel += 3u;
                    need_static_draw = 1;
                } else if (ev == XYX_EV_UP) {
                    if (app->dex_sel >= 3u) app->dex_sel -= 3u;
                    else app->tab = 3u;
                    need_static_draw = 1;
                } else if (ev == XYX_EV_OK) {
                    app->dex_detail = 1u;
                    need_static_draw = 1;
                }
            }
        } else if (app->tab == 3u) {
            /* PARENT SETTINGS */
            if (app->parent_unlock < 3u) {
                if (ev == XYX_EV_OK) { app->parent_unlock++; need_static_draw = 1; }
                else if (ev == XYX_EV_RIGHT) { app->tab = 4u; need_static_draw = 1; }
                else if (ev == XYX_EV_LEFT)  { app->tab = 2u; need_static_draw = 1; }
            } else {
                if (ev == XYX_EV_UP) {
                    if (app->parent_row > 0u) app->parent_row--;
                    else app->tab = 2u;
                    need_static_draw = 1;
                } else if (ev == XYX_EV_DOWN) {
                    app->parent_row = (uint8_t)((app->parent_row + 1u) & 3u);
                    need_static_draw = 1;
                } else if (ev == XYX_EV_OK) {
                    if (app->parent_row == 0u) app->state.photo_res = (uint8_t)((app->state.photo_res + 1u) % FC_RES_COUNT);
                    else if (app->parent_row == 1u) app->state.game_policy = (uint8_t)((app->state.game_policy + 1u) % FC_GAMES_POLICY_COUNT);
                    else if (app->parent_row == 2u) app->state.sound_profile = (uint8_t)((app->state.sound_profile + 1u) % FC_SOUND_COUNT);
                    else app->state.camera_mode = (uint8_t)((app->state.camera_mode + 1u) % FC_MODE_COUNT);
                    app->dirty_state = 1u;
                    need_static_draw = 1;
                } else if (ev == XYX_EV_RIGHT) {
                    app->tab = 4u;
                    need_static_draw = 1;
                } else if (ev == XYX_EV_LEFT) {
                    app->tab = 2u;
                    need_static_draw = 1;
                }
            }
        } else {
            /* ARCADE */
            if (ev == XYX_EV_LEFT) {
                app->tab = 3u;
                need_static_draw = 1;
            } else if (ev == XYX_EV_RIGHT) {
                app->tab = 0u;
                enter_live_cam(svc, app);
            } else if (app->state.game_policy != FC_GAMES_LOCKED_OFF) {
                if (ev == XYX_EV_UP && app->arcade_sel > 0u) { app->arcade_sel--; need_static_draw = 1; }
                else if (ev == XYX_EV_DOWN) { app->arcade_sel = (uint8_t)((app->arcade_sel + 1u) & 3u); need_static_draw = 1; }
                else if (ev == XYX_EV_OK && svc->stock_games[app->arcade_sel]) {
                    svc->stock_games[app->arcade_sel]();
                    svc->set_tick(40u);
                    svc->pause_cam();
                    svc->disp_en(1u);
                    need_static_draw = 1;
                }
            }
        }

        if (need_static_draw && app->tab >= 2u) {
            render_static_ui(svc, app);
        }
    }

    svc->free_mem(app);
}
