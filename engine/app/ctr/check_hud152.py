"""Exercise the CTR FPS vertex builder and first-person range under sanitizers."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).parent
land = (root / "land_gpu.h").read_text()
dyn = (root / "dynamic92.h").read_text()
src = r"""
#include <stdbool.h>
#include <string.h>
#include <assert.h>
typedef unsigned char u8;
typedef struct { float xyz[3],rgba[4]; } RwVertex;
typedef struct { unsigned id; } OskDrawItem;
typedef struct { struct { OskDrawItem *items; } draws; unsigned fp_first,fp_count; } OskAppFrame;
static struct {unsigned submitted;} screen;
static bool menu93_low,wide;
#define gfxIsWide() wide
#define GSPGPU_FlushDataCache(p,n) ((void)0)
""" + dyn[dyn.index("static bool first152"):dyn.index("static u16 hands152")] + \
    land[land.index("static bool fps93_enabled"):land.index("    C3D_BufInfo *buf", land.index("static void fps93_draw"))] + r"""
}
int main(void) {
    OskDrawItem items[32];
    OskAppFrame f={{items},7,5};
    for (unsigned i=0;i<32;i++) assert(first152(&f,items+i)==(i>=7 && i<12));
    f.fp_count=0;
    for (unsigned i=0;i<32;i++) assert(!first152(&f,items+i));
    static Fps93 buffers[2];
    fps93=buffers;
    fps93_enabled=true;
    for (int i=0;i<4;i++) {
        wide=i&1; menu93_low=i&2;
        for (unsigned base=0;base<=99;base++) for (unsigned out=0;out<=60;out++) {
            fps93_value=base; output152=out;
            for (int fg=0;fg<2;fg++) {
                fg151_indicator=fg;
                fps93_draw();
                Fps93 *b=buffers+(screen.submitted&1);
                assert(b->fg==fg && b->value==base && b->output==out);
                assert(b->n && b->n<=sizeof b->v/sizeof *b->v);
                for (unsigned j=6;j<b->n;j++) {
                    float x=(1-b->v[j].xyz[1])*200;
                    assert(x>=6 && x<=(fg?164:112));
                }
            }
            screen.submitted++;
        }
    }
}
"""
with tempfile.TemporaryDirectory() as work:
    subprocess.run(["cc", "-std=c11", "-Wall", "-Werror", "-fsanitize=address,undefined",
                    "-x", "c", "-", "-o", "check"], cwd=work, input=src, text=True, check=True)
    subprocess.run(["./check"], cwd=work, check=True)
print("PASS: first-person boundaries, 48800 FPS layouts and toggle transitions")
