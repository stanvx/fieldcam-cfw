/*
 * FieldCam CFW: XYX-4M resident code
 *
 * Linked over one function that nothing in the stock image calls, so all five original games
 * stay intact. Three jobs:
 *   - load one Games tile at a time from flash (stock keeps all five in RAM)
 *   - ask for a parent unlock before an original game when the saved policy says so
 *   - load ARCADE.BIN from the SD card. A missing or damaged file returns to the Games carousel.
 */
#include "xyx_svc.h"

extern uint8_t *fw_game_get_fb(uint32_t copy_bg);
extern void     fw_game_present(void);
extern void     fw_game_pause_cam(void);
extern void     fw_game_disp_en(uint32_t enable);
extern void     fw_clear_screen(uint32_t ms);
extern uint32_t fw_msg_recv(void *queue, uint8_t *err_out);
extern uint32_t fw_now_ms(void);
extern void     fw_sleep_ms(uint32_t ms);
extern void     fw_mode_request(uint32_t mode, uint32_t arg);
extern void    *fw_malloc_aligned(uint32_t size, uint32_t align);
extern void     fw_free(void *ptr);
extern void    *fw_memcpy(void *dst, const void *src, uint32_t len);
extern void     fw_dcache_wb(void *addr, uint32_t len);
extern void     fw_dcache_inval(void *addr, uint32_t len);
extern void     fw_icache_reset(void);
extern int      fw_f_open(const char *path, int mode);
extern int      fw_f_read(int fd, void *buf, uint32_t len);
extern int      fw_f_write(int fd, const void *buf, uint32_t len);
extern int      fw_f_seek(int fd, uint32_t offset, uint32_t whence);
extern void     fw_f_close(int fd);
extern uint32_t fw_f_size(int fd);
extern void     fw_game_snake(void);
extern void     fw_game_sokoban(void);
extern void     fw_game_maze(void);
extern void     fw_game_planes(void);
extern void     fw_game_tetris(void);
extern void     fw_flash_read(uint32_t offset, void *dst, uint32_t len);
extern void     fw_cam_sensor_init(void);
extern void     fw_cam_preview_en(uint32_t enable);
extern void     fw_cam_isp_start(void);
extern void    *fw_cam_get_live_frame(void);
extern void     fw_cam_display_frame(void *frame);
extern void     fw_cam_display_kick(void);
extern void     fw_take_photo_sd(void);
extern void     fw_take_photo_spi(void);
extern void     fw_play_sound(uint32_t sound_id);
extern void     fw_flip_lens(void);

enum { TILE_BYTES = 120 * 120 * 3 / 2, POLICY_OPEN = 2 };
#define SELECTED (*(volatile uint8_t *)0x02072820u)
#define GAME_FN  (*(void (*volatile *)(void))0x02075f30u)
#define SD_STATE (*(volatile uint8_t *)0x02075e3du)

/* This region is copied to RAM at boot, so these are ordinary zeroed variables. */
#define RESIDENT __attribute__((section(".data")))
RESIDENT void *fc_tiles[TILE_COUNT] = {0};
static RESIDENT uint8_t g_classics_open = 0;

static void *get_sys_msg_queue(void)
{
    /* *(void **)(0x02075e38 + 108) — verified in Game 0..4 */
    return *(void *volatile *)0x02075ea4u;
}

static const fc_xyx_svc_t g_svc = {
    FC_XYX_SVC_MAGIC,
    FC_XYX_SVC_VER,
    fw_game_get_fb,
    fw_game_present,
    fw_game_pause_cam,
    fw_game_disp_en,
    fw_clear_screen,
    fw_msg_recv,
    get_sys_msg_queue,
    fw_now_ms,
    fw_sleep_ms,
    fw_mode_request,
    fw_malloc_aligned,
    fw_free,
    fw_memcpy,
    fw_dcache_wb,
    fw_dcache_inval,
    fw_icache_reset,
    fw_f_open,
    fw_f_read,
    fw_f_write,
    fw_f_seek,
    fw_f_close,
    fw_f_size,
    fw_cam_sensor_init,
    fw_cam_preview_en,
    fw_cam_isp_start,
    fw_cam_get_live_frame,
    fw_cam_display_frame,
    fw_cam_display_kick,
    fw_take_photo_sd,
    fw_take_photo_spi,
    fw_play_sound,
    fw_flip_lens,
    &g_classics_open
};

