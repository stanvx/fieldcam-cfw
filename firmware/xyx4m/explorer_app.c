/* FieldCam on XYX-4M. All screens draw into the same NV21 display surfaces. */
#include "board.h"
#include "ux_features.h"
#include "sharpness_gate.h"
#include <string.h>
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
    if (!w || !h || w > 320 || h > 240 || ((w | h) & 1u) || 8u + y_sz + uv_sz != yca_len) return;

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
    } else if (style == FC_LOOK_GAME_BOY) {
        for (i = 0; i < XYX_FB_Y_SIZE; i++) yp[i] = 32 + 64 * (yp[i] >> 6);
        for (i = 0; i < XYX_FB_UV_SIZE; i += 2) { uv[i] = 111; uv[i+1] = 88; }
    } else if (style == FC_LOOK_NOIR_BW) {
        for (i = 0u; i < XYX_FB_UV_SIZE; i++) uv[i] = 128u;
    } else { /* CYANOTYPE BLUEPRINT */
        for (i = 0u; i < XYX_FB_UV_SIZE; i += 2u) {
            uv[i]     = 96u;
            uv[i + 1] = 172u;
        }
    }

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


enum { DEX_PAGES=24, MAX_PACKS=28, TILE=6152, THUMB=8+64*48*3/2, FAV_CAP=20000, GHOST=80*60 };
typedef struct { uint16_t id; uint8_t r,g,b,pad; char word[10]; } clue_t;
typedef struct { char name[12]; clue_t clue[5]; } pack_t;
typedef struct { char magic[4]; uint16_t version, count; pack_t pack[MAX_PACKS]; } quests_t;
#include "quests.h"
typedef char pack_layout[sizeof(pack_t)==92 ? 1 : -1];

static const char *const looks[] = {"NATURAL","SUNNY","COMIC","RETRO","NOIR","BLUEPRINT"};
static const char *const frames[] = {"NONE","INSTANT","JOURNAL","GARDEN","SPACE","COMIC"};
static const char *const lab_names[] = {"MONSTER","PAINT","ALCHEMY"};
static const fc_color_t colors[] = {FC_COL_RED,FC_COL_YELLOW,FC_COL_GREEN,FC_COL_BLUE};
static const fc_color_t recipes[][2] = {
    {FC_COL_RED,FC_COL_YELLOW},{FC_COL_BLUE,FC_COL_YELLOW},
    {FC_COL_RED,FC_COL_BRIGHT},{FC_COL_BLUE,FC_COL_RED}
};
static const char *const results[] = {"","ORANGE","GREEN","PINK","PURPLE"};
typedef struct {
    fieldcam_state_t st;
    xyx_status_t hw;
    pack_t weekly;
    unsigned week, before_browse;
    bool browsing;
    unsigned screen, entry, focus, tool, row, pack, target;
    bool hunt, overlay, drawing, quit, dirty, ready, recording, movie, owner_edit;
    bool unlocked, wait_release, selfie, stop, pending, fav_error;
    bool media_ok, ok_down;
    unsigned unlock_step;
    uint32_t unlock_start, last_ok;
    fc_sleep_timer_t sleep;
    uint32_t now, started, peek_at, toast_at, last_frame, last_poll;
    const char *toast;
    bool peek;
    char owner[13], path[20];
    int item, count, media_type;
    unsigned cursor;
    fc_gatekeeper_t gate;
    fc_selfie_timer_t timer;
    fc_stopmotion_t motion;
    fc_shake_detector_t shake;
    fc_sharp_gate_t sharp;
    fc_color_meter_t meter;
    fc_lighting_t lighting;
    unsigned lab, stage, streak, recipe;
    uint8_t poster[64*64*3/2], texture[64*64*3/2];
    uint8_t card[5][TILE], monster[9608];
    union { uint8_t frame[28800], thumbs[5][THUMB]; } cache;
    unsigned next_thumb;
    uint8_t ghost[GHOST], candidate[GHOST];
    bool frame_ready;
    char fav[FAV_CAP+1];
    char log[2048], failure[16];
    unsigned log_len, log_saved;
    bool testing, sensor_ok;
    unsigned trial;
    uint32_t trial_at;
    /* The card driver moves whole sectors straight to the caller's address without fixing alignment.
       Only this block touches the card. */
    uint8_t scratch[4096] __attribute__((aligned(64)));
} app_t;
static app_t *a;
static const fc_xyx_svc_t *io;
static uint8_t *y, *uv;

static bool get(int fd, void *dst, unsigned n)
{
    for (uint8_t *p=dst; n;) {
        unsigned k = n > sizeof a->scratch ? sizeof a->scratch : n;
        if (io->f_read(fd,a->scratch,k) != (int)k) return false;
        if (p != a->scratch) memcpy(p,a->scratch,k);
        n -= k;
        p += k;
    }
    return true;
}

static bool put(int fd, const void *src, unsigned n)
{
    for (const uint8_t *p=src; n;) {
        unsigned k = n > sizeof a->scratch ? sizeof a->scratch : n;
        memcpy(a->scratch,p,k);
        if (io->f_write(fd,a->scratch,k) != (int)k) return false;
        n -= k;
        p += k;
    }
    return true;
}

static unsigned read_file(const char *path, void *buf, unsigned limit)
{
    int fd = io->f_open(path,1);
    if (fd < 0) return 0;
    unsigned n = io->f_size(fd);
    if (!n || n > limit || !get(fd,buf,n)) n = 0;
    io->f_close(fd);
    return n;
}

static bool write_verified(const char *path, const void *data, unsigned n)
{
    int fd = io->f_open(path,11);
    if (fd < 0) return false;
    bool ok = put(fd,data,n);
    io->f_close(fd);
    if (!ok || (fd=io->f_open(path,1)) < 0) return false;
    ok = io->f_size(fd) == n;
    const uint8_t *p = data;
    while (ok && n) {
        unsigned k = n > sizeof a->scratch ? sizeof a->scratch : n;
        ok = io->f_read(fd,a->scratch,k) == (int)k;
        for (unsigned i=0; ok && i<k; i++) ok = a->scratch[i]==p[i];
        n -= k;
        p += k;
    }
    io->f_close(fd);
    return ok;
}

static void toast(const char *msg)
{
    a->toast = msg;
    a->toast_at = io->now_ms ? io->now_ms() : a->now;
    a->drawing = true;
}

/* EXPLORER/LOG.TXT holds the photo and picture steps of the last session, for faults that only show on the camera. */
static void note(const char *tag, const int *values, unsigned n)
{
    if (a->log_len+strlen(tag)+n*12+2 > sizeof a->log) return;
    while (*tag) a->log[a->log_len++]=*tag++;
    for (unsigned i=0;i<n;i++) {
        char digits[10];
        unsigned k=0, v=values[i]<0?0u-(unsigned)values[i]:(unsigned)values[i];
        a->log[a->log_len++]=' ';
        if (values[i]<0) a->log[a->log_len++]='-';
        do { digits[k++]='0'+v%10; v/=10; } while (v);
        while (k) a->log[a->log_len++]=digits[--k];
    }
    a->log[a->log_len++]='\n';
}

static void note_board(const char *tag, int item)
{
    int v[]={item,xyx_diag.step,xyx_diag.fd,xyx_diag.rc,(int)xyx_diag.size,(int)xyx_diag.free};
    note(tag,v,6);
}

static void store_log(void)
{
    if (a->log_len==a->log_saved || a->hw.sd!=4) return;
    int fd=io->f_open("EXPLORER/LOG.TXT",11);
    if (fd<0) return;
    if (put(fd,a->log,a->log_len)) a->log_saved=a->log_len;
    io->f_close(fd);
}

/* A numbered error names the step that failed. */
static const char *failure(const char *msg, unsigned step)
{
    unsigned n=strlen(msg);
    memcpy(a->failure,msg,n);
    a->failure[n]=' ';
    a->failure[n+1]='0'+step%10;
    a->failure[n+2]=0;
    store_log();
    return a->failure;
}

static bool load_state(const char *path, fieldcam_state_t *st)
{
    return read_file(path,st,sizeof *st) == sizeof *st && fc_state_validate(st);
}

