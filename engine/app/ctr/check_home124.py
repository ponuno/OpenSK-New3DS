"""Exercise the CTR read-handle pool with HOME arriving inside FSFILE_Read."""
from pathlib import Path
import subprocess
import tempfile

src = (Path(__file__).resolve().parents[2] / "platform/ctr/files.c").read_text()
pool = src[src.index("#define MAX_FILES"):src.index("int osk_os_file_create")]
mock = r"""
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <string.h>
typedef uint64_t u64;
typedef int64_t s64;
typedef uint32_t u32;
typedef uint8_t u8;
typedef int LightLock, Result, OskResult, Handle;
typedef struct {intptr_t fd; u64 size;} OskFile;
enum {OSK_OK,OSK_ERR_IO=-1,OSK_ERR_NOT_FOUND=-2,RS_NOTFOUND=4};
static atomic_uint errors;
static int live[256],serial,inside;
#define LightLock_Init(p) (*(p)=0)
#define LightLock_Lock(p) assert(!(*(p))++)
#define LightLock_Unlock(p) assert(--(*(p))==0)
#define OSK_LOGI(...)
#define OSK_LOGE(...)
#define account(...)
#define osk_os_time_us() 0
#define R_FAILED(r) ((r)<0)
#define R_SUCCEEDED(r) ((r)>=0)
#define R_SUMMARY(r) (r)
#define FSUSER_OpenFileDirectly(h,...) (*(h)=++serial,live[serial]=1,0)
#define FSFILE_GetSize(h,p) (*(p)=128,0)
#define FSFILE_Close(h) assert(live[h]--==1)
void ctr_files_home124(bool);
static int FSFILE_Read(int h,u32 *got,u64 off,u8 *dst,u32 n) {
    if (inside) { inside=0; ctr_files_home124(true); }
    assert(live[h]);
    memset(dst,(int)off,n);
    *got=n;
    return 0;
}
"""
test = r"""
int main(void) {
    OskFile files[16];
    u8 data[8];
    for (int i=0;i<16;i++) assert(osk_file_open(&files[i],"sdmc:/data")==0);
    assert(s_open_count==MAX_OPEN);
    s_slot[4].users=1;
    assert(ctr_trim153()==MAX_OPEN-6 && s_open_count==6);
    s_slot[4].users=0;
    for (int j=0;j<10;j++) {
        inside=1;
        assert(osk_file_read_at(files,17,data,8)==8 && data[7]==17);
        assert(!s_open_count);
        ctr_files_home124(true);
        OskFile temp;
        assert(!osk_file_open(&temp,"sdmc:/extra") && !s_open_count);
        assert(osk_file_read_at(&temp,126,data,8)==2 && !s_open_count);
        osk_file_close(&temp);
        ctr_files_home124(false);
        for (int i=0;i<16;i++)
            assert(osk_file_read_at(&files[i],i,data,8)==8 && data[0]==i);
        assert(s_open_count==MAX_OPEN);
    }
    for (int i=0;i<16;i++) osk_file_close(&files[i]);
    for (int i=1;i<=serial;i++) assert(!live[i]);
    assert(!s_open_count && !errors);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "home124"
    subprocess.run(["cc", "-no-pie", "-fsanitize=address,undefined", "-x", "c",
                    "-", "-o", exe], input=mock+pool+test, text=True, check=True)
    subprocess.run([exe], check=True)
print("PASS: 10 HOME cycles, in-flight read, suspended opens, LRU and resume")
