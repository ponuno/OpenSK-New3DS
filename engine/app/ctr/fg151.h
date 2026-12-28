/* A real frame and its prediction share one GPU submission. Transfer the
 * prediction first, restore the normal top image, and let Citro3D present
 * that image as usual. On its first acknowledged VBlank, request the extra
 * image for the following VBlank. No extra simulation tick or GPU wait. */
#include <stdatomic.h>
#include "warp151.h"

enum { NX151=16, NY151=10, NV151=(NX151+1)*(NY151+1) };
typedef struct {
    RwVertex v[NV151];
    float uv[NV151][2];
    u16 idx[NX151*NY151*6];
} Grid151;
static Grid151 *grid151;
static struct {
    bool enabled,valid,wide,low;
    unsigned cell,attempts,generated,guard,busy,nomem,late,third,fast,cuts;
    float interval;
    u64 sampled;
    float view[12],eye[3],fov;
    u64 tick;
} fg151;

/* GSP owns display state. A slot stays reserved until a subsequent REAL
 * image is acknowledged, even when the predicted swap was superseded. */
static struct {
    u8 *image[3];
    atomic_uint held,submit,acks,extras,replaced;
    atomic_bool allow,alternate;
    atomic_uint gaps[3],lostExtra;
    unsigned blanks;
    unsigned queued,display,bank,stride,mode;
    bool real,extra;
    ThreadFunc callback;
    void *data;
} lcd151;
/* HOME can also swap from the game thread, outside Citro3D's callback. */
static LightLock lock151=1;
bool __real_gspPresentBuffer(unsigned,unsigned,const void*,const void*,u32,u32);
void __real_gspSetEventCallback(GSPGPU_Event,ThreadFunc,void*,bool);

static void release151(unsigned slot) {
    if (slot) atomic_fetch_and(&lcd151.held,~(1u<<(slot-1)));
}
bool __wrap_gspPresentBuffer(unsigned screenId,unsigned bankId,const void *a,const void *b,
                             u32 stride,u32 mode) {
    if (screenId!=GFX_TOP || (!lcd151.alternate && !lcd151.submit))
        return __real_gspPresentBuffer(screenId,bankId,a,b,stride,mode);
    LightLock_Lock(&lock151);
    unsigned slot=atomic_exchange(&lcd151.submit,0);
    /* libctru alternates the actual game buffers. Extra presents change
       the LCD register bank independently of those buffer addresses. */
    if (lcd151.alternate) bankId=lcd151.bank^!gspIsPresentPending(GFX_TOP);
    lcd151.alternate=true;
    lcd151.bank=bankId;
    lcd151.stride=stride;
    lcd151.mode=mode;
    bool prediction=lcd151.extra;
    release151(lcd151.queued);
    lcd151.queued=slot;
    lcd151.real=true;
    lcd151.extra=false;
    bool replaced=__real_gspPresentBuffer(screenId,bankId,a,b,stride,mode);
    if (replaced) lcd151.replaced++;
    if (replaced && prediction) lcd151.lostExtra++;
    LightLock_Unlock(&lock151);
    return replaced;
}
static void display151(void) {
    if (!lcd151.allow) lcd151.blanks=0;
    else if (lcd151.blanks<4) lcd151.blanks++;
    if ((!lcd151.real && !lcd151.extra) || gspIsPresentPending(GFX_TOP)) return;
    if (lcd151.blanks) {
        lcd151.gaps[lcd151.blanks>=3?2:lcd151.blanks-1]++;
        lcd151.blanks=0;
    }
    if (lcd151.extra) {
        lcd151.extra=false;
        lcd151.extras++;
        return;
    }
    lcd151.real=false;
    lcd151.acks++;
    release151(lcd151.display);
    lcd151.display=0;
    unsigned slot=lcd151.queued;
    lcd151.queued=0;
    if (!slot || !lcd151.allow || !gspHasGpuRight()) { release151(slot); return; }
    const void *fb=lcd151.image[slot-1];
    lcd151.display=slot;
    lcd151.extra=true;
    lcd151.bank^=1;
    if (__real_gspPresentBuffer(GFX_TOP,lcd151.bank,fb,fb,lcd151.stride,lcd151.mode))
        lcd151.replaced++;
}
static void vblank151(void *unused) {
    (void)unused;
    lcd151.callback(lcd151.data);
    if (!lcd151.alternate) return;
    LightLock_Lock(&lock151);
    display151();
    LightLock_Unlock(&lock151);
}
void __wrap_gspSetEventCallback(GSPGPU_Event event,ThreadFunc cb,void *arg,bool once) {
    if (event==GSPGPU_EVENT_VBlank0 && cb && !once) {
        lcd151.callback=cb;
        lcd151.data=arg;
        cb=vblank151;
    }
    __real_gspSetEventCallback(event,cb,arg,once);
}
static void cancel151(void) {
    lcd151.allow=false;
    fg151.valid=false;
    fg151.interval=0;
}
/* Scanout can outlive C3D_Fini. Only release after gfxExit. */
static void free151(void) {
    if (grid151) {
        linearFree(lcd151.image[0]);
        if (lcd151.image[2]) linearFree(lcd151.image[2]);
        linearFree(grid151);
        grid151=NULL;
    }
}