static void link_photo(uint8_t ref[3],const uint8_t *digits)
{
    unsigned n=0;
    for (int j=0;j<5;j++) {
        if (digits[j]<'0' || digits[j]>'9') { memset(ref,0,3); return; }
        n=n*10+digits[j]-'0';
    }
    n++;
    ref[0]=n; ref[1]=n>>8; ref[2]=n>>16;
}

/* Old STATE files store up to 87 five-character references. Compact forward in place. */
static void import_links(void)
{
    uint8_t *old=(uint8_t *)&a->st+offsetof(fieldcam_state_t,photo_ref);
    for (int i=0;i<87;i++) link_photo(a->st.photo_ref[i],old+i*5);
    memset(old+87*3,0,sizeof a->st.photo_ref-87*3);
    a->st.week=a->st.week_stars=a->st.reserved=0;
    a->st.active_pack_idx=0;
}

static bool save(void)
{
    fieldcam_state_t prev;
    fc_state_seal(&a->st);
    if (a->hw.sd != 4) return false;
    if (load_state("EXPLORER/DEX.BIN",&prev) &&
        !write_verified("EXPLORER/DEX.BAK",&prev,sizeof prev)) return false;
    if (!write_verified("EXPLORER/DEX.BIN",&a->st,sizeof a->st)) return false;
    a->dirty = false;
    return true;
}

static void load(void)
{
    if (!load_state("EXPLORER/DEX.BIN",&a->st) &&
        !load_state("EXPLORER/DEX.BAK",&a->st)) {
        if (load_state("EXPLORER/STATE.BIN",&a->st) ||
            load_state("EXPLORER/STATE.BAK",&a->st)) {
            import_links();
        } else {
            bool legacy=load_state("STATE.BIN",&a->st);
            if (legacy) {
                import_links();
                /* V1/V2 numbered yellow and blue in the opposite order, and used #6 for pink. */
                uint8_t old=a->st.dex_caught_bits[0];
                a->st.dex_caught_bits[0]=(old & ~0x54u) | ((old & 4u)<<2) | ((old & 16u)>>2);
                if (old & 64u) a->st.dex_caught_bits[255/8] |= 1u<<(255%8);
            } else fc_state_init_default(&a->st);
            a->st.game_policy=FC_GAMES_OPEN; /* Original games stay open until a parent locks them. */
            unsigned n = read_file("EXPLORER/CONFIG.TXT",a->scratch,sizeof a->scratch-1);
            a->scratch[n]=0;
            if (n && !legacy) fc_state_apply_config_txt(&a->st,(char *)a->scratch);
            else if (n && !a->st.owner_name[0]) {
                fieldcam_state_t cfg;
                fc_state_init_default(&cfg);
                fc_state_apply_config_txt(&cfg,(char *)a->scratch);
                fc_state_set_owner_name(&a->st,cfg.owner_name);
            }
        }
    }
    if (a->st.photo_res > FC_RES_CLEAN_2X) a->st.photo_res = FC_RES_CLEAN_2X;
    if (a->st.camera_mode != FC_MODE_FILM_ROLL) a->st.camera_mode = FC_MODE_POINT_AND_SHOOT;
    if (a->st.film_roll_limit<6 || a->st.film_roll_limit>99) a->st.film_roll_limit = 24;
    fc_state_seal(&a->st);
    a->overlay = a->st.hud_enabled != 0;
    a->motion.ghost_enabled = true;
    a->wait_release = true;
}

/* Jan 1, 2000 was Saturday. An unset clock leaves the full library usable. */
static unsigned current_week(void)
{
    const uint32_t jan_2024=757382400u;
    uint32_t seconds=xyx_calendar_seconds();
    if (seconds<jan_2024 || seconds==UINT32_MAX) return 0;
    return (seconds/86400u+5)/7;
}

static void make_week(unsigned week)
{
    a->week=week;
    memcpy(a->weekly.name,"THIS WEEK",10);
    /* Pair five habitats with at least two home-friendly clues. Seven visits all 24 pages. */
    static const unsigned offsets[]={0,5,8,12,16};
    for (unsigned i=0;i<5;i++)
        a->weekly.clue[i]=quests.pack[(week*7+offsets[i])%DEX_PAGES].clue[i];
}

static bool weekly(void) { return a->pack==quests.count; }
static const pack_t *current_pack(void) { return weekly()?&a->weekly:&quests.pack[a->pack]; }
static const clue_t *clue(unsigned i) { return &current_pack()->clue[i]; }
static bool caught(unsigned i)
{
    if (weekly()) return a->week==a->st.week && (a->st.week_stars & (1u<<i));
    return fc_state_is_dex_caught(&a->st,clue(i)->id);
}

static bool art(const char *path, uint8_t *dest, unsigned side)
{
    unsigned n = 8+side*side*3/2;
    if (read_file(path,dest,n)==n && !strncmp((char *)dest,"FCYC",4) &&
        dest[4]==side && !dest[5] && dest[6]==side && !dest[7]) return true;
    dest[0] = 0;
    return false;
}

static void load_pack(void)
{
    a->next_thumb=0;
    for (unsigned i=0; i<5; i++) {
        a->cache.thumbs[i][0]=0;
        unsigned id = clue(i)->id;
        char path[]="CARDS/C000.YCA";
        path[7] = '0'+id/100;
        path[8] = '0'+id/10%10;
        path[9] = '0'+id%10;
        art(path,a->card[i],64);
    }
}

static void load_frame(void)
{
    char path[]="CARDS/F0.NVF";
    path[7] += a->st.photo_frame;
    a->frame_ready = a->st.photo_frame && read_file(path,a->cache.frame,sizeof a->cache.frame)==sizeof a->cache.frame;
    if (a->st.photo_frame && !a->frame_ready) toast("FRAME ERROR");
}

/* 0 when the file is a whole JPEG of this size, else the step that failed. */
static unsigned jpeg_check(const char *path, unsigned w, unsigned h)
{
    int fd = io->f_open(path,1);
    if (fd<0) return 1;
    uint8_t *buf = a->scratch;
    unsigned size = io->f_size(fd), n = size < 2048 ? size : 2048;
    unsigned scan = 0;
    bool ok = false, dimensions = false;
    int got = n >= 12 ? io->f_read(fd,buf,n) : 0;
    int seen[] = {(int)size,got,buf[0],buf[1],buf[2],buf[3],0,0};
    if (n >= 12 && got==(int)n && buf[0]==255 && buf[1]==216) {
        for (unsigned p=2; p+9<n && buf[p]==255;) {
            if (buf[p+1]==255) { p++; continue; }
            unsigned length = buf[p+2]*256u+buf[p+3];
            if (length<2 || length+2>n-p) break;
            if (buf[p+1]==192) {
                dimensions = length>=11 && buf[p+4]==8 && buf[p+5]*256u+buf[p+6]==h &&
                             buf[p+7]*256u+buf[p+8]==w;
            }
            if (buf[p+1]==218) {
                if (dimensions && length>=8) scan=p+length+2;
                break;
            }
            p += 2+length;
        }
    }
    if (scan && size>scan+2) {
        /* XYX leaves arbitrary bytes after EOI in the final 512-byte sector. */
        unsigned padding=(size%512==0)?511:0;
        unsigned limit=size>32768?size-32768:0;
        if (limit<=scan) limit=scan+1;
        while (size>limit) {
            n=size-limit;
            if (n>sizeof a->scratch) n=sizeof a->scratch;
            if (io->f_seek(fd,size-n,0)<0 || io->f_read(fd,buf,n)!=(int)n) break;
            size-=n;
            for (unsigned i=0;i<=padding && i+2<=n;i++) {
                if (buf[n-i-2]==255 && buf[n-i-1]==217) { ok=true; break; }
            }
            if (ok) break;
            padding=0;
            while (n && (buf[n-1]==0 || buf[n-1]==255)) n--;
            if (!n) continue;
            if (n==1 && size>limit && buf[0]==217) {
                ok=io->f_seek(fd,size-1,0)>=0 && io->f_read(fd,buf,1)==1 && buf[0]==255;
            } else ok=n>=2 && buf[n-2]==255 && buf[n-1]==217;
            break;
        }
    }
    io->f_close(fd);
    seen[6]=(int)scan;
    seen[7]=ok;
    note("JPEG",seen,8);
    return ok ? 0 : scan ? 4 : dimensions ? 3 : 2;
}

