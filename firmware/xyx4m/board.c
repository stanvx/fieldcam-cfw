/* XYX-4M only. Addresses are for the code prefix pinned by build_xyx4m_tier2.py. */
#include "board.h"
#include <stddef.h>
#include <string.h>

#define FW(addr, result, ...) ((result (*)(__VA_ARGS__))(0x02000000u + (addr)))
#define CALL(addr) FW(addr, void, void)()
#define SET(addr,n) FW(addr, void, int)(n)
#define RAM(type,addr) (*(volatile type *)(0x02000000u + (addr)))
#define SYS(off) RAM(uint8_t,0x75e38u + (off))
#define LIST(off) RAM(int,0x75e38u + (off))
#define SETTING(n) FW(0x585c, unsigned, int)(n)
#define CURRENT_FRAME() FW(0x1cac8,xyx_frame_t *,void)()

typedef char check_descriptor[offsetof(xyx_frame_t, stride) == 44 ? 1 : -1];

/* Stock calendar tick at 0x31788 updates seconds since 2000-01-01 at calendar + 8. */
uint32_t xyx_calendar_seconds(void) { return RAM(uint32_t,0x72ba4); }

/* Selected index (TILE_*) in the native Mode 7 Games carousel (0x02072820). */
uint8_t xyx_game_slot(void) { return RAM(uint8_t,0x72820); }

xyx_diag_t xyx_diag;
static unsigned largest_free(void) { return FW(0x345a0,unsigned,void)(); }

xyx_status_t xyx_status(void)
{
    xyx_status_t st = { SYS(1), SYS(3), SYS(5), RAM(uint8_t,0x74ff4),
                        RAM(uint32_t,0x6c74c) <= 79u && RAM(uint8_t,0x727d1)==1 };
    int level = -1;
    if (!st.usb && FW(0x2540,int,int,unsigned,int *)((int8_t)SYS(14),0x20000003u,&level) >= 0
        && (unsigned)level <= 4u) st.battery = (uint8_t)level;
    return st;
}

void xyx_present(xyx_frame_t *f)
{
    SYS(92) = 2;
    FW(0x2f8f4,void,xyx_frame_t *)(f);
    CALL(0x302fc);
}

xyx_frame_t *xyx_acquire(void)
{
    if (SYS(92)) return NULL;
    SYS(92) = 1;
    xyx_frame_t *f = CURRENT_FRAME();
    if (!f) { SYS(92) = 0; return NULL; }
    if ((uint32_t)f < 0x02000000u || (uint32_t)f > 0x023fec00u-sizeof *f || ((uint32_t)f & 3)) {
        SYS(92)=0;
        return NULL;
    }
    if (f->width != 320 || f->height != 240 || f->stride != 320 ||
        (uint32_t)f->y < 0x02085680u || (uint32_t)f->y > 0x023fec00u - XYX_FB_Y_SIZE ||
        (uint32_t)f->vu < 0x02085680u || (uint32_t)f->vu > 0x023fec00u - XYX_FB_UV_SIZE) {
        xyx_present(f);
        return NULL;
    }
    return f;
}

void xyx_preview(bool enable)
{
    if (enable) {
        SET(0x03704,1);
        CALL(0x35ec4);
        SET(0x2b9bc,1);
        CALL(0x39130);
        FW(0x402f8,void,int,int)(8,0);
        SET(0x394dc,0);
        SYS(94) = SYS(90) = SYS(10) = SYS(9) = 0;
        SET(0x42224,0);
        SET(0x03f4c,0);
        SET(0x03e98,0);
        SET(0x03adc,0);
        SYS(89) = SYS(91) = SYS(92) = 0;
        SYS(88) = 1;
    } else {
        SYS(88) = SYS(89) = SYS(91) = 0;
        xyx_frame_t *f = xyx_acquire();
        if (f) xyx_present(f);
        SET(0x2b9bc,0);
        SET(0x03704,0);
        CALL(0x40908);
        CALL(0x3f42c);
        CALL(0x39458);
        SET(0x03adc,1);
        SET(0x03e98,7); /* Preview uses mode 0. Every stock still screen needs 7. */
    }
}

