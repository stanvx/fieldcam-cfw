/* Exercise the actual SD application, substituting only the board and service calls. */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../firmware/xyx4m/explorer_app.c"

static app_t app;
static xyx_status_t hw={4,0,4,0,false};
static uint8_t pixels[XYX_FB_TOTAL_SIZE];
static xyx_frame_t frame={.y=pixels,.vu=pixels+XYX_FB_Y_SIZE};
static bool preview, acquired, fail_write, malformed, no_frame;
static unsigned reads, decodes;
static unsigned serial, movie, clips, width, sound;
static yuv_t scene={108,131,122};
static FILE *files[10];
static char **samples;
static unsigned sample_count;
static int open_file(const char *name,int mode)
{
    assert(!acquired);
    reads++;
    assert(mode==1 || !strncmp(name,"EXPLORER/",9));
    if (mode!=1 && fail_write && !strcmp(name,"EXPLORER/DEX.BIN")) return -1;
    for (int i=0;i<10;i++) if (!files[i]) {
        files[i]=fopen(name,mode==1?"rb":"wb");
        return files[i]?i:-1;
    }
    abort();
}
static void close_file(int fd) { assert(!fclose(files[fd])); files[fd]=NULL; }
static uint32_t file_size(int fd)
{
    long p=ftell(files[fd]);
    fseek(files[fd],0,SEEK_END);
    long n=ftell(files[fd]);
    fseek(files[fd],p,SEEK_SET);
    return n;
}
/* The card controller moves whole sectors straight to this address, so it needs a 16-byte cache line. */
static void sector_aligned(const void *p,uint32_t n) { assert(n<512 || !((uintptr_t)p&15)); }
static int read_data(int fd,void *p,uint32_t n) { sector_aligned(p,n); return (int)fread(p,1,n,files[fd]); }
static int write_data(int fd,const void *p,uint32_t n) { sector_aligned(p,n); return (int)fwrite(p,1,n,files[fd]); }
static int seek_file(int fd,uint32_t off,uint32_t whence) { return fseek(files[fd],off,whence); }
static void cache(void *p,uint32_t length) { assert(p && length<=sizeof pixels); }
static void nothing(void) {}
static void *alloc_mem(uint32_t n,uint32_t align) {
    void *p=NULL;
    assert(align==64 && !posix_memalign(&p,align,n));
    return p;
}
static uint8_t classics_open;
static uint8_t *fb(uint32_t copy) { assert(!preview && !copy); return pixels; }
static const fc_xyx_svc_t service={
    .magic=FC_XYX_SVC_MAGIC,.version=FC_XYX_SVC_VER,.f_open=open_file,.f_close=close_file,
    .f_size=file_size,.f_read=read_data,.f_write=write_data,.f_seek=seek_file,
    .dcache_wb=cache,.dcache_inval=cache,.malloc_aligned=alloc_mem,
    .free_mem=free,.get_fb=fb,.present=nothing,.classics_open=&classics_open
};
static uint32_t calendar;
static uint8_t game_slot;
uint32_t xyx_calendar_seconds(void) { return calendar; }
uint8_t xyx_game_slot(void) { return game_slot; }
xyx_status_t xyx_status(void) { return hw; }
void xyx_preview(bool on) { assert(preview!=on); preview=on; }
xyx_frame_t *xyx_acquire(void)
{
    assert(preview && !acquired);
    if (no_frame) return NULL;
    acquired=true;
    nv21_fill_rect(frame.y,frame.vu,0,0,320,240,scene);
    return &frame;
}
void xyx_present(xyx_frame_t *f) { assert(acquired && f==&frame); acquired=false; }
void xyx_click(unsigned profile) { sound=profile; }
static uint8_t sensor[512], sensor_id=SENSOR_GC0310;
static unsigned sensor_writes, shots;
static int shot[16][2];
void xyx_flip(void) { hw.lens^=1; if (sensor[0x95]) sensor[0x95]=0x65; } /* Reloads the factory table */
static void stock_registers(void)
{
    sensor[0x95]=0x65;
    for (unsigned reg=0x127;reg<0x12f;reg+=2) { sensor[reg]=2; sensor[reg+1]=0x58; }
}
int xyx_sensor_id(void) { return sensor_id; }
int xyx_sensor_read(unsigned reg) { assert(!acquired && reg<512); return sensor[reg]; }
void xyx_sensor_write(unsigned reg,unsigned value) { assert(!acquired && reg<512); sensor[reg]=(uint8_t)value; sensor_writes++; }
bool xyx_photo(const fc_xyx_svc_t *s,unsigned w,unsigned h,char path[20])
{
    assert(!acquired && s==io && preview);
    width=w;
    for (unsigned reg=0x129;reg<0x12f;reg++) assert(sensor[reg]==sensor[reg-2]);
    shot[shots%16][0]=sensor[0x95]; shot[shots++%16][1]=sensor[0x127]<<8|sensor[0x128];
    assert((w==640 && h==480) || (w==1280 && h==960));
    snprintf(path,20,"PHOTO/PHO%05u.JPG",++serial%100000);
    FILE *out=fopen(path,"wb");
    assert(out);
    bool board_sample=!malformed && w==640 && sample_count;
    FILE *source=fopen(board_sample?samples[(serial-1)%sample_count]:
                       malformed?"wrong.jpg":w==640?"native.jpg":"enlarged.jpg","rb");
    assert(source);
    int ch;
    while ((ch=fgetc(source))!=EOF) assert(fputc(ch,out)==ch);
    fclose(source);
    if (!board_sample) for (int i=0;i<4096;i++) assert(fputc(0,out)==0);
    fclose(out);
    return true;
}
int xyx_count(void) { return 2; }
const char *xyx_item(int idx,int *type)
{
    assert(idx==1 || idx==2);
    *type=idx==2?4:3;
    return idx==2?"PHOTO/PHO00001.JPG":"VIDEO/MOV00000.AVI";
}
xyx_diag_t xyx_diag;
bool xyx_decode(int fd,uint8_t *data) { assert(files[fd]); decodes++; memset(data,128,sizeof pixels); return true; }
bool xyx_record(const fc_xyx_svc_t *s) { assert(s==io); clips++; return true; }
bool xyx_recording(void) { return clips!=0; }
bool xyx_finish(void) { assert(clips==1); clips--; return true; }
static int movie_fd;
bool xyx_movie(int fd) { movie_fd=fd; movie=PLAYING; return true; }
int xyx_movie_state(void) { return movie; }
void xyx_movie_toggle(void) { movie=movie==PLAYING?PAUSED:PLAYING; }
void xyx_movie_stop(void) { movie=IDLE; close_file(movie_fd); }