static bool media_path(const char *p, bool movie)
{
    if (!p || strlen(p)!=18 || strncmp(p,movie?"VIDEO/MOV":"PHOTO/PHO",9) ||
        strcmp(p+14,movie?".AVI":".JPG")) return false;
    for (int i=9; i<14; i++) if (p[i]<'0' || p[i]>'9') return false;
    return true;
}

static uint8_t *photo_ref(void) { return a->st.photo_ref[clue(a->target)->id-1]; }

static void review_path(unsigned index)
{
    memcpy(a->path,"PHOTO/PHO00000.JPG",19);
    const uint8_t *ref=a->st.photo_ref[clue(index)->id-1];
    unsigned n=ref[0]+256u*ref[1]+65536u*ref[2];
    if (!n || n>100000) a->path[0]=0;
    else {
        n--;
        for (int i=13;i>=9;i--) { a->path[i]='0'+n%10; n/=10; }
    }
    a->media_type=4;
}

static int heart_offset(void)
{
    if (!a->path[0]) return -1;
    for (int i=0; a->fav[i]; i+=19)
        if (!strncmp(a->fav+i,a->path,18)) return i;
    return -1;
}

static bool read_favs(const char *path)
{
    int fd = io->f_open(path,1);
    if (fd<0) return false;
    unsigned n = io->f_size(fd);
    bool ok = n && n<=FAV_CAP && get(fd,a->fav,n);
    io->f_close(fd);
    if (!ok || n%19!=2 || a->fav[n-2]!='#' || a->fav[n-1]!='\n') return false;
    a->fav[n-2]=0;
    for (unsigned i=0; i<n-2; i+=19) {
        if (a->fav[i+18]!='\n') return false;
        a->fav[i+18]=0;
        if (!media_path(a->fav+i,false) && !media_path(a->fav+i,true)) return false;
        a->fav[i+18]='\n';
    }
    return true;
}

static void favorites(void)
{
    a->fav_error=false;
    if (read_favs("EXPLORER/FAVS.TXT") || read_favs("EXPLORER/FAVS.BAK")) return;
    int fd=io->f_open("EXPLORER/FAVS.TXT",1);
    if (fd<0) fd=io->f_open("EXPLORER/FAVS.BAK",1);
    if (fd>=0) { io->f_close(fd); a->fav_error=true; }
    a->fav[0]=0;
}

static bool store_favs(const char *path)
{
    unsigned n = strlen(a->fav);
    memcpy(a->fav+n,"#\n",3);
    bool ok = write_verified(path,a->fav,n+2);
    a->fav[n]=0;
    return ok;
}

static void toggle_heart(void)
{
    int off=heart_offset();
    unsigned n=strlen(a->fav);
    if (a->fav_error || a->hw.sd!=4 || !a->path[0] ||
        (off<0 && n+21>FAV_CAP) || !store_favs("EXPLORER/FAVS.BAK")) {
        toast("SD ERROR"); return;
    }
    if (off<0) {
        memcpy(a->fav+n,a->path,18);
        a->fav[n+18]='\n';
        a->fav[n+19]=0;
    } else {
        for (unsigned i=(unsigned)off; i<=n-19; i++) a->fav[i]=a->fav[i+19];
    }
    if (!store_favs("EXPLORER/FAVS.TXT")) { favorites(); toast("SD ERROR"); }
    else a->drawing=true;
}

static void box(int x,int top,int w,int h,yuv_t color) { nv21_fill_rect(y,uv,x,top,w,h,color); }
static void rim(int x,int top,int w,int h,yuv_t color) { nv21_draw_border(y,uv,x,top,w,h,2,color); }
static void label(int x,int top,const char *s,yuv_t c) { nv21_draw_text(y,uv,x,top,s,c,2); }
static void center(int x,int top,const char *s,yuv_t c) { label(x-6*(int)strlen(s)+1,top,s,c); }
static void number(int x,int top,unsigned n,yuv_t c) { nv21_draw_num(y,uv,x,top,n,c,2); }

static void badge(int x,int top,bool heart,bool filled)
{
    static const unsigned stars[] = {8,8,28,127,62,62,54,34};
    static const unsigned hearts[] = {54,127,127,127,62,28,8,0};
    for (int j=0;j<8;j++) for (int i=0;i<7;i++)
        if ((heart?hearts:stars)[j] & (1u<<i))
            box(x+i*2-6,top+j*2-8,2,2,filled?(heart?COL_PINK:COL_GOLD):COL_BORDER);
}

static void status(void)
{
    unsigned level=a->hw.battery;
    yuv_t c = level<2 ? COL_RED : COL_GREEN;
    if (a->hw.sd==4) {
        box(254,8,14,16,COL_CREAM);
        box(254,8,4,4,COL_DARK);
        box(258,16,6,6,COL_DARK);
    } else label(242,8,"SD!",COL_RED);
    rim(278,10,28,14,COL_TEXT);
    box(306,14,2,6,COL_TEXT);
    if (a->hw.usb || level==5) label(286,10,"+",COL_GOLD);
    else if (level<=4) box(282,14,level*5,6,c);
}

static void header(const char *title)
{
    box(0,0,320,32,COL_DARK);
    box(10,8,4,16,COL_GOLD);
    box(16,8,4,16,COL_GREEN);
    box(22,8,4,16,COL_RED);
    label(34,10,title,COL_CREAM);
    status();
}

static void footer(const char *s)
{
    box(0,212,320,28,COL_DARK);
    center(160,220,s,COL_GOLD);
}

static void elapsed(unsigned ms)
{
    unsigned t=ms/1000;
    number(t>=600?226:238,10,t/60,COL_TEXT);
    label(250,10,":",COL_MUTED);
    number(264,10,(t%60)/10,COL_TEXT);
    number(276,10,t%10,COL_TEXT);
}

static void notification(void)
{
    if (!a->toast) return;
    int w=(int)strlen(a->toast)*12+16;
    if (w<120) w=120;
    box(160-w/2,196,w,26,COL_GOLD);
    center(160,202,a->toast,COL_BG);
}

static bool has_art(unsigned i) { return a->card[i][0] || clue(i)->id<=6; }
static void picture(unsigned i,int x,int top,bool small,bool muted)
{
    const clue_t *c = clue(i);
    int size = small?24:64;
    if (c->id<=6 && !a->card[i][0]) {
        int pad=small?2:7;
        yuv_t swatch = {(77*c->r+150*c->g+29*c->b)>>8,
            128+((-43*c->r-85*c->g+128*c->b)>>8),128+((128*c->r-107*c->g-21*c->b)>>8)};
        box(x,top,size,size,COL_CREAM);
        box(x+pad,top+pad,size-2*pad,size-2*pad,swatch);
        return;
    }
    const uint8_t *tile=a->card[i]+8;
    for (int j=0;j<size;j++) for (int k=0;k<size;k++) {
        int u=k*64/size, v=j*64/size;
        uint8_t luma=tile[v*64+u];
        y[(top+j)*320+x+k]=muted?luma*225/256:luma;
        if (!((j|k)&1)) for (int b=0;b<2;b++) {
            int value=tile[4096+(v/2)*64+(u&~1)+b];
            uv[(top+j)/2*320+x+k+b]=muted?128+((value-128)*5)/8:value;
        }
    }
}

static void caption(int x,int top,const char *text,yuv_t color)
{
    int n=(int)strlen(text);
    if (n<=7) { center(x,top,text,color); return; }
    int step=n==8?11:10;
    for (int j=0;j<n;j++)
        nv21_draw_char(y,uv,x-step*n/2+j*step,top,text[j],color,2);
}