void fc_host_entry(void)
{
    int fd;
    uint32_t size;
    uint8_t *buf;
    int got;

    fd = fw_f_open("ARCADE.BIN", 1);
    if (fd < 0) {
        return;
    }

    size = fw_f_size(fd);
    if (size < 512u || (size & 511u) || size > 0x0C0000u) { /* Whole sectors, up to 768 KiB */
        fw_f_close(fd);
        return;
    }

    buf = (uint8_t *)fw_malloc_aligned(size, 64u);
    if (!buf) {
        fw_f_close(fd);
        return;
    }

    got = fw_f_read(fd, buf, size);
    fw_f_close(fd);

    if (got != (int)size) {
        fw_free(buf);
        return;
    }

    fw_dcache_wb(buf, size);
    const uint32_t *words = (const uint32_t *)buf;
    uint32_t hash = 2166136261u;
    for (uint32_t i = 0; i < size - 4u; i++) hash = (hash ^ buf[i]) * 16777619u;
    if (hash != words[size / 4u - 1u] || words[1] != 0x4f4c4552u ||
        words[2] < 52u || words[2] > size - 4u || words[2] != words[5] ||
        words[3] > size / 8u || words[2] + words[3] * 8u != size - 4u ||
        words[4] || words[6] > words[2] || words[7] > words[2] - words[6]) {
        fw_free(buf);
        return;
    }
    fw_icache_reset();

    ((fc_explorer_entry_t)(void *)buf)(&g_svc);

    fw_free(buf);
}

/* The stock OK handler indexes this in place of its five-entry table. */
void (*const fc_games[TILE_COUNT])(void) = {
    fc_host_entry, fc_host_entry, fc_host_entry,
    fw_game_snake, fw_game_sokoban, fw_game_maze, fw_game_planes, fw_game_tetris
};

/* Ours sit in the unused tails of three re-encoded backgrounds. The build reads this table to place
 * them and refuses an offset that overlaps a picture. Slot 31 keeps the five stock tiles. */
enum { STOCK_TILES = 0x113b17 };
const uint32_t fc_tile_flash[TILE_COUNT] = {
    0x0748c4, 0x10e6b7, 0x1bea7a,
    STOCK_TILES, STOCK_TILES + TILE_BYTES, STOCK_TILES + 2 * TILE_BYTES,
    STOCK_TILES + 3 * TILE_BYTES, STOCK_TILES + 4 * TILE_BYTES
};

/* A slide shows two tiles: the selected one and the next. Reuse the buffer that is off screen. */
void *fc_tile_load(uint32_t index)
{
    void *buf = 0;
    if (fc_tiles[index]) return fc_tiles[index];
    for (uint32_t i = 0; i < TILE_COUNT && !buf; i++) {
        if (i == SELECTED) continue;
        buf = fc_tiles[i];
        fc_tiles[i] = 0;
    }
    if (!buf) buf = fw_malloc_aligned(TILE_BYTES, 32u);
    if (!buf) return 0;
    fw_flash_read(fc_tile_flash[index], buf, TILE_BYTES);
    fw_dcache_wb(buf, TILE_BYTES);
    return fc_tiles[index] = buf;
}

/* Take both buffers on entry, so a later slide never allocates. */
void *fc_tiles_enter(void)
{
    uint32_t i = SELECTED;
    return fc_tile_load(i) ? fc_tile_load(i + 1u < TILE_COUNT ? i + 1u : 0u) : 0;
}

static int classics_locked(void)
{
    int fd, locked = 0;
    if (g_classics_open || SD_STATE != 4u) return 0;
    fd = fw_f_open("EXPLORER/DEX.BIN", 1);
    if (fd < 0) return 0;
    uint8_t *st = (uint8_t *)fw_malloc_aligned(512u, 64u);
    if (st) {
        if (fw_f_size(fd) == 512u && fw_f_read(fd, st, 512u) == 512) {
            uint32_t sum = 0;
            for (uint32_t i = 0; i < 508u; i++) sum += st[i];
            locked = sum == *(const uint32_t *)(const void *)(st + 508) && st[25] != POLICY_OPEN;
        }
        fw_free(st);
    }
    fw_f_close(fd);
    return locked;
}

/* Snake runs with its own display buffers, so swap the function before the mode starts. */
void fc_launch(uint32_t mode)
{
    if (SELECTED >= TILE_CLASSICS && classics_locked()) GAME_FN = fc_host_entry;
    fw_mode_request(mode, 0);
}
