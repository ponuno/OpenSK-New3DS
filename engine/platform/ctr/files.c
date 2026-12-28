#include <3ds.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "core/os.h"
#include "core/log.h"
#include "platform/file.h"
#include "save/save.h"
#include "timing.h"

static OskFileSyncStats stats;
static u32 main_id;
static atomic_uint errors;
void osk_file_mark_game_thread(void) { main_id=osk_os_thread_id(); }
const OskFileSyncStats *osk_file_game_thread_stats(void) { return &stats; }
u32 osk_file_read_errors(void) { return atomic_load(&errors); }
static void account(u64 start,u32 bytes,bool open) {
    if (osk_os_thread_id()!=main_id) return;
    u32 elapsed=osk_os_time_us()-start;
    if (open) ++stats.opens; else ++stats.reads;
    stats.us+=elapsed; stats.bytes+=bytes;
    if (elapsed>stats.max_us) stats.max_us=elapsed;
}

/* The 3DS FS service allows only a small number of open files per process
 * (HARDWARE Test 90: the 18th open failed with 0xD860466C / FS out of
 * resources, so records.osk and maps58.bin could not be opened once the
 * audio packs were mounted).  An OskFile is a slot in this table; at most
 * MAX_OPEN slots hold a real FS handle and the least recently read idle
 * slot gives its handle up.  This mirrors the Vita file multiplexer. */
#define MAX_FILES 128
#define MAX_OPEN 10 /* reserve two more FS handles for stdio and save transactions */
typedef struct Slot {
    char path[256];
    Handle fd;      /* 0: not open just now */
    u32 users;      /* reads going on */
    u32 last;
} Slot;
static Slot s_slot[MAX_FILES];
static u32 s_open_count, s_clock;
static LightLock s_lock;
static bool s_lock_ready;
static bool home124;

static void lock(void) { LightLock_Lock(&s_lock); }
static void unlock(void) { LightLock_Unlock(&s_lock); }

/* (locked) */
static void slot_shut(Slot *s) {
    if (!s->fd) return;
    FSFILE_Close(s->fd);
    s->fd=0;
    s_open_count--;
}

/* Keep logical slots and offsets intact. Readers already in FSFILE_Read
 * release their own handle when the last user returns. Never touch writers. */
void ctr_files_home124(bool suspended) {
    if (!s_lock_ready) return;
    lock();
    home124=suspended;
    unsigned before=s_open_count;
    if (suspended) for (unsigned i=0;i<MAX_FILES;i++)
        if (!s_slot[i].users) slot_shut(&s_slot[i]);
    unsigned after=s_open_count;
    unlock();
    OSK_LOGI("CTR124 HOME FS %s handles %u -> %u",suspended?"suspend":"restore",before,after);
}

static bool evict153(void) {
    Slot *old=NULL;
    for (u32 i=0;i<MAX_FILES;i++)
        if (s_slot[i].fd && !s_slot[i].users &&
            (!old || s_slot[i].last<old->last)) old=&s_slot[i];
    if (!old) return false;
    slot_shut(old);
    return true;
}
unsigned ctr_trim153(void) {
    if (!s_lock_ready) return 0;
    lock();
    unsigned before=s_open_count;
    while (s_open_count>6 && evict153()) {}
    unsigned released=before-s_open_count;
    unlock();
    return released;
}
/* (locked) A real file for the slot: nonzero handle, or 0 on error. */
static Handle slot_open(Slot *s, Result *err) {
    s->last=++s_clock;
    if (s->fd) { if (err) *err=0; return s->fd; }
    if (s_open_count>=MAX_OPEN && !evict153()) { if (err) *err=-1; return 0; }
    Handle h=0;
    Result r=FSUSER_OpenFileDirectly(&h,ARCHIVE_SDMC,fsMakePath(PATH_EMPTY,""),
                                     fsMakePath(PATH_ASCII,s->path+5),FS_OPEN_READ,0);
    if (R_SUCCEEDED(r) && h) {
        s->fd=h;
        s_open_count++;
        if (err) *err=0;
        return h;
    }
    if (err) *err=R_FAILED(r)?r:-1;
    return 0;
}

OskResult osk_file_open(OskFile *f,const char *path) {
    f->fd=-1; f->size=0;
    if (strncmp(path,"sdmc:/",6)) return OSK_ERR_NOT_FOUND;
    if (!s_lock_ready) { LightLock_Init(&s_lock); s_lock_ready=true; }
    u64 start=osk_os_time_us();
    lock();
    Slot *s=NULL;
    for (u32 i=0;i<MAX_FILES && !s;i++) if (!s_slot[i].path[0]) s=&s_slot[i];
    if (!s || strlen(path)>=sizeof s->path) {
        unlock();
        account(start,0,true);
        return OSK_ERR_IO;
    }
    strcpy(s->path,path);
    s->fd=0; s->users=0; s->last=0;
    Result r=0;
    Handle h=slot_open(s,&r);
    u64 size=0;
    if (h) r=FSFILE_GetSize(h,&size);
    if (!h || R_FAILED(r)) {
        if (h) slot_shut(s);
        s->path[0]=0;
        unlock();
        account(start,0,true);
        if (R_SUMMARY(r)!=RS_NOTFOUND)
            OSK_LOGE("CTR91 FS %s result %08lx",path,(unsigned long)r);
        return R_SUMMARY(r)==RS_NOTFOUND?OSK_ERR_NOT_FOUND:OSK_ERR_IO;
    }
    if (home124) slot_shut(s);
    unlock();
    f->fd=(intptr_t)(s-s_slot)+1;
    f->size=size;
    account(start,0,true);
    return OSK_OK;
}