static void grid(void)
{
    header(a->browsing?"CHOOSE":"FIELD DEX");
    box(162,0,158,32,COL_DARK);
    center(240,10,current_pack()->name,COL_GOLD);
    int found=0;
    for (unsigned i=0;i<6;i++) {
        int x=12+(i%3)*102, top=44+(i/3)*98;
        bool selected = a->focus==i;
        bool done = i<5 && caught(i);
        if (selected && !a->browsing) rim(x-5,top-5,102,98,COL_GOLD);
        box(x,top,92,88,COL_SURFACE);
        if (i==5) {
            if (a->browsing) {
                rim(x,top,92,88,COL_GOLD);
                for (int j=-4;j<=4;j++) {
                    int inset=(j<0?-j:j)*2;
                    box(x+8+inset,top+30+j*2,4,4,COL_GOLD);
                    box(x+80-inset,top+30+j*2,4,4,COL_GOLD);
                }
                center(x+46,top+24,"OK",COL_GOLD);
                center(x+46,top+58,"PICK",COL_TEXT);
                continue;
            }
            center(x+46,top+8,weekly()?"ALL 120":"PACKS",COL_GOLD);
            number(x+28,top+34,found,COL_GOLD);
            label(x+40,top+34,"/5",COL_TEXT);
            unsigned total=0, pages=DEX_PAGES;
            for (unsigned j=0;j<pages;j++) for (int k=0;k<5;k++)
                total+=fc_state_is_dex_caught(&a->st,quests.pack[j].clue[k].id);
            number(x+(total>=100?4:total>=10?16:28),top+62,total,COL_TEXT);
            label(x+40,top+62,"/",COL_MUTED);
            number(x+52,top+62,pages*5,COL_TEXT);
            continue;
        }
        const char *word=clue(i)->word;
        bool photo=done && a->cache.thumbs[i][0];
        if (photo) {
            nv21_blit_yca(y,uv,x+14,top+8,a->cache.thumbs[i],THUMB);
            if (has_art(i)) picture(i,x+4,top+40,true,false);
        } else if (has_art(i)) picture(i,x+14,top+4,false,!done);
        caption(x+46,top+(!has_art(i) && !photo?36:70),word,selected?COL_GOLD:COL_TEXT);
        if (done) {
            found++;
            rim(x,top,92,88,COL_GOLD);
            box(x+68,top+2,22,22,COL_DARK);
            badge(x+78,top+14,false,true);
        }
    }
}

static void hunt_hud(void)
{
    unsigned id=a->target;
    const char *word=clue(id)->word;
    bool art_ok=has_art(id);
    if (a->overlay) {
        box(0,0,320,28,COL_DARK);
        if (art_ok) picture(id,6,2,true,false);
        label(art_ok?38:6,8,word,COL_CREAM);
        for (int i=0;i<5;i++) badge(223+20*i,14,false,caught(i));
        for (int i=0;i<4;i++) {
            int x=(i&1)?306:12, t=(i&2)?226:36;
            int l=(i&1)?292:12, b=(i&2)?212:36;
            box(l-1,t-1,18,4,COL_DARK); box(x-1,b-1,4,18,COL_DARK);
            box(l,t,16,2,COL_GOLD); box(x,b,2,16,COL_GOLD);
        }
    }
    if (a->peek) {
        if (art_ok) {
            box(108,62,104,116,COL_CREAM);
            rim(108,62,104,116,COL_DARK);
            picture(id,128,72,false,false);
            caption(160,150,word,COL_DARK);
        } else {
            box(96,94,128,52,COL_CREAM);
            center(160,112,word,COL_BG);
        }
    }
}

static void border(void)
{
    if (!a->frame_ready) return;
    for (int j=0;j<120;j++) for (int i=0;i<160;i++) {
        uint8_t value=a->cache.frame[j*160+i];
        if (!value) continue;
        int p=j*640+2*i, q=19200+(j/2)*160+(i&~1);
        y[p]=y[p+1]=y[p+320]=y[p+321]=value;
        uv[j*320+2*i]=a->cache.frame[q]; uv[j*320+2*i+1]=a->cache.frame[q+1];
    }
}

static void camera_hud(void)
{
    bool video=a->screen==VIDEO;
    box(0,0,320,32,COL_DARK);
    rim(10,10,22,14,COL_CREAM);
    if (video) box(34,12,4,10,COL_RED);
    else box(14,6,10,4,COL_CREAM);
    box(18,14,6,6,a->shake.is_steady?COL_GREEN:COL_GOLD);
    number(42,10,1+(a->hw.lens!=0),COL_TEXT);
    if (a->recording) {
        label(70,10,"REC",COL_RED);
        elapsed(a->now-a->started);
        return;
    }
    if (video) label(68,10,"640X480",COL_CREAM);
    else if (a->stop) {
        label(68,10,"MOTION",COL_CREAM);
        number(152,10,a->motion.frame_count,COL_GOLD);
        if (a->motion.ghost_enabled) rim(210,10,16,14,COL_BLUE);
    } else if (a->st.camera_mode==FC_MODE_FILM_ROLL) {
        label(66,10,"ROLL",COL_CREAM);
        number(128,10,a->st.film_roll_count,COL_GOLD);
        label(156,10,"/",COL_MUTED);
        number(170,10,a->st.film_roll_limit,COL_CREAM);
    } else {
        label(62,10,a->st.photo_res?"2X":"1X",COL_CREAM);
        if (a->st.creative_look) {
            box(104,10,6,12,COL_BLUE); box(110,10,6,12,COL_GREEN); box(116,10,6,12,COL_RED);
            number(126,10,a->st.creative_look,COL_TEXT);
        }
        if (a->frame_ready) { rim(150,10,20,14,COL_GOLD); number(174,10,a->st.photo_frame,COL_TEXT); }
        if (a->selfie) label(202,10,"3S",COL_GOLD);
    }
    status();
}

static void lab_target(void)
{
    fc_color_meter_init(&a->meter,a->lab==2 ? recipes[a->recipe][a->stage] : colors[a->stage]);
}

static void lab_hud(void)
{
    header(lab_names[a->lab]);
    yuv_t color=color_bucket_yuv(a->meter.target);
    box(8,40,24,24,color);
    box(32,40,114,24,COL_DARK);
    label(38,46,color_bucket_name(a->meter.target),COL_TEXT);
    rim(118,88,84,64,COL_DARK);
    rim(120,90,80,60,a->meter.locked?COL_GREEN:color);
    box(120,156,80,8,COL_DARK);
    box(120,156,a->meter.charge*80/100,8,color);
    box(154,168,12,12,color_bucket_yuv(a->meter.seen_color));
    if (!a->lab) {
        nv21_blit_yca(y,uv,228,120,a->monster,sizeof a->monster);
        number(270,94,a->streak,COL_GOLD);
    } else if (a->lab==1) {
        for (unsigned j=0;j<64;j++) {
            memcpy(y+(j+118)*320+238,a->poster+j*64,64);
            if (j<32) memcpy(uv+(j+59)*320+238,a->poster+4096+j*64,64);
        }
        rim(236,116,68,68,COL_CREAM);
    } else {
        box(216,70,90,50,COL_DARK);
        for (unsigned i=0;i<2;i++) {
            box(228+44*i,78,22,22,color_bucket_yuv(recipes[a->recipe][i]));
            if (i<a->stage) rim(224+44*i,74,30,30,COL_CREAM);
        }
        label(254,82,"+",COL_CREAM);
        center(260,104,results[a->recipe+1],COL_CREAM);
    }
    footer(a->meter.too_dark?"MORE LIGHT":a->meter.locked?"OK  SNAP":"FIND THE COLOUR");
}

static void paint(void)
{
    /* Four masks paint a hot-air balloon from the sampled viewfinder texture. */
    uint8_t mask[768]={0};
    for (int j=0;j<64;j+=2) for (int i=0;i<64;i+=2) {
        int dx=i-32, dy=j-24;
        if (dx*dx+dy*dy>484 ? !(j>=48 && j<58 && i>=24 && i<40 && a->stage==3)
                             : (int)a->stage!=(i-10)/12) continue;
        int p=j*64+i, q=4096+j*32+i;
        mask[p/8]|=3u<<(p%8);
        mask[p/8+8]|=3u<<(p%8);
        mask[q/8]|=3u<<(q%8);
    }
    fc_paint_by_world_apply_mask(a->poster,a->texture,mask,sizeof a->poster);
}