static bool init151(void) {
    if (grid151) return true;
    enum { bytes=800*240*3 };
    if (linearSpaceFree()<2*bytes+sizeof(Grid151)+768*1024) return false;
    Grid151 *g=linearMemAlign(sizeof *g,128);
    u8 *images=linearMemAlign(2*bytes,128);
    if (!images || !g) {
        if (images) linearFree(images);
        if (g) linearFree(g);
        return false;
    }
    lcd151.image[0]=images;
    lcd151.image[1]=images+bytes;
    GSPGPU_FlushDataCache(images,2*bytes);
    unsigned n=0;
    for (int y=0;y<=NY151;y++) for (int x=0;x<=NX151;x++) {
        int i=y*(NX151+1)+x;
        g->v[i]=(RwVertex){{2.f*y/NY151-1,2.f*x/NX151-1,-.5f},{1,1,1,1}};
        if (y<NY151 && x<NX151) {
            int j=i+NX151+1;
            u16 indices[]={i,j,i+1,i+1,j,j+1};
            memcpy(g->idx+n,indices,sizeof indices);
            n+=6;
        }
    }
    GSPGPU_FlushDataCache(g,sizeof *g);
    grid151=g;
    return true;
}
/* Measure camera steps at simulation start, not after variable GPU waits.
 * A short catch-up tick in a 30 Hz sequence still gets a prediction.
 * Never wait for a spare prediction slot or delay a newer real image. */
static bool cadence153(float *average,float ms) {
    if (!(ms>=12 && ms<83.34f)) { *average=0; return false; }
    float bounded=fminf(ms,45.f);
    *average=*average ? .75f*(*average)+.25f*bounded : bounded;
    return ms>=25.f || (ms>=19.f && *average>=27.f);
}
static bool prepare151(const OskAppFrame *f,bool wide,bool low) {
    if (!fg151.enabled || !low_target || !wide93_blit || level_probe95 || gpu_probe107 ||
        osk_dialogue_active() || osk_app_race_menu_open() || osk_ui_active() ||
        osk_app_player_dead() || f->transition!=OSK_APP_TRANSITION_NONE) {
        cancel151();
        return 0;
    }
    fg151.attempts++;
    u64 now=fg151.sampled,dt=now-fg151.tick;
    Warp151 warp;
    bool pace=fg151.valid && cadence153(&fg151.interval,(float)dt*(1000.f/SYSCLOCK_ARM11));
    bool ok=pace &&
        fg151.wide==wide && fg151.low==low && fg151.cell==f->location_form &&
        fabsf(fg151.fov-f->view.fov_y)<.001f &&
        predict151(&warp,fg151.view,f->view.view,fg151.eye,f->view.cam_pos,f->view.fov_y,
                   fminf(.5f,(float)SYSCLOCK_ARM11/(60.f*dt)),f->interior?1024:2048);
    fg151.valid=true;
    fg151.tick=now;
    fg151.wide=wide; fg151.low=low;
    fg151.cell=f->location_form;
    fg151.fov=f->view.fov_y;
    memcpy(fg151.view,f->view.view,sizeof fg151.view);
    memcpy(fg151.eye,f->view.cam_pos,sizeof fg151.eye);
    if (!ok) {
        fg151.guard++;
        if (pace) fg151.cuts++; else fg151.fast++;
        return false;
    }
    if (!init151()) { fg151.nomem++; return 0; }
    for (int i=0;i<NV151;i++) {
        const float *p=(const void *)&grid151->v[i];
        if (!sample151(&warp,p[0],p[1],grid151->uv[i],low?320:400,low?192:240)) {
            fg151.guard++;
            fg151.cuts++;
            return 0;
        }
    }
    GSPGPU_FlushDataCache(grid151->uv,sizeof grid151->uv);
    return true;
}
static unsigned reserve153(void) {
    unsigned held=lcd151.held;
    if ((held&3)==3 && !lcd151.image[2]) {
        enum { size=800*240*3 };
        /* Grow only on contention. Leave the normal 2 MiB trim threshold
           plus headroom for incoming streaming allocations. */
        static unsigned retry;
        if (fg151.attempts>=retry && linearSpaceFree()>size+3u*1024*1024) {
            retry=fg151.attempts+120;
            u8 *p=linearMemAlign(size,128);
            if (p) {
                GSPGPU_FlushDataCache(p,size);
                lcd151.image[2]=p;
            }
        }
        held=lcd151.held;
    }
    unsigned slot=!(held&1)?1:!(held&2)?2:!(held&4)&&lcd151.image[2]?3:0;
    if (!slot) { fg151.busy++; return 0; }
    if (slot==3) fg151.third++;
    atomic_fetch_or(&lcd151.held,1u<<(slot-1));
    lcd151.allow=true;
    return slot;
}
