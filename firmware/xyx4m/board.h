#ifndef FC_BOARD_H
#define FC_BOARD_H
#include "xyx_svc.h"
#include <stdbool.h>

enum { SHOOT, VIDEO, ALBUM, SETTINGS, DEX, LAB, TOOLS, REVIEW };
enum { IDLE, PLAYING, PAUSED };
typedef struct {
    uint32_t tag;
    uint8_t *y, *vu;
    uint32_t reserved[5];
    uint16_t width, height, pad[4], stride;
} xyx_frame_t;
typedef struct {
    uint8_t battery, usb, sd, lens;
    bool shutter;
} xyx_status_t;

/* What the last photo or decode call saw. The app writes it to EXPLORER/LOG.TXT. */
typedef struct { int step, fd, rc; unsigned size, free; } xyx_diag_t;
extern xyx_diag_t xyx_diag;
xyx_status_t xyx_status(void);
uint8_t xyx_game_slot(void);
uint32_t xyx_calendar_seconds(void);
void xyx_preview(bool enable);
xyx_frame_t *xyx_acquire(void);
void xyx_present(xyx_frame_t *frame);
void xyx_flip(void);
void xyx_click(unsigned style);
/* Sensor registers, addressed as page << 8 | register. Stock reloads its own table at power-on and on every lens flip. */
enum { SENSOR_GC0310 = 0xa3 };
int xyx_sensor_id(void);
int xyx_sensor_read(unsigned reg);
void xyx_sensor_write(unsigned reg, unsigned value);
/* The encoder's 4-bit quality step for xyx_photo. */
enum { JPEG_STOCK = 3 };
void xyx_jpeg_step(unsigned step);
bool xyx_photo(const fc_xyx_svc_t *s, unsigned width, unsigned height, char path[20]);
int xyx_count(void);
const char *xyx_item(int index, int *type);
bool xyx_decode(int fd, uint8_t *fb);
bool xyx_record(const fc_xyx_svc_t *s);
bool xyx_recording(void);
bool xyx_finish(void);
bool xyx_movie(int fd);
int xyx_movie_state(void);
void xyx_movie_toggle(void);
void xyx_movie_stop(void);
#endif
