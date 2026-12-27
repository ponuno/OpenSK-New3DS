"""Run the actual HOME capture code against two simulated LCD banks."""
from pathlib import Path
import subprocess
import tempfile

source = Path(__file__).with_name("wide93.h").read_text()
capture = source[source.index("static void home116_capture"):source.index("/* APT captures")]
mock = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
typedef uint16_t u16;
typedef uint8_t u8;
enum {GFX_BOTTOM, GFX_LEFT, GSP_BGR8_OES=1, GSP_RGB565_OES=2, N=320*240};
static u16 banks[2][N*3/2];
static int cur, dbl, fmt=2, swaps;
static bool home116_bottom, gpu;
#define gspHasGpuRight() gpu
#define gfxGetScreenFormat(s) fmt
#define gfxSetScreenFormat(s,f) (fmt=(f))
#define gfxGetFramebuffer(...) ((u8*)banks[cur^dbl])
#define gfxSetDoubleBuffering(s,v) (dbl=(v))
#define gfxScreenSwapBuffers(...) (cur^=dbl, swaps++)
#define GSPGPU_FlushDataCache(p,n) assert((p)==(u8*)banks[1] && (n)==3*N)
#define gspIsPresentPending(s) false
#define gspWaitForVBlank() assert(0)
#define OSK_LOGI(...) ((void)0)
"""
test = r"""
int main(void) {
    for (unsigned i=0;i<N;i++) banks[0][i]=(u16)i;
    home116_capture(true);
    assert(!swaps);
    for (int n=0;n<10;n++) {
        gpu=true;
        home116_capture(true);
        home116_capture(true);
        assert(cur==1 && fmt==1 && dbl);
        u8 *b=(u8*)banks[1];
        for (unsigned i=0;i<N;i++) {
            unsigned p=(b[i*3]>>3)|((b[i*3+1]>>2)<<5)|((b[i*3+2]>>3)<<11);
            assert(p==(u16)i && banks[0][i]==(u16)i);
        }
        gpu=false;
        home116_capture(false);
        assert(cur==1 && fmt==1);
        gpu=true;
        home116_capture(false);
        home116_capture(false);
        assert(!cur && !dbl && fmt==2 && swaps==2*n+2);
    }
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp)/"home"
    subprocess.run(["cc", "-std=c11", "-fsanitize=address,undefined", "-no-pie",
                    "-x", "c", "-", "-o", exe], input=mock+capture+test, text=True, check=True)
    subprocess.run([exe], check=True)
print("PASS: RGB565 round trip, 10 HOME cycles, GPU ownership, duplicate events")
