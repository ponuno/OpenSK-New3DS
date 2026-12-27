"""Use the live opening code with a fake clock and CPU texture storage."""
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

root = Path(__file__).resolve().parent
movie = (root / "movie84.h").read_text()
source = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef uint64_t u64;
typedef uint8_t u8;
typedef struct {float xyz[3],rgba[4];} RwVertex;
typedef struct {void *data; unsigned size;} C3D_Tex;
typedef int C3D_TexEnv;
static u64 clock123=1000;
#define SYSCLOCK_ARM11 1000
#define svcGetSystemTick() clock123
#define linearFree free
#define linearAlloc malloc
#define C3D_TexInit(tex,w,h,format) ((tex)->data=malloc((tex)->size=(w)*(h)))
#define C3D_TexDelete(tex) free((tex)->data)
#define C3D_TexSetFilter(...)
#define C3D_TexFlush(...)
#define C3D_TexBind(...)
#define C3D_GetTexEnv(...) NULL
#define C3D_TexEnvSrc(...)
#define C3D_TexEnvFunc(...)
#define C3D_AlphaBlend(...)
#define GSPGPU_FlushDataCache(...)
#define buffers(...)
#define C3D_DrawArrays(...)
#define OSK_LOGI(...)
""" + movie[movie.index("static unsigned tile84"):movie.index('#include "prompt93.h"')] + r"""
#include "title123.h"
int main(void) {
    assert(!title123_draw());
    title123_start(true);
    assert(title123_draw());
    assert(title123.batch->v[0].rgba[3]==1 && title123.batch->v[4].rgba[3]==0);
    clock123+=60000;
    assert(title123_draw() && title123.ms==100);
    for (int i=2;i<=53;i++) {
        clock123+=100;
        assert(title123_draw()==(i<52));
        if (i==20) assert(title123.batch->v[4].rgba[3]==1);
        if (i==48) assert(title123.batch->v[0].rgba[3]<.1f && title123.batch->v[4].rgba[3]==0);
    }
    assert(!title123.batch && !title123.mask.data);
    title123_start(true);
    assert(title123_draw());
    title123_start(false);
    assert(!title123_draw() && !title123.batch);
}
"""
with TemporaryDirectory() as tmp:
    exe = Path(tmp) / "clock123"
    subprocess.run(["cc", "-I", root, "-no-pie", "-fsanitize=address,undefined",
                    "-x", "c", "-", "-o", exe], input=source, text=True, check=True)
    subprocess.run([exe], check=True)
print("PASS: title mask, opening duration, pause, replay, cancellation and cleanup")