static void snapshot(const char *name)
{
    FILE *out=fopen(name,"wb");
    assert(out && fwrite(pixels,1,sizeof pixels,out)==sizeof pixels);
    fclose(out);
}
static void press(unsigned key) { step(key,a->now+60); }
static void wait_ms(unsigned amt) { step(0,a->now+amt); }
static void ok(void) { press(XYX_EV_OK); }
static void back(void) { press(XYX_EV_BACK); }
static void snap(void) { ok(); wait_ms(170); wait_ms(10); }
static void open_tile(unsigned entry)
{
    if (preview) xyx_preview(false); /* Power cycle */
    memset(&app,0,sizeof app);
    io=&service;
    a=&app;
    a->screen=SETTINGS;
    a->entry=entry;
    a->hw=hw;
    load();
    fc_sleep_timer_init(&a->sleep,0);
    enter(entry);
    wait_ms(60);
}
static void init(void) { open_tile(DEX); }
static uint32_t ticks;
static int events;
static unsigned expected_screen;
static uint32_t clock_ms(void) { return ticks; }
static void sleep_for(uint32_t ms) { ticks+=ms; }
static void display(uint32_t enable) { assert(enable==1); }
static void *queue(void) { return &events; }
static uint32_t recv_msg(void *q,uint8_t *err)
{
    assert(q==&events && a->screen==expected_screen);
    *err=0;
    return ++events==2 ? XYX_EV_POWER_OFF : XYX_EV_TICK;
}
static void power_off(uint32_t mode,uint32_t arg) { assert(mode==1 && !arg); }
static void test_launch(void)
{
    fc_xyx_svc_t svc=service;
    svc.msg_queue_ptr=queue;
    svc.msg_recv=recv_msg;
    svc.now_ms=clock_ms;
    svc.sleep_ms=sleep_for;
    svc.pause_cam=nothing;
    svc.disp_en=display;
    svc.mode_request=power_off;
    static const unsigned expected[]={DEX,LAB,SHOOT,SETTINGS,SETTINGS,SETTINGS,SETTINGS,SETTINGS};
    for (game_slot=0;game_slot<TILE_COUNT;game_slot++) {
        events=0;
        expected_screen=expected[game_slot];
        fc_app_main(&svc);
        assert(!a && !preview && events==2);
    }
    game_slot=0;
    svc.version--;
    events=0;
    fc_app_main(&svc);
    assert(!events);
    fieldcam_state_t old;
    fc_state_init_default(&old);
    old.photo_res=FC_RES_UPSCALE_5M;
    old.dex_caught_bits[0]=4;
    fc_state_seal(&old);
    FILE *legacy=fopen("STATE.BIN","wb");
    assert(legacy && fwrite(&old,1,sizeof old,legacy)==sizeof old);
    fclose(legacy);
    init();
    assert(fc_state_validate(&a->st) && a->st.photo_res==FC_RES_CLEAN_2X && !strcmp(a->st.owner_name,"SAM"));
    assert(fc_state_is_dex_caught(&a->st,4) && !fc_state_is_dex_caught(&a->st,2));
    assert(!remove("STATE.BIN"));
    fc_state_init_default(&old);
    uint8_t *digits=(uint8_t *)&old+offsetof(fieldcam_state_t,photo_ref);
    for (int i=0;i<87;i++) memcpy(digits+5*i,i?"99999":"00000",5);
    fc_state_seal(&old);
    legacy=fopen("EXPLORER/STATE.BAK","wb");
    assert(legacy && fwrite(&old,1,sizeof old,legacy)==sizeof old);
    fclose(legacy);
    init();
    assert(a->st.photo_ref[0][0]==1 && !a->st.week && !a->st.week_stars);
    for (int i=1;i<87;i++) assert(!memcmp(a->st.photo_ref[i],"\xa0\x86\x01",3));
    assert(!a->st.photo_ref[87][0] && !remove("EXPLORER/STATE.BAK"));
    init();
    assert(a->st.game_policy==FC_GAMES_OPEN);
    puts("PASS  Each Games tile opens its own screen, original games start unlocked");
}

