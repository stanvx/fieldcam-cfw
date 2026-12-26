/*
 * FieldCam CFW — XYX-4M Hardware Service Table (Tier 2)
 *
 * Verified from XYX-4M / 0310+0310 / 3030-8 stock dump (OR1K-LE, no delay slots).
 * Passed by host.c to SD-loaded ARCADE.BIN. The two ship together, so versions must match.
 */
#ifndef FIELDCAM_XYX_SVC_H
#define FIELDCAM_XYX_SVC_H

#include <stdint.h>

#define FC_XYX_SVC_MAGIC 0x46435859u /* 'FCXY' */
#define FC_XYX_SVC_VER   5u

/* Verified XYX-4M message queue event codes (fw_msg_recv & 0xFF) */
#define XYX_EV_TICK       0x0Bu /* stock game tick, variable rate */
#define XYX_EV_OK         0x1Bu /* 27: Shutter / OK */
#define XYX_EV_UP         0x1Du /* 29: Up */
#define XYX_EV_DOWN       0x1Eu /* 30: Down */
#define XYX_EV_LEFT       0x21u /* 33: Left */
#define XYX_EV_RIGHT      0x22u /* 34: Right */
#define XYX_EV_BACK       0x24u /* 36: Back / Power short tap */
#define XYX_EV_POWER_OFF  0x26u /* 38: Power hold */

/* Verified XYX-4M modes (fw_mode_request) */
#define XYX_MODE_POWEROFF 1u
#define XYX_MODE_VIDEO    2u
#define XYX_MODE_PHOTO    3u
#define XYX_MODE_PLAYBACK 4u
#define XYX_MODE_MUSIC    5u
#define XYX_MODE_MAINMENU 6u
#define XYX_MODE_GAMEMENU 7u
#define XYX_MODE_SETTINGS 8u
#define XYX_MODE_GAME     11u

/* Framebuffer geometry: 320x240 NV21 (76800 B Y + 38400 B interleaved VU) */
#define XYX_FB_W          320u
#define XYX_FB_H          240u
#define XYX_FB_Y_SIZE     76800u
#define XYX_FB_UV_SIZE    38400u
#define XYX_FB_TOTAL_SIZE 115200u

typedef struct {
    uint32_t magic;
    uint32_t version;

    /* Display (320x240 NV21 true-color YUV420) */
    uint8_t *(*get_fb)(uint32_t copy_bg);
    void     (*present)(void);
    void     (*pause_cam)(void);
    void     (*disp_en)(uint32_t enable);
    void     (*clear_screen)(uint32_t luma);

    /* Events & timing */
    uint32_t (*msg_recv)(void *queue, uint8_t *err_out);
    void    *(*msg_queue_ptr)(void);
    uint32_t (*now_ms)(void);
    void     (*sleep_ms)(uint32_t ms);
    void     (*mode_request)(uint32_t mode, uint32_t arg);

    /* Memory & cache */
    void    *(*malloc_aligned)(uint32_t size, uint32_t align);
    void     (*free_mem)(void *ptr);
    void    *(*memcpy_fn)(void *dst, const void *src, uint32_t len);
    void     (*dcache_wb)(void *addr, uint32_t len);    /* 02022f20: stock uses it on both sides of a hardware write */
    void     (*dcache_inval)(void *addr, uint32_t len); /* 02022ea4: write-back only, despite the name. Unused */
    void     (*icache_reset)(void);

    /* FAT filesystem (SD card) */
    int      (*f_open)(const char *path, int mode); /* 1=read, 3=rw, 0xB=create */
    int      (*f_read)(int fd, void *buf, uint32_t len);
    int      (*f_write)(int fd, const void *buf, uint32_t len);
    int      (*f_seek)(int fd, uint32_t offset, uint32_t whence);
    void     (*f_close)(int fd);
    uint32_t (*f_size)(int fd);

    /* Live camera sensor, real JPEG photo capture, lens flip, warm sound */
    void     (*cam_sensor_init)(void);
    void     (*cam_preview_en)(uint32_t enable);
    void     (*cam_isp_start)(void);
    void    *(*cam_get_live_frame)(void);
    void     (*cam_display_frame)(void *frame);
    void     (*cam_display_kick)(void);
    void     (*take_photo_sd)(void);
    void     (*take_photo_spi)(void);
    void     (*play_sound)(uint32_t sound_id);
    void     (*flip_lens)(void);

    /* Set after a parent unlock. Opens the five original games until power-off. */
    uint8_t  *classics_open;
} fc_xyx_svc_t;

/* Tiles in the native Games carousel. The five original games follow ours. */
enum { TILE_DEX, TILE_LAB, TILE_STUDIO, TILE_CLASSICS, TILE_COUNT = TILE_CLASSICS + 5 };

typedef void (*fc_explorer_entry_t)(const fc_xyx_svc_t *svc);

#endif /* FIELDCAM_XYX_SVC_H */