static s64 read_loop(Handle h,u64 offset,void *dst,size_t size) {
    u8 *p=dst;
    size_t done=0;
    while (done<size) {
        u32 got=0,chunk=(u32)(size-done);
        if (chunk>0x100000) chunk=0x100000;
        if (R_FAILED(FSFILE_Read(h,&got,offset+done,p+done,chunk)) || !got) return OSK_ERR_IO;
        done+=got;
    }
    return (s64)done;
}

s64 osk_file_read_at(OskFile *f,u64 offset,void *dst,size_t size) {
    u64 start=osk_os_time_us();
    if (f->fd<=0 || (u64)f->fd>MAX_FILES) return OSK_ERR_IO;
    Slot *s=&s_slot[f->fd-1];
    if (!s->path[0]) return OSK_ERR_IO;
    if (offset>=f->size) return 0;
    if (size>f->size-offset) size=f->size-offset;
    lock();
    s->users++;
    Result err=0;
    Handle h=slot_open(s,&err);
    unlock();
    s64 result=h?read_loop(h,offset,dst,size):OSK_ERR_IO;
    if (result<0 && h) {
        /* A stale handle after sleep: reopen once when no other reader owns it. */
        lock();
        if (s->users==1 && s->fd==h) {
            slot_shut(s);
            h=slot_open(s,&err);
        } else h=0;
        unlock();
        if (h) result=read_loop(h,offset,dst,size);
    }
    lock();
    s->users--;
    if (home124 && !s->users) slot_shut(s);
    unlock();
    if (result<0) {
        atomic_fetch_add(&errors,1);
        OSK_LOGE("CTR91 FS read error %s offset %llu size %u open %08lx",s->path,(unsigned long long)offset,(unsigned)size,(unsigned long)err);
    }
    account(start,result>0?(u32)result:0,false);
    return result;
}

void osk_file_close(OskFile *f) {
    if (f->fd>0 && (u64)f->fd<=MAX_FILES) {
        Slot *s=&s_slot[f->fd-1];
        lock();
        if (s->path[0]) {
            slot_shut(s);
            s->path[0]=0;
        }
        unlock();
    }
    f->fd=-1;
}

int osk_os_file_create(const char *path) {
    char tmp[512];
    if (strlen(path)>=sizeof tmp) return -1;
    strcpy(tmp,path);
    for (char *p=tmp;*p;++p) if (*p=='/' && p>tmp && p[-1]!=':') {
        *p=0; mkdir(tmp,0777); *p='/';
    }
    int fd=open(path,O_CREAT|O_TRUNC|O_WRONLY,0666);
    if (fd<0 && errno!=ENOSPC) {
        int first=errno;
        unsigned released=ctr_trim153();
        fd=open(path,O_CREAT|O_TRUNC|O_WRONLY,0666);
        int last=fd<0?errno:0;
        OSK_LOGW("CTR153 create %s errno %d released %u retry %d",path,first,released,last);
        errno=last;
    }
    return fd;
}
int osk_os_file_write(int fd,const void *data,u32 size) {
    for (u32 n=0;n<size;) {
        u64 t=svcGetSystemTick();
        int wrote=write(fd,(const u8 *)data+n,size-n);
        ctr_account(&ctr_wait.write,t);
        if (wrote<=0) return -1;
        n+=wrote;
    }
    return (int)size;
}
void osk_os_file_close(int fd) { close(fd); }
OskResult osk_savefs_mkdir(const char *path) {
    return !mkdir(path,0777)||errno==EEXIST?OSK_OK:OSK_ERR_IO;
}
OskResult osk_savefs_remove(const char *path) {
    return !unlink(path)||errno==ENOENT?OSK_OK:OSK_ERR_IO;
}
static int exists(const char *path) { struct stat st; return !stat(path,&st); }
static OskResult move(const char *a,const char *b) { return rename(a,b)?OSK_ERR_IO:OSK_OK; }
OskResult osk_savefs_replace(const char *tmp,const char *dst) {
    const OskSaveFsOps ops={exists,move,osk_savefs_remove};
    return osk_save_replace_steps(&ops,tmp,dst);
}
OskResult osk_savefs_write(const char *path,const void *data,u32 size) {
    int fd=osk_os_file_create(path);
    if (fd<0) return errno==ENOSPC?OSK_ERR_NOMEM:OSK_ERR_IO;
    OskResult r=OSK_OK;
    for (u32 n=0;n<size;) {
        int written=write(fd,(const u8 *)data+n,size-n);
        if (written<=0) { r=errno==ENOSPC?OSK_ERR_NOMEM:OSK_ERR_IO; break; }
        n+=written;
    }
    if (r!=OSK_OK) OSK_LOGE("CTR153 write %s errno %d",path,errno);
    if (r==OSK_OK && fsync(fd)) {
        OSK_LOGE("CTR153 sync %s errno %d",path,errno);
        r=OSK_ERR_IO;
    }
    if (close(fd) && r==OSK_OK) {
        OSK_LOGE("CTR153 close %s errno %d",path,errno);
        r=OSK_ERR_IO;
    }
    return r;
}
u64 osk_savefs_now(void) { return time(NULL); }