/* 0x41b5c writes {register, value}. 0x41bd8 reads {register}. 0x74ff8 points at the identity record that matched. */
static void sensor_put(unsigned reg, unsigned value)
{
    uint8_t pair[2] = { (uint8_t)reg, (uint8_t)value };
    FW(0x41b5c,void,uint8_t *)(pair);
}

int xyx_sensor_id(void)
{
    uint32_t record = RAM(uint32_t,0x74ff8);
    if (record < 0x02000000u || record > 0x023fec00u) return -1;
    return *(volatile uint8_t *)(record + 64);
}

int xyx_sensor_read(unsigned reg)
{
    uint8_t name[2] = { (uint8_t)reg, 0 };
    sensor_put(0xfe,reg >> 8);
    int value = FW(0x41bd8,int,uint8_t *)(name) & 0xff;
    sensor_put(0xfe,0);
    return value;
}

void xyx_sensor_write(unsigned reg, unsigned value)
{
    sensor_put(0xfe,reg >> 8);
    sensor_put(reg,value);
    sensor_put(0xfe,0);
}

/* 0x35078 maps a photo's quality through the 11 steps at 0x5d5a8. xyx_photo always lands on the last. */
void xyx_jpeg_step(unsigned step) { RAM(uint8_t,0x5d5b2) = (uint8_t)(step & 15); }

void xyx_flip(void) { CALL(0x42558); }
void xyx_click(unsigned style) { if (style != 1) SET(0x05cb8,style == 0 ? 43 : 44); }

/* Mirror 02007370, passing dimensions to the encoder instead of reading option 26.
   The stock wrapper discards the success flag before it returns. */
bool xyx_photo(const fc_xyx_svc_t *s, unsigned w, unsigned h, char path[20])
{
    xyx_diag = (xyx_diag_t){1,LIST(56),0,0,largest_free()};
    if (SYS(5) != 4 || LIST(56) < 0 || LIST(56) > 4) return false;
    SET(0x33cb4,RAM(int8_t,0x767d5));
    RAM(int8_t,0x767d5) = FW(0x33dcc,int,void)();
    int effect = FW(0x403c8,int,void)();
    const char *name = NULL;
    int fd = FW(0x07268,int,int,const char **)(0,&name);
    bool ok = false;
    xyx_diag.step = 2;
    xyx_diag.fd = fd;
    if (fd >= 0) {
        xyx_diag.step = 3;
        if (name && !strncmp(name,"PHOTO/",6) && strlen(name) < 20) {
            memcpy(path,name,strlen(name)+1);
            int rc = FW(0x40920,int,int,unsigned,unsigned,int,int,int)(fd,w,h,3,0,effect != 0);
            uint32_t size = s->f_size(fd);
            ok = rc >= 0 && size > 0;
            xyx_diag.step = ok ? 0 : 4;
            xyx_diag.rc = rc;
            xyx_diag.size = size;
            if (ok) FW(0x0bcb0,void,int,unsigned)(-1,size);
        }
        s->f_close(fd);
        if (ok) {
            FW(0x0172c,int,int,const char *,const char *)(LIST(56),"PHOTO/",path+6);
            CALL(0x31fa0);
        }
    }
    CALL(0x3268c);
    return ok;
}

int xyx_count(void)
{
    return LIST(60) >= 0 && LIST(60) <= 4 ? FW(0x0086c,int,int)(LIST(60)) : 0;
}

const char *xyx_item(int index, int *type)
{
    return FW(0x0214c,const char *,int,int,int *)(LIST(60),index,type);
}

bool xyx_decode(int fd, uint8_t *fb)
{
    struct {
        uint8_t pad, wait; uint16_t zero; uint8_t *y, *vu;
        uint32_t source; int fd; uint16_t w,h;
    } job = {0,1,0,fb,fb+76800,0,fd,320,240};
    xyx_diag = (xyx_diag_t){0,fd,0,FW(0x54808,unsigned,int)(fd),largest_free()};
    xyx_diag.rc = FW(0x40540,int,void *)(&job);
    if (xyx_diag.rc < 0) xyx_diag.step = 5;
    return xyx_diag.rc >= 0;
}