static bool film(void) { return a->st.camera_mode==FC_MODE_FILM_ROLL; }
static bool live(unsigned screen) { return screen==VIDEO || screen==SHOOT || screen==LAB; }

static void row(unsigned index,unsigned selected,const char *name,const char *value)
{
    int t=38+(index%6)*28;
    bool focus=index==selected;
    box(10,t,300,26,focus?COL_GOLD:COL_SURFACE);
    label(18,t+6,name,focus?COL_BG:COL_CREAM);
    label(302-12*(int)strlen(value),t+6,value,focus?COL_DARK:COL_GOLD);
}

static void settings(void)
{
    static const char *const sounds[]={"SOFT","SILENT","WOOD"};
    static const char *const games[]={"PARENT","OFF","OPEN"};
    header("PARENTS");
    if (!a->unlocked) {
        rim(138,64,44,42,COL_GOLD);
        box(128,88,64,44,COL_GOLD);
        box(156,100,10,20,COL_DARK);
        center(160,154,"HOLD OK  3S",COL_CREAM);
        box(60,184,200,8,COL_BORDER);
        box(60,184,2*a->gate.progress_pct,8,COL_GOLD);
    } else if (a->owner_edit) {
        center(160,76,"OWNER",COL_MUTED);
        center(160,110,a->owner,COL_TEXT);
        box(88+12*a->cursor,130,10,4,COL_GOLD);
        footer("OK SAVE   BACK CANCEL");
    } else {
        row(0,a->row,"OWNER",a->st.owner_name);
        row(1,a->row,"PHOTO",a->st.photo_res?"2X 1280X960":"NATIVE 640X480");
        row(2,a->row,"SOUND",sounds[a->st.sound_profile]);
        row(3,a->row,"GAMES",games[a->st.game_policy]);
        row(4,a->row,"SHOOT",film()?"FILM ROLL":"NORMAL");
        footer("OK SELECT   BACK SAVE");
    }
}

static void tools(void)
{
    header("CAMERA TOOLS");
    row(0,a->tool,"LOOK",looks[a->st.creative_look]);
    row(1,a->tool,"FRAME",frames[a->st.photo_frame]);
    row(2,a->tool,"SELFIE",a->selfie?"3 SEC":"OFF");
    row(3,a->tool,"MOTION",a->stop?"ON":"OFF");
    row(4,a->tool,"PHOTO TEST","");
    row(5,a->tool,"PARENTS","");
    footer(a->tool<2?"PREVIEW ONLY":"OK SELECT   BACK SHOOT");
}

static void media(unsigned index)
{
    a->item=(int)index;
    a->path[0]=0;
    if (a->count<=0) return;
    const char *p=xyx_item(a->item,&a->media_type);
    if (media_path(p,a->media_type!=4)) memcpy(a->path,p,19);
}

static bool decode_photo(int fd)
{
    io->dcache_wb(y,XYX_FB_TOTAL_SIZE);
    bool ok=xyx_decode(fd,y);
    io->dcache_wb(y,XYX_FB_TOTAL_SIZE);
    note_board("PICTURE",a->item);
    int seen[]={y[0],y[120*320+160],y[239*320+319],uv[0],uv[60*320+160]};
    note("PIXELS",seen,5);
    return ok;
}

/* Fill one trophy per idle tick using the back buffer, never the live preview. */
static void thumbnail(unsigned index)
{
    review_path(index);
    if (!a->path[0]) return;
    int fd=io->f_open(a->path,1);
    if (fd<0) return;
    bool ok=decode_photo(fd);
    io->f_close(fd);
    if (!ok) return;
    uint8_t *out=a->cache.thumbs[index];
    static const uint8_t header_bytes[8]={'F','C','Y','C',64,0,48,0};
    memcpy(out,header_bytes,8);
    for (int j=0;j<48;j++) for (int i=0;i<64;i++) {
        out[8+j*64+i]=y[(j*5+2)*320+i*5+2];
        if (j<24) out[8+3072+j*64+i]=uv[(j*5+2)*320+(i/2)*10+4+(i&1)];
    }
}

static void album(void)
{
    bool review=a->screen==REVIEW;
    bool photo=a->media_type==4;
    int fd=a->path[0]?io->f_open(a->path,1):-1;
    a->media_ok=fd>=0;
    if (fd>=0) {
        if (photo) a->media_ok=decode_photo(fd);
        io->f_close(fd);
    }
    if (!a->media_ok) {
        box(0,0,320,240,COL_BG);
        center(160,112,!review && a->count<=0?"EMPTY":
               failure("FILE ERROR",a->path[0]?fd<0?1:2:3),COL_CREAM);
    } else if (!photo) {
        box(118,68,84,80,COL_SURFACE);
        for (int i=0;i<16;i++) box(146+i*2,82+i*3/2,2,50-i*3,COL_GOLD);
        center(160,164,a->path+6,COL_TEXT);
    }
    header(review?clue(a->target)->word:photo?"ALBUM":"VIDEO");
    if (heart_offset()>=0) badge(224,16,true,true);
    if (!review && a->item>0) number(126,10,a->item,COL_CREAM);
    if (review) footer("OK RETAKE   BACK DEX");
    else if (a->media_ok) footer(photo?"OK FAVOURITE   L/R MOVE":"OK PLAY   UP FAVOURITE");
}

static void draw(void)
{
    if (a->movie || live(a->screen)) return;
    if (!a->drawing) {
        if (a->screen!=DEX || a->browsing || a->hw.sd!=4) return;
        while (a->next_thumb<5 && !caught(a->next_thumb)) a->next_thumb++;
        if (a->next_thumb==5) return;
    }
    y=io->get_fb(0);
    if (!y) return;
    uv=y+XYX_FB_Y_SIZE;
    if (!a->drawing) thumbnail(a->next_thumb++);
    box(0,0,320,240,COL_BG);
    switch (a->screen) {
    case DEX: grid(); break;
    case TOOLS: tools(); break;
    case SETTINGS: settings(); break;
    case ALBUM: case REVIEW: album(); break;
    }
    notification();
    io->dcache_wb(y,XYX_FB_TOTAL_SIZE);
    io->present();
    a->drawing=false;
}

/* The factory sharpening draws dark outlines round edges. The photo test measured 30% less halo at the soft value.
   A lens flip reloads the factory table, so the status poll applies this again. */
enum { EDGE=0x95, EDGE_STOCK=0x65, EDGE_SOFT=0x43 };
static void soft_edge(bool on)
{
    if (xyx_sensor_id()==SENSOR_GC0310 && xyx_sensor_read(EDGE)==(on?EDGE_STOCK:EDGE_SOFT))
        xyx_sensor_write(EDGE,on?EDGE_SOFT:EDGE_STOCK);
}

static void end_test(void);
static void leave(void)
{
    if (a->movie) { xyx_movie_stop(); a->movie=false; }
    if (a->recording) { xyx_finish(); a->recording=false; }
    end_test();
    if (live(a->screen)) { soft_edge(false); xyx_preview(false); }
    if (a->dirty && !save()) toast("SD ERROR");
    a->timer=(fc_selfie_timer_t){0};
    a->pending=a->peek=a->ready=false;
}