static void test_shoot(void)
{
    calendar=851126400u;
    init();
    assert(!strcmp(a->st.owner_name,"SAM") && !a->st.photo_res);
    assert(weekly()); snapshot("first-week.nv21");
    unsigned initial=reads;
    press(XYX_EV_RIGHT); press(XYX_EV_LEFT);
    assert(reads==initial);
    back(); assert(a->quit);
    calendar=0;
    open_tile(SHOOT);
    assert(a->screen==SHOOT && !a->hunt && pixels[36*320+12]==scene.y);
    snapshot("shoot.nv21");
    snap();
    assert(jpeg_check("truncated.jpg",640,480));
    assert(jpeg_check("missing-eoi.jpg",640,480));
    assert(jpeg_check("unaligned.jpg",640,480));
    assert(!jpeg_check("sector.jpg",640,480));
    assert(!jpeg_check("boundary.jpg",640,480));
    for (unsigned i=0;i<sample_count;i++) assert(!jpeg_check(samples[i],640,480));
    if (sample_count) printf("PASS  %u camera JPEGs accepted with their original sector tails\n",sample_count);
    assert(serial==1 && width==640 && !fc_state_dex_caught_count(&a->st));
    press(XYX_EV_LEFT); assert(hw.lens);
    press(XYX_EV_RIGHT);
    assert(a->screen==TOOLS);
    snapshot("tools.nv21");
    for (int i=0;i<6;i++) {
        press(XYX_EV_RIGHT); back();
        assert(a->st.creative_look==(i+1)%6);
        if (i<5) assert(pixels[76800+16000]!=scene.v || pixels[76800+16001]!=scene.u);
        press(XYX_EV_RIGHT);
    }
    press(XYX_EV_DOWN);
    for (int i=0;i<6;i++) {
        press(XYX_EV_RIGHT); back();
        assert(a->frame_ready==(i<5));
        if (i<5) {
            unsigned count=0;
            for (int j=32*320;j<76800;j++) count+=pixels[j]!=scene.y;
            assert(count>100 && count<55000);
        }
        if (i==2) snapshot("frame.nv21");
        press(XYX_EV_RIGHT);
    }
    press(XYX_EV_DOWN); ok(); ok();
    assert(a->timer.seconds_left==3);
    wait_ms(1000); assert(a->timer.seconds_left==2);
    wait_ms(1000); assert(a->timer.seconds_left==1);
    back(); wait_ms(1600); assert(serial==1);
    ok(); wait_ms(3000); wait_ms(180); assert(serial==2);
    press(XYX_EV_RIGHT); press(XYX_EV_DOWN); ok();
    assert(a->stop && !a->selfie);
    snap();
    assert(a->motion.frame_count==1);
    scene.y=188;
    wait_ms(30);
    assert(pixels[32000]==168);
    press(XYX_EV_UP); assert(pixels[32000]==188);
    press(XYX_EV_LEFT); assert(!a->motion.frame_count);
    back();
    puts("PASS  Shoot, lens, six looks, five frames, timer, motion and clean preview");
}
static void start_photo_test(void)
{
    open_tile(SHOOT); press(XYX_EV_RIGHT); press(XYX_EV_UP); press(XYX_EV_UP);
    shots=sensor_writes=0;
    ok(); assert(a->testing && a->screen==SHOOT);
}
static void test_photo_test(void)
{
    static const int want[][2]={{0x65,600},{0x43,600},{0x65,600},{0x43,600},{0x65,360},{0x65,240},{0x43,360},{0x65,600}};
    uint8_t before[512], normal[512];
    stock_registers(); memcpy(before,sensor,sizeof before);
    memcpy(normal,before,sizeof normal); normal[0x95]=0x43;
    fieldcam_state_t saved;
    start_photo_test(); saved=a->st;
    wait_ms(TRIAL_SETTLE_MS-100); assert(!shots); snapshot("test.nv21");
    for (int i=0;i<20;i++) wait_ms(TRIAL_SETTLE_MS);
    assert(!a->testing && shots==8 && !memcmp(shot,want,sizeof want) && !strcmp(a->toast?a->toast:"TEST DONE","TEST DONE"));
    assert(width==1280 && !memcmp(normal,sensor,sizeof normal));
    assert(!memcmp(&saved,&a->st,sizeof saved)); /* Test shots earn nothing. */
    assert(strstr(a->log,"SENSOR 163 101 2 88 2 88 "));

    start_photo_test(); wait_ms(TRIAL_SETTLE_MS); wait_ms(100);
    assert(sensor[0x95]==0x43); ok(); assert(a->testing);
    back(); assert(!a->testing && a->screen==SHOOT);
    wait_ms(500); assert(!memcmp(normal,sensor,sizeof normal));
    start_photo_test(); wait_ms(TRIAL_SETTLE_MS); leave(); xyx_preview(true);
    assert(!a->testing && !memcmp(before,sensor,sizeof before));

    /* Another sensor, or unexpected values: read only. */
    for (int other=0;other<2;other++) {
        if (other) { sensor_id=SENSOR_GC0310; sensor[0x95]=1; } else sensor_id=0xb3;
        start_photo_test();
        for (int i=0;i<20;i++) wait_ms(TRIAL_SETTLE_MS);
        assert(!a->testing && shots==3 && !sensor_writes);
    }
    stock_registers();
    back(); leave();
    puts("PASS  Photo test shoots each setting, restores stock and never writes to an unknown sensor");
}
static void test_soft_edge(void)
{
    stock_registers();
    open_tile(SHOOT); assert(sensor[0x95]==0x43);
    shots=0; snap(); assert(shots==1 && shot[0][0]==0x43 && shot[0][1]==600);
    press(XYX_EV_LEFT); assert(sensor[0x95]==0x65); /* Lens flip */
    snap(); assert(shots==2 && shot[1][0]==0x43);
    press(XYX_EV_LEFT); wait_ms(500); assert(sensor[0x95]==0x43);
    leave(); xyx_preview(true); assert(sensor[0x95]==0x65);

    sensor_writes=0; sensor_id=0xb3; open_tile(SHOOT); wait_ms(500);
    sensor_id=SENSOR_GC0310; sensor[0x95]=1; open_tile(SHOOT); wait_ms(500);
    assert(!sensor_writes);
    stock_registers(); leave(); xyx_preview(true);
    puts("PASS  App photos use the softer edge after a lens flip, and leaving restores the factory value");
}
static void test_dex(void)
{
    /* Still holding OK from the carousel must not open the first clue. */
    hw.shutter=true;
    init(); a->ok_down=true; a->last_ok=a->now;
    for (int i=0;i<8;i++) { wait_ms(140); ok(); assert(a->screen==DEX && !a->hunt); }
    hw.shutter=false; wait_ms(500);
    assert(a->screen==DEX);
    assert(!a->week && quests.count==28 && !strcmp(clue(0)->word,"LEAF"));
    snapshot("dex.nv21");
    press(XYX_EV_LEFT); press(XYX_EV_DOWN); ok();
    assert(a->browsing);
    for (unsigned i=0;i<28;i++) {
        assert(a->pack==i);
        for (int j=0;j<5;j++) assert(a->card[j][0]);
        press(XYX_EV_RIGHT);
    }
    press(XYX_EV_DOWN); assert(a->pack==6);
    press(XYX_EV_UP); assert(!a->pack);
    ok(); ok();
    assert(a->hunt && a->screen==SHOOT && pixels[36*320+12]==COL_GOLD.y);
    press(XYX_EV_RIGHT); assert(a->peek); snapshot("peek.nv21");
    wait_ms(1999); assert(a->peek); wait_ms(1); assert(!a->peek);
    press(XYX_EV_LEFT); assert(pixels[36*320+12]==scene.y);
    press(XYX_EV_LEFT); press(XYX_EV_UP); assert(a->target==4);
    press(XYX_EV_DOWN);
    hw.sd=0; snap(); assert(!caught(0));
    hw.sd=4; malformed=true; snap(); assert(!caught(0));
    malformed=false; fail_write=true; snap(); assert(!caught(0));
    fail_write=false; snap();
    assert(caught(0) && !strcmp(a->toast,"NEW FIND") && pixels[14*320+223]==COL_GOLD.y);
    snapshot("found.nv21");
    uint8_t ref[3]; memcpy(ref,photo_ref(),3);
    wait_ms(1490); assert(!a->toast);
    fail_write=true; snap(); assert(!memcmp(ref,photo_ref(),3)); fail_write=false;
    snap();
    assert(!strcmp(a->toast,"UPDATED") && memcmp(ref,photo_ref(),3));
    assert(fc_state_dex_caught_count(&a->st)==1);
    for (int i=1;i<5;i++) { press(XYX_EV_DOWN); snap(); assert(caught(i)); }
    assert(fc_state_dex_caught_count(&a->st)==5);
    back(); assert(a->screen==DEX && a->focus==4);
    ok(); assert(a->screen==REVIEW && a->media_ok); ok(); assert(a->hunt);
    back(); assert(!a->hunt || a->screen==DEX); back(); assert(a->quit);
    assert(!rename("EXPLORER/QUESTS.BIN","EXPLORER/OLD.BIN"));
    init(); assert(a->screen==DEX && caught(4)); back();
    FILE *bad=fopen("EXPLORER/QUESTS.BIN","wb");
    assert(bad && fputc(0,bad)==0 && !fclose(bad));
    init(); assert(a->screen==DEX && caught(4)); back();
    assert(!remove("EXPLORER/QUESTS.BIN"));
    assert(!rename("EXPLORER/OLD.BIN","EXPLORER/QUESTS.BIN"));
    open_tile(SHOOT);
    assert(!a->hunt);
    no_frame=true; wait_ms(2100); assert(a->quit); leave(); assert(!preview); no_frame=false;
    init(); assert(caught(4));
    a->card[4][0]=0;
    a->target=4; a->hunt=true; enter(SHOOT); press(XYX_EV_RIGHT);
    assert(pixels[94*320+96]==COL_CREAM.y);
    back(); back();
    puts("PASS  120 pictures and four classic packs, Peek, five stars, retake, rollback, recovery, absent card and camera timeout");
}
static void test_week(void)
{
    const uint32_t monday=851126400u; /* 2026-12-21, local */
    calendar=monday;
    init();
    assert(weekly() && a->week==1408 && !strcmp(clue(0)->word,"SWING"));
    snapshot("week.nv21");
    bool seen[FC_PHOTO_LINKS+1]={false};
    for (unsigned week=0;week<24;week++) {
        make_week(1408+week);
        unsigned easy=0;
        for (int j=0;j<5;j++) {
            for (unsigned k=0;k<DEX_PAGES;k++) if (quests.pack[k].clue[j].id==clue(j)->id) {
                const char *name=quests.pack[k].name;
                easy+=!strncmp(name,"BACKYARD",8) || !strncmp(name,"INDOOR",6) ||
                      !strncmp(name,"KITCHEN",7) || !strncmp(name,"LIVING",6) ||
                      !strncmp(name,"TOYS",4) || !strncmp(name,"SHAPES",6);
            }
            assert(!seen[clue(j)->id]);
            seen[clue(j)->id]=true;
        }
        assert(easy>=2);
    }
    make_week(1408);
    for (int i=0;i<24;i++) for (int j=0;j<5;j++)
        assert(seen[quests.pack[i].clue[j].id]);
    press(XYX_EV_LEFT); press(XYX_EV_DOWN); ok();
    assert(a->browsing && !a->pack);
    press(XYX_EV_LEFT); assert(weekly());
    press(XYX_EV_RIGHT); back(); assert(weekly() && !a->browsing);
    ok(); press(XYX_EV_UP); press(XYX_EV_UP); press(XYX_EV_LEFT);
    assert(a->browsing && a->pack==16);
    snapshot("choose.nv21");
    ok(); ok(); snap(); /* SWING through the free browser also counts this week. */
    assert(caught(0) && a->st.week_stars==1);
    back(); back(); assert(weekly() && caught(0)); back(); init();
    assert(weekly() && caught(0));
    ok(); assert(a->screen==REVIEW && a->media_ok);
    ok(); press(XYX_EV_DOWN);
    assert(!strcmp(clue(1)->word,"DIGGER") && clue(1)->id==121);
    fail_write=true; snap(); fail_write=false; assert(!caught(1));
    for (int j=1;j<5;j++) {
        snap(); assert(caught(j));
        if (j<4) press(XYX_EV_DOWN);
    }
    assert(!strcmp(a->toast,"5 STARS!") && a->st.week_stars==31);
    back(); snapshot("complete.nv21");
    unsigned before=decodes;
    for (unsigned i=0;i<5;i++) {
        wait_ms(100);
        assert(a->cache.thumbs[i][0] && decodes==before+i+1);
    }
    wait_ms(100);
    assert(decodes==before+5 && pixels[54*320+52]==128);
    back();
    calendar=monday+604799;
    init(); assert(weekly() && caught(1));
    press(XYX_EV_RIGHT); ok();
    assert(a->screen==REVIEW && a->media_ok);
    back();
    calendar++;
    wait_ms(501);
    assert(a->week==1409 && weekly() && !strcmp(clue(0)->word,"SPIRAL"));
    assert(fc_state_is_dex_caught(&a->st,121));
    for (int i=0;i<5;i++) assert(!caught(i));
    calendar=852076800; wait_ms(501); assert(a->week==1409); /* Jan 1 */
    calendar=monday+24*604800; wait_ms(501);
    assert(!caught(0) && !strcmp(clue(0)->word,"SWING"));
    ok(); snap(); assert(caught(0) && a->st.week_stars==1);
    back(); back();
    FILE *bad=fopen("EXPLORER/DEX.BIN","wb");
    assert(bad && fputc(0,bad)==0 && !fclose(bad));
    init(); assert(a->st.week==1408 && a->st.week_stars==31);
    calendar=762480000; enter(DEX); assert(a->week==1261); /* leap day */
    calendar=0; wait_ms(501); assert(!weekly() && !a->week);
    back();
    puts("PASS  24 weeks, 120 unique picks, free choice, retake, backup, leap day and Monday rollover");
}

