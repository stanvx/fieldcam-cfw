/*
 * FieldCam CFW — Boot-Safe XYX-4M SD-Card Host (Tier 2)
 *
 * Linked at 0x02015c28 inside isolated Game 0 slot [0x02015c28, 0x020165b8) (2448 bytes).
 * Zero external callers except Game slot 0. Never touches boot header or DestBin.bin updater.
 *
 * Loads EXPLORER.BIN from SD card root into aligned RAM, invalidates D-cache, resets I-cache,
 * and invokes entry(&svc). If EXPLORER.BIN is absent or invalid, returns cleanly to menu.
 */
#include "xyx_svc.h"

extern uint8_t *fw_game_get_fb(uint32_t copy_bg);
extern void     fw_game_present(void);
extern void     fw_game_pause_cam(void);
extern void     fw_game_disp_en(uint32_t enable);
extern void     fw_game_set_tick(uint32_t ms);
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
extern void     fw_stock_game1(void);
extern void     fw_stock_game2(void);
extern void     fw_stock_game3(void);
extern void     fw_stock_game4(void);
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
    fw_game_set_tick,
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
    { fw_stock_game1, fw_stock_game2, fw_stock_game3, fw_stock_game4 },
    fw_cam_sensor_init,
    fw_cam_preview_en,
    fw_cam_isp_start,
    fw_cam_get_live_frame,
    fw_cam_display_frame,
    fw_cam_display_kick,
    fw_take_photo_sd,
    fw_take_photo_spi,
    fw_play_sound,
    fw_flip_lens
};

void __attribute__((section(".text.entry"))) fc_host_entry(void)
{
    int fd;
    uint32_t size;
    uint8_t *buf;
    int got;

    fd = fw_f_open("EXPLORER.BIN", 1);
    if (fd < 0) {
        return;
    }

    size = fw_f_size(fd);
    if (size < 32u || size > 0x0C0000u) { /* 32 B .. 768 KiB sanity cap */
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

    /* Ensure DMA-loaded bytes are visible to both CPU D-cache and I-cache */
    fw_dcache_inval(buf, size);
    fw_icache_reset();

    ((fc_explorer_entry_t)(void *)buf)(&g_svc);

    fw_free(buf);
}