static void enter(unsigned screen)
{
    a->toast=NULL;
    leave();
    if (screen==ALBUM && film() && a->st.film_roll_count<a->st.film_roll_limit) {
        screen=SHOOT; toast("ROLL LOCKED");
    }
    a->screen=screen;
    if (screen!=SHOOT && screen!=REVIEW && screen!=DEX) a->hunt=false;
    if (screen!=SHOOT && screen!=TOOLS) a->selfie=a->stop=false;
    a->drawing=true;
    a->wait_release=true;
    a->unlock_step=0;
    fc_gatekeeper_init(&a->gate);
    a->unlocked=false;

    if (live(screen)) {
        if (screen==SHOOT && !a->hunt) load_frame();
        if (screen==LAB) {
            art("CARDS/MONSTER.YCA",a->monster,80);
            memset(a->poster,128,sizeof a->poster);
            memset(a->poster,42,4096);
            a->stage=0;
            lab_target();
        }
        fc_shake_init(&a->shake);
        xyx_preview(true);
        soft_edge(true);
        a->last_frame=a->now;
    } else if (screen==DEX) {
        unsigned week=current_week();
        if (!a->hunt || a->pack>quests.count || (weekly() && !week))
            a->pack=week?quests.count:a->st.active_pack_idx%quests.count;
        a->focus=a->target=a->hunt?a->st.active_target_idx:0;
        a->browsing=false;
        make_week(week);
        load_pack();
    } else if (screen==REVIEW || screen==ALBUM) {
        favorites();
        if (screen==REVIEW) review_path(a->target);
        else {
            a->count=xyx_count();
            media(a->count>0?a->count:0);
        }
    }
}

static void lab_success(void)
{
    if (a->lab==1) paint();
    if (a->lab==2) {
        if (a->stage) {
            toast(results[fc_alchemy_mix(recipes[a->recipe][0],a->meter.target)]);
            a->recipe=(a->recipe+1)%4;
        } else toast("MIX!");
        a->stage^=1;
    } else {
        a->stage=(a->stage+1)%4;
        if (!a->lab) a->streak++;
        toast(a->lab?(a->stage?"PAINT!":"DONE!"):"YUM!");
    }
    lab_target();
}

/* Photo test: one scene, one change at a time, with stock repeated to show how much equal shots differ.
   Qualcomm's GC0310 driver supplies the edge value. Registers 0x127-0x12e cap the exposure, in lines, at each
   auto-exposure level. Stock allows five 0x78-line steps, one step per mains flicker. */
typedef struct { uint16_t reg; uint8_t stock, value; } tweak_t;
#define CAP(hi,lo) {0x127,2,hi},{0x128,0x58,lo},{0x129,2,hi},{0x12a,0x58,lo},{0x12b,2,hi},{0x12c,0x58,lo},{0x12d,2,hi},{0x12e,0x58,lo}
static const tweak_t tweaks[]={{EDGE,EDGE_STOCK,EDGE_SOFT},CAP(1,0x68),CAP(0,0xf0)};
enum { SOFT=1, THREE_STEPS=0xff<<1, TWO_STEPS=0xff<<9 };
enum { TWEAKS=sizeof tweaks/sizeof *tweaks, TRIAL_SETTLE_MS=1500 }; /* Auto exposure needs time to follow. */
static const unsigned trials[]={0,SOFT,0,SOFT,THREE_STEPS,TWO_STEPS,THREE_STEPS|SOFT,0};
enum { TRIALS=sizeof trials/sizeof *trials };

static void tune(unsigned mask)
{
    for (unsigned i=0;i<TWEAKS;i++) xyx_sensor_write(tweaks[i].reg,tweaks[i].stock);
    for (unsigned i=0;i<TWEAKS;i++) if (mask>>i&1) xyx_sensor_write(tweaks[i].reg,tweaks[i].value);
}

static void end_test(void)
{
    if (!a->testing) return;
    if (trials[a->trial]) tune(0);
    a->testing=false;
    store_log();
}

/* Skips sensor trials unless this is the sensor the values are for and it still holds the stock ones. */
static void next_trial(unsigned index,bool sensor)
{
    while (index<TRIALS && trials[index] && !sensor) index++;
    unsigned before=a->trial;
    if (index==TRIALS) { end_test(); toast("TEST DONE"); return; }
    if (trials[before] || trials[index]) tune(trials[index]);
    a->trial=index;
    a->trial_at=a->now;
}

static bool stock_sensor(void)
{
    int seen[TWEAKS+1]={xyx_sensor_id()};
    bool ok=seen[0]==SENSOR_GC0310;
    for (unsigned i=0;i<TWEAKS;i++) {
        seen[i+1]=xyx_sensor_read(tweaks[i].reg);
        ok=ok && seen[i+1]==tweaks[i].stock;
    }
    note("SENSOR",seen,TWEAKS+1);
    return ok;
}

static void begin_test(void)
{
    if (a->hw.sd!=4) { toast("NO SD"); return; }
    a->testing=true;
    a->trial=0;
    soft_edge(false);
    a->sensor_ok=stock_sensor();
    next_trial(0,a->sensor_ok);
}

static void trial_shot(void)
{
    char path[20]={0};
    unsigned index=a->trial;
    int lines=xyx_sensor_read(0x03)<<8|xyx_sensor_read(0x04); /* Exposure in use */
    bool ok=xyx_photo(io,1280,960,path);
    unsigned fault=!ok?9:media_path(path,false)?jpeg_check(path,1280,960):5;
    int v[]={(int)index,(int)trials[index],lines,xyx_sensor_read(tweaks[0].reg),(int)fault,(int)xyx_diag.size};
    note(ok?path:"TRIAL",v,6);
    if (!ok) { end_test(); toast(failure("PHOTO ERROR",(unsigned)xyx_diag.step)); return; }
    next_trial(index+1,a->sensor_ok);
}

static void capture(void)
{
    unsigned scale=a->st.photo_res+1;
    char path[20]={0};
    a->pending=false;
    if (a->hw.sd!=4 || !xyx_photo(io,640*scale,480*scale,path)) {
        note_board("PHOTO",(int)scale);
        toast(failure("PHOTO ERROR",(unsigned)xyx_diag.step));
        return;
    }
    note_board("PHOTO",(int)scale);
    unsigned fault=media_path(path,false)?jpeg_check(path,640*scale,480*scale):5;
    if (fault) { toast(failure("SAVE ERROR",fault)); return; }
    fieldcam_state_t prev=a->st;
    if (a->hunt) a->st.camera_mode=FC_MODE_EXPLORER;
    fc_capture_result_t result=fc_state_record_capture(&a->st,a->hunt?clue(a->target)->id:FC_DEX_MAX_ITEMS);
    a->st.camera_mode=prev.camera_mode;
    if (a->hunt) {
        link_photo(photo_ref(),(const uint8_t *)path+9);
        if (a->week && a->week==current_week()) {
            if (a->st.week!=a->week) { a->st.week=a->week; a->st.week_stars=0; }
            for (unsigned i=0;i<5;i++) if (a->weekly.clue[i].id==clue(a->target)->id)
                a->st.week_stars|=1u<<i;
        }
        a->st.active_target_idx=a->target;
    }
    if (!save()) {
        a->st=prev;
        toast("SD ERROR");
        return;
    }
    xyx_click(a->st.sound_profile);
    if (a->stop) {
        memcpy(a->ghost,a->candidate,GHOST);
        fc_stopmotion_add(&a->motion);
    }
    if (a->screen==LAB) lab_success();
    else if (a->hunt && a->week && a->st.week_stars==31 &&
             (prev.week!=a->week || prev.week_stars!=31)) toast("5 STARS!");
    else toast(result==FC_CAPTURE_NEW_DISCOVERY?"NEW FIND":result==FC_CAPTURE_UPGRADED_SHOT?"UPDATED":"SAVED");
}

static void shutter(void)
{
    if (a->pending || a->timer.seconds_left) return;
    if (a->hunt) {
        unsigned week=current_week();
        if (week!=a->week) {
            if (weekly()) { enter(DEX); return; }
            make_week(week);
        }
    }
    a->peek=false;
    if (!a->ready) { toast("CAMERA BUSY"); return; }
    if (a->hw.sd!=4) { toast("NO SD"); return; }
    if (!a->hunt && film() && a->st.film_roll_count>=a->st.film_roll_limit) { toast("ROLL FULL"); return; }
    if (a->screen==LAB && !a->meter.locked) { toast("FIND COLOUR"); return; }
    if (fc_selfie_timer_update(&a->timer,a->selfie,true,a->now)) {
        fc_sharp_gate_begin(&a->sharp,a->now,5,60,160,0);
        a->pending=true;
    }
}