/* Never recycle an old clip. The stock loop recorder can reclaim previous files. */
static const fc_xyx_svc_t *video_io;
static char clip[20];
static int clip_fd;
static bool finalized;
static void *video_padding;
#define PADDING (*(void *volatile *)0x02074f1cu)
static int video_file(int stream, int event, int *fds)
{
    const fc_xyx_svc_t *s = video_io;
    if (!s || stream != 0 || !fds) return -1;
    if (event == 25 && clip_fd < 0) {
        int space = FW(0x0b80c,int,void)();
        if (space < 4096 || LIST(60) < 0 || LIST(60) > 4) return -1;
        const char *name = FW(0x01db4,const char *,int,const char *,const char *)(LIST(60),".AVI","VIDEO/");
        if (!name || strncmp(name,"VIDEO/",6) || strlen(name) >= sizeof clip) return -1;
        memcpy(clip,name,strlen(name)+1);
        clip_fd = s->f_open(clip,7);
        if (clip_fd < 0) return -1;
        fds[0] = fds[1] = clip_fd;
        return space > 1048576 ? 1073741824 : (space - 1024) * 1024;
    }
    if ((event == 26 || event == 0) && clip_fd >= 0 && *fds == clip_fd) {
        unsigned size = s->f_size(clip_fd);
        s->f_close(clip_fd);
        clip_fd = -1;
        if (event == 26 && size > 12 && SYS(5) == 4) {
            FW(0x0bcb0,void,int,unsigned)(-1,size);
            FW(0x0172c,int,int,const char *,const char *)(LIST(60),"VIDEO/",clip+6);
            finalized = true;
        }
        return 0;
    }
    return -1;
}

bool xyx_record(const fc_xyx_svc_t *s)
{
    struct {
        uint8_t fps, pad, audio, stamp, loop, quality, pad2, active, single, pad3[3];
        uint32_t seconds; uint16_t width,height;
        int (*file)(int,int,int *); uint32_t flags;
    } cfg = {30,0,SETTING(23),0,0,10,0,1,1,{0},600,640,480,video_file,0};
    if (SYS(5) != 4 || video_io) return false;
    /* 0203fd84 writes the AVI JUNK chunk through the stock 32 KiB work buffer. */
    if (!PADDING) {
        video_padding = s->malloc_aligned(32768,64);
        if (!video_padding) return false;
        PADDING = video_padding;
    }
    video_io = s;
    clip_fd = -1;
    finalized = false;
    if (FW(0x3f2c0,int,void *)(&cfg) == 0 && FW(0x0bfc8,int,void)() == 0 &&
        FW(0x3fb7c,int,void)() == 1) return true;
    xyx_finish();
    return false;
}

bool xyx_recording(void)
{
    CALL(0x3fbe0);
    return FW(0x3fb7c,int,void)() == 1;
}

bool xyx_finish(void)
{
    if (!video_io) return false;
    bool stopped = FW(0x3fb7c,int,void)() != 1 || FW(0x0c058,int,void)() == 0;
    if (clip_fd >= 0) video_io->f_close(clip_fd);
    RAM(uint32_t,0x767d4 + 84) = 0;
    if (video_padding) {
        PADDING = NULL;
        video_io->free_mem(video_padding);
        video_padding = NULL;
    }
    int fd = stopped && finalized ? video_io->f_open(clip,1) : -1;
    uint8_t head[12];
    bool ok = fd >= 0 && video_io->f_read(fd,head,12) == 12 && video_io->f_size(fd)>32768 &&
              !strncmp((char *)head,"RIFF",4) && !strncmp((char *)head+8,"AVI ",4);
    if (fd >= 0) video_io->f_close(fd);
    video_io = NULL;
    return ok;
}

bool xyx_movie(int fd)
{
    struct { uint16_t opacity, start, w, h, x, y, source, pad; int fd; }
        job = {255,1,320,240,0,0,0,0,fd};
    if (FW(0x3dd20,int,void)() != 0) return false;
    SET(0x548f0,fd);
    if (FW(0x3eb04,int,void *)(&job) >= 0) return true;
    CALL(0x3e0d4);
    return false;
}
int xyx_movie_state(void) { CALL(0x3e328); return FW(0x3e258,int,void)(); }
void xyx_movie_toggle(void)
{
    if (FW(0x3e258,int,void)() == PLAYING) CALL(0x3e1a8);
    else CALL(0x3e210);
}
void xyx_movie_stop(void) { CALL(0x3e0d4); }