static void test_full_collection(void)
{
    init();
    a->focus=5; ok();
    for (unsigned n=a->pack;n>0;n--) press(XYX_EV_LEFT);
    ok();
    for (unsigned page=0;page<DEX_PAGES;page++) {
        assert(a->pack==page);
        for (unsigned i=0;i<5;i++) {
            a->focus=i; ok();
            if (a->screen==REVIEW) ok();
            assert(a->screen==SHOOT && a->hunt);
            snap(); assert(caught(i));
            back();
        }
        if (page+1<DEX_PAGES) { a->focus=5; ok(); press(XYX_EV_RIGHT); ok(); }
    }
    assert(fc_state_dex_caught_count(&a->st)==120);
    snapshot("full.nv21");
    back(); init();
    assert(a->pack==23 && !strcmp(clue(3)->word,"ZIGZAG"));
    unsigned first=serial-119;
    for (int page=23;page>=0;page--) {
        for (unsigned i=0;i<5;i++) {
            a->focus=i; ok();
            char expected[20];
            snprintf(expected,sizeof expected,"PHOTO/PHO%05u.JPG",(first+page*5+i)%100000);
            assert(a->screen==REVIEW && a->media_ok && !strcmp(a->path,expected));
            back();
        }
        a->focus=5; ok(); press(XYX_EV_LEFT); ok();
    }
    back();
    puts("PASS  All 120 photos saved, linked and reopened after restart");
}