static void finder(void)
{
    xyx_frame_t *f=xyx_acquire();
    if (!f) {
        if (a->now-a->last_frame>2000 && !a->recording) {
            if (a->hunt) { enter(DEX); toast("CAMERA ERROR"); }
            else if (a->screen==a->entry) a->quit=true;
            else { enter(a->entry); toast("CAMERA ERROR"); }
        }
        return;
    }
    a->last_frame=a->now;
    a->ready=true;
    y=f->y; uv=f->vu;
    io->dcache_wb(y,XYX_FB_Y_SIZE);
    io->dcache_wb(uv,XYX_FB_UV_SIZE);
    fc_luma_view_t view={y,XYX_FB_Y_SIZE,320,320,240,1,0};
    fc_shake_update(&a->shake,&view);
    bool snap=a->pending && fc_sharp_gate_feed(&a->sharp,&view,a->now)==FC_GATE_COMMIT_CURRENT;
    if (a->screen==LAB) {
        fc_roi_scan_t roi;
        fc_scan_nv21_roi_64(y,uv,320,240,320,320,a->lighting,&roi);
        fc_color_meter_update(&a->meter,&roi);
        if (snap && (roi.votes[a->meter.target]<FC_MATCH_VOTES_MIN || !a->meter.locked)) {
            a->pending=snap=false;
            toast("TRY AGAIN");
        }
        if (snap && a->lab==1) {
            for (int i=0;i<64;i++) {
                memcpy(a->texture+i*64,y+(i+88)*320+128,64);
                if (i<32) memcpy(a->texture+4096+i*64,uv+(i+44)*320+128,64);
            }
        }
        lab_hud();
    } else {
        if (a->stop) {
            if (snap) for (int i=0;i<GHOST;i++) a->candidate[i]=y[(i/80)*1280+(i%80)*4];
            if (fc_stopmotion_ghost_pct(&a->motion))
                for (int j=0;j<240;j++) for (int i=0;i<320;i++)
                    y[j*320+i]=(3*y[j*320+i]+a->ghost[(j/4)*80+i/4])/4;
        }
        if (a->screen==SHOOT && !a->hunt) { apply_live_style(y,uv,a->st.creative_look); border(); }
        if (a->hunt) hunt_hud();
        else if (a->testing) {
            header("PHOTO TEST");
            number(184,10,a->trial+1,COL_GOLD);
            label(196,10,"/",COL_MUTED);
            number(208,10,TRIALS,COL_CREAM);
            footer("HOLD STILL   BACK STOP");
        } else camera_hud();
        if (a->timer.seconds_left) {
            box(128,78,64,80,COL_DARK);
            nv21_draw_num(y,uv,136,88,a->timer.seconds_left,COL_GOLD,9);
        }
    }
    notification();
    io->dcache_wb(y,XYX_FB_Y_SIZE);
    io->dcache_wb(uv,XYX_FB_UV_SIZE);
    xyx_present(f);
    if (snap) {
        capture();
        if (io->now_ms) a->last_frame=io->now_ms();
    } else if (a->testing && a->now-a->trial_at>=TRIAL_SETTLE_MS) {
        trial_shot();
        if (io->now_ms) a->last_frame=a->trial_at=io->now_ms();
    }
}

static unsigned cycle(unsigned pos,unsigned count,bool prev)
{
    return (pos+(prev?count-1:1))%count;
}

static void end_clip(void)
{
    a->recording=false;
    toast(xyx_finish()?"CLIP SAVED":"VIDEO ERROR");
    a->last_frame=a->now;
}

static void play_movie(void)
{
    int fd=io->f_open(a->path,1);
    if (fd>=0 && xyx_movie(fd)) { a->movie=true; return; }
    if (fd>=0) io->f_close(fd);
    toast("VIDEO ERROR");
}

static void edit_owner(unsigned key)
{
    static const char chars[]=" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-'";
    if (key==XYX_EV_OK || key==XYX_EV_BACK) {
        if (key==XYX_EV_OK) { fc_state_set_owner_name(&a->st,a->owner); a->dirty=true; }
        a->owner_edit=false;
    } else if (key==XYX_EV_LEFT || key==XYX_EV_RIGHT)
        a->cursor=cycle(a->cursor,12,key==XYX_EV_LEFT);
    else {
        char *c=&a->owner[a->cursor];
        const char *p=memchr(chars,*c,sizeof chars-1);
        *c=chars[cycle(p?(unsigned)(p-chars):0,sizeof chars-1,key==XYX_EV_DOWN)];
    }
}

/* A locked game leads here. Opening it returns to the native carousel with the games open. */
static void unlock(void)
{
    if (a->entry==SETTINGS && a->st.game_policy!=FC_GAMES_LOCKED_OFF) {
        *io->classics_open=1;
        a->quit=true;
        return;
    }
    enter(SETTINGS);
    a->unlocked=true;
    a->row=a->entry==SETTINGS?3:0;
}

static void settings_input(unsigned key)
{
    if (!a->unlocked) {
        /* Some boards deliver OK events without a usable shutter level. */
        static const uint8_t sequence[]={XYX_EV_UP,XYX_EV_DOWN,XYX_EV_LEFT,XYX_EV_UP,XYX_EV_OK};
        if (a->now-a->unlock_start>=4000 || key!=sequence[a->unlock_step]) a->unlock_step=0;
        if (key==sequence[a->unlock_step]) {
            if (!a->unlock_step) a->unlock_start=a->now;
            if (++a->unlock_step==sizeof sequence) unlock();
        }
        return;
    }
    if (key==XYX_EV_UP || key==XYX_EV_DOWN) { a->row=cycle(a->row,5,key==XYX_EV_UP); return; }
    switch (a->row) {
    case 0:
        memset(a->owner,' ',12);
        for (int i=0;i<12 && a->st.owner_name[i];i++) a->owner[i]=a->st.owner_name[i];
        a->owner_edit=true;
        a->cursor=0;
        return;
    case 1: fc_settings_cycle_photo_res(&a->st); break;
    case 2: fc_settings_cycle_sound(&a->st); break;
    case 3: fc_settings_cycle_game_policy(&a->st); break;
    case 4:
        a->st.camera_mode=film()?FC_MODE_POINT_AND_SHOOT:FC_MODE_FILM_ROLL;
        if (film()) fc_state_reset_film_roll(&a->st);
        break;
    }
    a->dirty=true;
}

static void tools_input(unsigned key)
{
    if (key==XYX_EV_UP || key==XYX_EV_DOWN) { a->tool=cycle(a->tool,6,key==XYX_EV_UP); return; }
    bool prev=key==XYX_EV_LEFT;
    switch (a->tool) {
    case 0: a->st.creative_look=cycle(a->st.creative_look,FC_LOOK_COUNT,prev); a->dirty=true; break;
    case 1: a->st.photo_frame=cycle(a->st.photo_frame,FC_FRAME_COUNT,prev); a->dirty=true; break;
    case 2:
        a->selfie=!a->selfie; a->stop=false;
        if (a->selfie && !a->hw.lens) { enter(SHOOT); xyx_flip(); return; }
        break;
    case 3:
        a->stop=!a->stop; a->selfie=false;
        a->motion=(fc_stopmotion_t){0,true};
        break;
    case 4:
        if (key!=XYX_EV_OK) return;
        a->selfie=a->stop=false;
        enter(SHOOT);
        begin_test();
        return;
    case 5:
        if (key==XYX_EV_OK) enter(SETTINGS);
        return;
    }
    if (key==XYX_EV_OK) enter(SHOOT);
}

static void select_grid(unsigned key)
{
    unsigned *pos=&a->focus;
    if (key==XYX_EV_LEFT || key==XYX_EV_RIGHT)
        *pos=*pos/3*3+cycle(*pos%3,3,key==XYX_EV_LEFT);
    else if (key==XYX_EV_UP || key==XYX_EV_DOWN) *pos=(*pos+3)%6;
    else if (key==XYX_EV_OK) {
        if (*pos==5) {
            a->browsing=true;
            a->before_browse=a->pack;
            if (weekly()) a->pack=a->st.active_pack_idx%quests.count;
            load_pack();
        } else {
            a->target=*pos;
            a->st.active_target_idx=*pos;
            a->hunt=true;
            enter(caught(*pos)?REVIEW:SHOOT);
        }
    }
}

