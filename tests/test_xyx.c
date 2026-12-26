/* Exercise the actual SD application, substituting only the board and service calls. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../firmware/xyx4m/explorer_app.c"

static app_t app;
static xyx_status_t hw={4,0,4,0,SHOOT,false};
static uint8_t pixels[XYX_FB_TOTAL_SIZE];
static xyx_frame_t frame={.y=pixels,.vu=pixels+XYX_FB_Y_SIZE};
static bool preview, acquired, fail_write, malformed, ended, no_frame;
static unsigned serial, audio, movie, clips, width, games, sound, level;
static yuv_t scene={108,131,122};
static FILE *files[10];
static int open_file(const char *name,int mode)
{
    assert(!acquired);
    assert(mode==1 || !strncmp(name,"EXPLORER/",9));
    if (mode!=1 && fail_write && !strcmp(name,"EXPLORER/STATE.BIN")) return -1;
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
static int read_data(int fd,void *p,uint32_t n) { return (int)fread(p,1,n,files[fd]); }
static int write_data(int fd,const void *p,uint32_t n) { return (int)fwrite(p,1,n,files[fd]); }
static int seek_file(int fd,uint32_t off,uint32_t whence) { return fseek(files[fd],off,whence); }
static void cache(void *p,uint32_t length) { assert(p && length<=sizeof pixels); }
static void nothing(void) {}
static void *alloc_mem(uint32_t n,uint32_t align) { assert(align==64); return malloc(n); }
static void game(void) { games++; }
static uint8_t *fb(uint32_t copy) { assert(!preview && !copy); return pixels; }
static const fc_xyx_svc_t service={
    .magic=FC_XYX_SVC_MAGIC,.version=3,.f_open=open_file,.f_close=close_file,
    .f_size=file_size,.f_read=read_data,.f_write=write_data,.f_seek=seek_file,
    .dcache_wb=cache,.dcache_inval=cache,.malloc_aligned=alloc_mem,
    .free_mem=free,.get_fb=fb,.present=nothing,.stock_games={game,game,game,game}
};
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
void xyx_flip(void) { hw.lens^=1; }
void xyx_click(unsigned profile) { sound=profile; }
bool xyx_photo(const fc_xyx_svc_t *s,unsigned w,unsigned h,char path[20])
{
    assert(!acquired && s==io && preview);
    width=w;
    assert((w==640 && h==480) || (w==1280 && h==960));
    snprintf(path,20,"PHOTO/PHO%05u.JPG",++serial%100000);
    FILE *out=fopen(path,"wb");
    assert(out);
    FILE *source=fopen(malformed?"wrong.jpg":w==640?"native.jpg":"enlarged.jpg","rb");
    assert(source);
    int ch;
    while ((ch=fgetc(source))!=EOF) assert(fputc(ch,out)==ch);
    fclose(source);
    for (int i=0;i<4096;i++) assert(fputc(0,out)==0);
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
bool xyx_decode(int fd,uint8_t *data) { assert(files[fd]); memset(data,128,sizeof pixels); return true; }
bool xyx_record(const fc_xyx_svc_t *s) { assert(s==io); clips++; return true; }
bool xyx_recording(void) { return clips!=0; }
bool xyx_finish(void) { assert(clips==1); clips--; return true; }
static int movie_fd;
bool xyx_movie(int fd) { movie_fd=fd; movie=PLAYING; return true; }
int xyx_movie_state(void) { return movie; }
void xyx_movie_toggle(void) { movie=movie==PLAYING?PAUSED:PLAYING; }
void xyx_movie_stop(void) { movie=IDLE; close_file(movie_fd); }
int xyx_tracks(char *p) { memcpy(p,"A.MP3",6); memcpy(p+129,"B.MP3",6); return 2; }
bool xyx_song(int fd,unsigned vol) { assert(files[fd]); level=vol; audio=PLAYING; return true; }
void xyx_volume(unsigned vol) { level=vol; }
int xyx_song_state(void) { return audio; }
bool xyx_song_pump(void) { return !ended; }
void xyx_song_toggle(void) { audio=audio==PLAYING?PAUSED:PLAYING; }
void xyx_song_stop(void) { audio=IDLE; }
void xyx_music_exit(void) { assert(!audio); }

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
static void init(void)
{
    memset(&app,0,sizeof app);
    io=&service;
    a=&app;
    a->screen=HOME;
    a->hw=hw;
    load();
    fc_sleep_timer_init(&a->sleep,0);
    enter(HOME);
    wait_ms(60);
}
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
    for (int version=1;version<=3;version++) {
        svc.version=version;
        for (unsigned i=0;i<6;i++) {
            hw.menu=i;
            events=0;
            expected_screen=version==3?i:HOME;
            fc_app_main(&svc);
            assert(!a && !preview && events==2);
        }
    }
    hw.menu=SHOOT;
    fieldcam_state_t old;
    fc_state_init_default(&old);
    old.photo_res=FC_RES_UPSCALE_5M;
    old.dex_caught_bits[0]=4;
    fc_state_seal(&old);
    FILE *legacy=fopen("STATE.BIN","wb");
    assert(legacy && fwrite(&old,1,sizeof old,legacy)==sizeof old);
    fclose(legacy);
    init();
    assert(fc_state_validate(&a->st) && !a->st.photo_res && !strcmp(a->st.owner_name,"SAM"));
    assert(fc_state_is_dex_caught(&a->st,4) && !fc_state_is_dex_caught(&a->st,2));
    assert(!remove("STATE.BIN"));
    puts("PASS  App launch and exit for all six menu positions on service versions 1, 2 and 3");
}

static void test_shoot(void)
{
    init();
    assert(!strcmp(a->st.owner_name,"SAM") && !a->st.photo_res);
    if (getenv("FIELDCAM_OWNER")) {
        fc_state_set_owner_name(&a->st,getenv("FIELDCAM_OWNER"));
        a->drawing=true;
        draw();
    }
    snapshot("home.nv21");
    ok();
    assert(a->screen==SHOOT && !a->hunt && pixels[36*320+12]==scene.y);
    snapshot("shoot.nv21");
    snap();
    assert(!jpeg_ok("truncated.jpg",640,480));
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
static void test_dex(void)
{
    enter(DEX); draw();
    assert(a->quests.count==4 && !strcmp(clue(0)->word,"LEAF"));
    snapshot("dex.nv21");
    for (int i=0;i<4;i++) {
        for (int j=0;j<5;j++) assert(has_art(j));
        a->focus=5; ok();
    }
    a->focus=0; ok();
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
    uint8_t ref[5]; memcpy(ref,photo_ref(),5);
    wait_ms(1490); assert(!a->toast);
    fail_write=true; snap(); assert(!memcmp(ref,photo_ref(),5)); fail_write=false;
    snap();
    assert(!strcmp(a->toast,"UPDATED") && memcmp(ref,photo_ref(),5));
    assert(fc_state_dex_caught_count(&a->st)==1);
    for (int i=1;i<5;i++) { press(XYX_EV_DOWN); snap(); assert(caught(i)); }
    assert(fc_state_dex_caught_count(&a->st)==5);
    back(); assert(a->screen==DEX && a->focus==4);
    ok(); assert(a->screen==REVIEW && a->media_ok); ok(); assert(a->hunt);
    back(); back();
    assert(!a->hunt);
    assert(!rename("EXPLORER/QUESTS.BIN","EXPLORER/OLD.BIN"));
    enter(DEX); assert(a->screen==HOME && !strcmp(a->toast,"PACK ERROR"));
    assert(!rename("EXPLORER/OLD.BIN","EXPLORER/QUESTS.BIN"));
    enter(SHOOT);
    assert(!a->hunt);
    no_frame=true; wait_ms(2100); assert(a->screen==HOME && !preview); no_frame=false;
    init(); enter(DEX); assert(caught(4));
    a->card[4][0]=0;
    a->target=4; a->hunt=true; enter(SHOOT); press(XYX_EV_RIGHT);
    assert(pixels[94*320+96]==COL_CREAM.y);
    back(); back();
    puts("PASS  20 clues, Peek, five stars, retake, rollback, recovery, absent card and camera timeout");
}
static void test_media(void)
{
    enter(ALBUM); draw();
    assert(a->media_ok && heart_offset()<0);
    ok(); assert(heart_offset()==0);
    snapshot("album.nv21");
    back(); enter(ALBUM); draw(); assert(heart_offset()==0);
    ok(); assert(heart_offset()<0); ok();
    press(XYX_EV_LEFT); assert(a->media_type!=4);
    press(XYX_EV_UP); assert(heart_offset()>=0);
    ok(); assert(movie==PLAYING); ok(); assert(movie==PAUSED); ok(); back(); assert(!movie);
    back(); enter(VIDEO); wait_ms(60); ok(); assert(a->recording && clips==1);
    wait_ms(500); snapshot("record.nv21"); back(); assert(!clips && !a->recording);
    back(); enter(MUSIC); ok(); assert(audio==PLAYING);
    press(XYX_EV_UP); assert(level==4); press(XYX_EV_DOWN); assert(level==3);
    wait_ms(10001); assert(a->dimmed);
    ok(); assert(!a->dimmed && audio==PLAYING);
    ok(); assert(audio==PAUSED);
    press(XYX_EV_RIGHT); assert(a->track==1 && audio==PLAYING);
    snapshot("music.nv21");
    press(XYX_EV_LEFT); ended=true; wait_ms(10); assert(a->track==1);
    wait_ms(10); assert(!audio); ended=false; back();
    puts("PASS  Mixed Album, persistent favourite add/remove, movie controls, record stop, player and dim");
}
static void test_parent(void)
{
    enter(SETTINGS); wait_ms(60); hw.shutter=true; ok();
    wait_ms(2999); assert(!a->unlocked);
    hw.shutter=false; wait_ms(60); assert(!a->gate.holding);
    hw.shutter=true; wait_ms(60); wait_ms(3000); assert(a->unlocked);
    hw.shutter=false; wait_ms(60);
    press(XYX_EV_DOWN); ok(); assert(a->st.photo_res==1);
    snapshot("settings.nv21");
    press(XYX_EV_DOWN); ok(); assert(a->st.sound_profile==FC_SOUND_SILENT);
    press(XYX_EV_DOWN); ok(); assert(!arcade_allowed());
    back(); assert(!a->unlocked); enter(ARCADE); assert(a->screen==HOME);
    enter(SHOOT); wait_ms(60); snap(); assert(width==1280 && sound==FC_SOUND_SILENT);
    back(); wait_ms(60); hw.shutter=true; ok(); wait_ms(3000); assert(a->unlocked);
    hw.shutter=false; wait_ms(60); ok(); assert(arcade_allowed());
    press(XYX_EV_DOWN); ok(); assert(film()); back();
    enter(ALBUM); assert(a->screen==HOME);
    a->st.film_roll_count=24; enter(SHOOT); wait_ms(60); unsigned n=serial; snap(); assert(serial==n);
    back(); enter(ALBUM); assert(a->screen==ALBUM);
    a->st.camera_mode=FC_MODE_POINT_AND_SHOOT;
    enter(ARCADE); ok(); assert(games==1 && a->quit);
    a->quit=false; enter(HOME);
    enter(SETTINGS); press(XYX_EV_RIGHT); assert(a->screen==ARCADE);
    back();
    a->st.game_policy=FC_GAMES_HIDDEN_HOLD;
    enter(SETTINGS); press(XYX_EV_RIGHT); assert(a->screen==SETTINGS && !a->unlocked);
    back();
    puts("PASS  Physical hold, cancellation, relock, size, sound, arcade policy and film limit");
}
static void test_lab(void)
{
    enter(LAB); scene=(yuv_t){90,90,240};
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
    back(); back(); back();
    puts("PASS  Monster, sampled paint texture and two-colour Alchemy");
}
int main(void)
{
    test_launch(); test_shoot(); test_dex(); test_media(); test_parent(); test_lab();
    leave();
    for (int i=0;i<10;i++) assert(!files[i]);
    printf("PASS  No open files, %u simulated saves, %zu bytes app state\n",serial,sizeof app);
    return 0;
}