static void test_media(void)
{
    open_tile(SHOOT); press(XYX_EV_UP); assert(a->screen==ALBUM);
    assert(a->media_ok && heart_offset()<0);
    ok(); assert(heart_offset()==0);
    snapshot("album.nv21");
    back(); enter(ALBUM); draw(); assert(heart_offset()==0);
    ok(); assert(heart_offset()<0); ok();
    press(XYX_EV_LEFT); assert(a->media_type!=4);
    press(XYX_EV_UP); assert(heart_offset()>=0);
    ok(); assert(movie==PLAYING); ok(); assert(movie==PAUSED); ok(); back(); assert(!movie);
    back(); assert(a->screen==SHOOT); press(XYX_EV_DOWN); assert(a->screen==VIDEO);
    wait_ms(60); ok(); assert(a->recording && clips==1);
    wait_ms(500); snapshot("record.nv21"); back(); assert(!clips && !a->recording);
    back(); assert(a->screen==SHOOT); back(); assert(a->quit); leave();
    puts("PASS  Mixed Album, persistent favourite add/remove, movie controls, record stop");
}
static void test_parent(void)
{
    open_tile(SHOOT); press(XYX_EV_RIGHT); press(XYX_EV_UP); snapshot("tools.nv21");
    ok(); assert(a->screen==SETTINGS && !a->unlocked);
    wait_ms(60); snapshot("locked.nv21");
    hw.shutter=true; ok();
    wait_ms(2999); assert(!a->unlocked);
    hw.shutter=false; wait_ms(60); assert(!a->gate.holding);
    hw.shutter=true; wait_ms(60); wait_ms(3000); assert(a->unlocked);
    hw.shutter=false; wait_ms(60);
    press(XYX_EV_DOWN); ok(); assert(a->st.photo_res==1);
    snapshot("settings.nv21");
    press(XYX_EV_DOWN); ok(); assert(a->st.sound_profile==FC_SOUND_SILENT);
    press(XYX_EV_DOWN); assert(a->st.game_policy==FC_GAMES_OPEN);
    ok(); assert(a->st.game_policy==FC_GAMES_HIDDEN_HOLD);
    back(); assert(a->screen==TOOLS && !a->unlocked && !a->dirty);
    back(); wait_ms(60); snap(); assert(width==1280 && sound==FC_SOUND_SILENT);
    /* A locked game asks for the hold, then opens the games until power-off. */
    open_tile(SETTINGS);
    assert(a->st.game_policy==FC_GAMES_HIDDEN_HOLD && !classics_open);
    back(); assert(a->quit && !classics_open);
    open_tile(SETTINGS);
    wait_ms(60); hw.shutter=true; ok(); wait_ms(3000); assert(a->quit && classics_open);
    hw.shutter=false; classics_open=0;
    /* OFF has no shortcut. It opens the Games setting instead. */
    a->st.game_policy=FC_GAMES_LOCKED_OFF; a->dirty=true; leave();
    open_tile(SETTINGS);
    wait_ms(60); hw.shutter=true; ok(); wait_ms(3000);
    assert(a->unlocked && !a->quit && a->row==3 && !classics_open);
    hw.shutter=false; wait_ms(60); ok(); assert(a->st.game_policy==FC_GAMES_OPEN);
    press(XYX_EV_DOWN); ok(); assert(film());
    back(); assert(a->quit); leave();
    open_tile(SHOOT); assert(film());
    press(XYX_EV_UP); assert(a->screen==SHOOT && !strcmp(a->toast,"ROLL LOCKED"));
    a->st.film_roll_count=24; wait_ms(60); unsigned n=serial; snap(); assert(serial==n);
    press(XYX_EV_UP); assert(a->screen==ALBUM); back();
    a->st.camera_mode=FC_MODE_POINT_AND_SHOOT;
    for (unsigned stuck=0;stuck<2;stuck++) {
        hw.shutter=stuck;
        enter(SETTINGS);
        press(XYX_EV_UP); press(XYX_EV_DOWN); wait_ms(4500);
        press(XYX_EV_LEFT); press(XYX_EV_UP); ok();
        assert(!a->unlocked);
        press(XYX_EV_UP); press(XYX_EV_DOWN); press(XYX_EV_RIGHT); press(XYX_EV_UP); ok();
        assert(!a->unlocked);
        press(XYX_EV_UP); press(XYX_EV_DOWN); press(XYX_EV_LEFT); press(XYX_EV_UP); ok();
        assert(a->unlocked && !a->owner_edit);
        back(); assert(!a->unlocked && a->screen==TOOLS);
    }
    hw.shutter=false;
    puts("PASS  Physical hold, stuck-key fallback, cancellation, relock, size, sound, games lock and film limit");
}
static void test_lab(void)
{
    leave(); open_tile(LAB); assert(a->screen==LAB); scene=(yuv_t){90,90,240};
    for (int i=0;i<18;i++) wait_ms(30);
    assert(a->meter.locked);
    snapshot("lab.nv21");
    snap(); assert(a->streak==1);
    press(XYX_EV_RIGHT); assert(a->lab==1);
    for (int i=0;i<18;i++) wait_ms(30);
    snap(); assert(a->stage==1 && a->poster[24*64+14]==90);
    press(XYX_EV_RIGHT); assert(a->lab==2);
    for (int i=0;i<18;i++) wait_ms(30);
    snap(); assert(a->stage==1);
    scene=(yuv_t){210,20,152};
    for (int i=0;i<18;i++) wait_ms(30);
    snap(); assert(a->stage==0 && !strcmp(a->toast,"ORANGE"));
    back(); assert(a->quit);
    puts("PASS  Monster, sampled paint texture and two-colour Alchemy");
}
int main(int argc,char **argv)
{
    samples=argv+1; sample_count=argc-1;
    quests_t copy;
    FILE *f=fopen("EXPLORER/QUESTS.BIN","rb");
    assert(f && fread(&copy,1,sizeof copy,f)==sizeof copy && !memcmp(&copy,&quests,sizeof copy));
    assert(fgetc(f)==EOF && !fclose(f));
    test_launch(); test_shoot(); test_photo_test(); test_soft_edge(); test_dex(); test_week(); test_full_collection(); test_media(); test_parent(); test_lab();
    leave();
    for (int i=0;i<10;i++) assert(!files[i]);
    printf("PASS  No open files, %u simulated saves, %zu bytes app state\n",serial,sizeof app);
    return 0;
}