static void input(unsigned key)
{
    bool ok=key==XYX_EV_OK, left=key==XYX_EV_LEFT, right=key==XYX_EV_RIGHT;
    bool up=key==XYX_EV_UP, down=key==XYX_EV_DOWN;
    if (key==XYX_EV_POWER_OFF) { a->quit=true; return; }
    if (!ok && !up && !down && !left && !right && key!=XYX_EV_BACK) return;
    a->drawing=true;
    a->toast=NULL;
    if (a->owner_edit) { edit_owner(key); return; }
    if (a->screen==DEX && a->browsing) {
        if (ok || key==XYX_EV_BACK) {
            a->browsing=false;
            if (!ok) a->pack=a->before_browse;
            else {
                a->focus=0;
                if (!weekly()) a->st.active_pack_idx=a->pack;
            }
        } else {
            unsigned count=quests.count+(a->week!=0);
            unsigned jump=(up || down)?6%count:1;
            a->pack=(a->pack+((up || left)?count-jump:jump))%count;
        }
        load_pack();
        return;
    }
    if (a->movie) {
        if (ok) xyx_movie_toggle();
        if (key==XYX_EV_BACK) { xyx_movie_stop(); a->movie=false; }
        return;
    }
    if (key==XYX_EV_BACK) {
        if (a->pending || a->timer.seconds_left) { a->pending=false; a->timer=(fc_selfie_timer_t){0}; return; }
        if (a->recording) { end_clip(); return; }
        if (a->testing) { end_test(); toast("TEST STOPPED"); return; }
        if (a->screen==DEX && a->week && !weekly()) {
            a->pack=quests.count;
            a->focus=0;
            load_pack();
        } else if (a->screen==a->entry) { a->quit=true; return; }
        else if (a->screen==SETTINGS) enter(TOOLS);
        else if (a->screen==REVIEW || (a->screen==SHOOT && a->hunt)) enter(DEX);
        else enter(a->entry);
        return;
    }
    if (a->pending || a->timer.seconds_left || a->testing) return;
    switch (a->screen) {
    case DEX: select_grid(key); break;
    case VIDEO:
        if (ok && a->recording) end_clip();
        else if (ok) {
            if (a->ready && a->hw.sd==4 && xyx_record(io)) {
                a->recording=true;
                a->started=a->now;
            } else toast("VIDEO ERROR");
        } else if (left && !a->recording) xyx_flip();
        break;
    case SHOOT:
        if (ok) shutter();
        else if (a->hunt) {
            if (left) {
                a->st.hud_enabled=a->overlay=!a->overlay;
                a->dirty=true;
            } else if (right) { a->peek=true; a->peek_at=a->now; }
            else {
                a->peek=false;
                a->target=cycle(a->target,5,up);
                a->st.active_target_idx=a->target;
                a->dirty=true;
            }
        } else if (right) enter(TOOLS);
        else if (a->stop) {
            if (left && fc_stopmotion_undo(&a->motion)) {
                a->motion.ghost_enabled=false;
                toast("COUNT BACK");
            } else if (up || down) fc_stopmotion_toggle_ghost(&a->motion);
        } else if (left) xyx_flip();
        else if (up) enter(ALBUM);
        else if (down) enter(VIDEO);
        break;
    case TOOLS: tools_input(key); break;
    case REVIEW:
        if (ok) enter(SHOOT);
        else if (up && a->media_ok) toggle_heart();
        break;
    case ALBUM:
        if (a->count<1) break;
        if (left || right) media(1+cycle(a->item-1,a->count,left));
        else if (a->media_ok && (up || (ok && a->media_type==4))) toggle_heart();
        else if (ok && a->media_ok) play_movie();
        break;
    case SETTINGS: settings_input(key); break;
    case LAB:
        if (ok) shutter();
        else if (left || right) {
            a->lab=cycle(a->lab,3,left);
            a->stage=0;
            lab_target();
        } else {
            a->lighting=up?FC_LIGHT_DAYLIGHT:FC_LIGHT_INDOOR;
            toast(up?"DAYLIGHT":"INDOOR");
            lab_target();
        }
        break;
    }
}

static void step(unsigned key,uint32_t now)
{
    a->now=now;
    bool pressed=key>=XYX_EV_OK && key<=XYX_EV_POWER_OFF;
    if (a->peek && now-a->peek_at>=2000) a->peek=false;
    if (a->toast && now-a->toast_at>=1500) { a->toast=NULL; a->drawing=true; }
    if (pressed || now-a->last_poll>=(a->screen==SETTINGS?50u:500u)) {
        a->last_poll=now;
        xyx_status_t st=xyx_status();
        if (st.sd!=a->hw.sd || st.battery!=a->hw.battery || st.usb!=a->hw.usb)
            a->drawing=true;
        a->hw=st;
        if (live(a->screen) && !a->testing && !a->recording) soft_edge(true);
        unsigned week=a->screen==DEX && !a->browsing?current_week():a->week;
        if (week!=a->week) {
            make_week(week);
            if (weekly()) {
                if (!a->week) a->pack=0;
                a->focus=0;
                load_pack();
                a->drawing=true;
                key=0;
            }
        }
        if (!st.shutter) a->wait_release=false;
        if (!st.shutter || (pressed && key!=XYX_EV_OK)) a->ok_down=false;
        if (key==XYX_EV_OK) {
            if (a->ok_down && now-a->last_ok<400) key=0;
            a->ok_down=st.shutter;
            a->last_ok=now;
        }
        if (a->screen==SETTINGS && !a->unlocked) {
            unsigned before=a->gate.progress_pct;
            bool held=st.shutter && !a->wait_release;
            if (fc_gatekeeper_update(&a->gate,held?FC_KEY_SHUTTER:0,true,now)) {
                unlock();
                key=0;
            }
            if (before!=a->gate.progress_pct) a->drawing=true;
        }
    }
    if (key) input(key);
    if (a->quit) return;
    if (a->recording && (!xyx_recording() || a->hw.sd!=4 || now-a->started>=600000)) end_clip();
    if (a->movie && xyx_movie_state()==IDLE) {
        xyx_movie_stop();
        a->movie=false;
        a->drawing=true;
    }
    if (fc_selfie_timer_update(&a->timer,a->selfie,false,now)) {
        fc_sharp_gate_begin(&a->sharp,now,5,60,160,0);
        a->pending=true;
    }
    if (live(a->screen)) finder();
    else draw();
    if (fc_sleep_timer_update(&a->sleep,pressed,a->recording || a->movie,
        false,now)==FC_SLEEPING) a->quit=true;
}

void fc_app_main(const fc_xyx_svc_t *svc)
{
    if (!svc || svc->magic!=FC_XYX_SVC_MAGIC || svc->version!=FC_XYX_SVC_VER) return;
    static const uint8_t entries[TILE_CLASSICS]={DEX,LAB,SHOOT};
    unsigned slot=xyx_game_slot();
    io=svc;
    a=io->malloc_aligned(sizeof *a,64);
    if (!a) return;
    memset(a,0,sizeof *a);
    a->entry=slot<TILE_CLASSICS?entries[slot]:SETTINGS;
    a->screen=SETTINGS; /* No live preview to stop yet. */
    a->hw=xyx_status();
    io->pause_cam();
    io->disp_en(1);
    load();
    a->now=a->last_ok=io->now_ms();
    a->ok_down=a->hw.shutter;
    fc_sleep_timer_init(&a->sleep,a->now);
    enter(a->entry);
    void *queue=io->msg_queue_ptr();
    bool power=false;
    while (!a->quit && queue) {
        uint8_t err=0;
        unsigned key=io->msg_recv(queue,&err)&255u;
        if (err) key=0;
        power=key==XYX_EV_POWER_OFF;
        step(key,io->now_ms());
        if (!a->quit && !a->movie && !a->recording) io->sleep_ms(1);
    }
    leave();
    store_log();
    power=power || a->sleep.state==FC_SLEEPING;
    io->free_mem(a);
    a=NULL;
    if (power) io->mode_request(XYX_MODE_POWEROFF,0);
}
