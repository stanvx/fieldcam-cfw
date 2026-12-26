/*
 * FieldCam CFW — XYX-4M SD-Card Host (Tier 2)
 *
 * Linked at 0x02015c28 inside isolated Game 0 slot [0x02015c28, 0x020165b8) (2448 bytes).
 * Game slot 0 hosts the app. The menu OK callback dispatches to it.
 *
 * Loads EXPLORER.BIN from SD card root into aligned RAM, writes back D-cache, resets I-cache,
 * and invokes entry(&svc). If EXPLORER.BIN is absent or invalid, returns cleanly to menu.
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
    if (size < 56u || (size & 3u) || size > 0x0C0000u) { /* 32 B .. 768 KiB sanity cap */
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

    /* Preserve the CPU-copied FAT tail before resetting the instruction cache */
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

// Only the menu OK event is redirected. Keep the factory camera available without SD.
extern int fw_menu_ok(void *ui, unsigned phase, const unsigned *event);
extern void fw_launch_explorer(void);

int __attribute__((section(".text.menu"))) fc_menu_ok(void *ui, unsigned phase, const unsigned *event)
{
    const volatile uint8_t *sys = (const volatile uint8_t *)0x02075e38u;
    if (phase != 1u || !event || *event || sys[96] > 5u) return 0;
    if (sys[5] != 4u) return sys[96] == 0u ? fw_menu_ok(ui, phase, event) : 0;
    fw_launch_explorer();
    return 0;
}
