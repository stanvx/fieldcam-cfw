#ifndef FC_BOARD_H
#define FC_BOARD_H
#include "xyx_svc.h"
#include <stdbool.h>

enum { SHOOT, VIDEO, ALBUM, SETTINGS, DEX, MUSIC, LAB, TOOLS, ARCADE, REVIEW, HOME };
enum { IDLE, PLAYING, PAUSED };
typedef struct {
    uint32_t tag;
    uint8_t *y, *vu;
    uint32_t reserved[5];
    uint16_t width, height, pad[4], stride;
} xyx_frame_t;
typedef struct {
    uint8_t battery, usb, sd, lens, menu;
    bool shutter;
} xyx_status_t;

xyx_status_t xyx_status(void);
uint32_t xyx_calendar_seconds(void);
void xyx_preview(bool enable);
xyx_frame_t *xyx_acquire(void);
void xyx_present(xyx_frame_t *frame);
void xyx_flip(void);
void xyx_click(unsigned style);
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
int xyx_tracks(char *names);
bool xyx_song(int fd, unsigned volume);
void xyx_volume(unsigned volume);
int xyx_song_state(void);
bool xyx_song_pump(void);
void xyx_song_toggle(void);
void xyx_song_stop(void);
void xyx_music_exit(void);
#endif
