"""Exercise the actual two-bank allocator with injected linear memory failures."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).parent
text = (root / "dynamic92.h").read_text()
arena = text[text.index("typedef struct {\n    /* A pose"):text.index("static unsigned dyn_bank")]
init = text[text.index("static bool dyn_init("):text.index("static void dyn_shutdown(")]
src = r"""
#include <stdbool.h>
#include <stdlib.h>
#include <assert.h>
#include <stdio.h>
typedef unsigned char u8;
typedef unsigned short u16;
typedef float RwVertex[7];
enum {DYN_SKIN_NV=56000,DYN_EXTRA_NV=18000,DYN_SKIN_NI=180000,
      DYN_FX_NV=100,DYN_FX_NI=150,DYN_PTC_NV=80,DYN_PTC_SPRITES=20};
static bool skin163,dyn_ready;
static float skin_weight93[256],skin_unit93[256];
static unsigned calls,fail,live;
static void *linearMemAlign(size_t bytes,int align) {
    if (fail & (1u<<calls++)) return NULL;
    live++;
    return aligned_alloc(align,(bytes+align-1)/align*align);
}
static void linearFree(void *p){live--;free(p);}
#define maestro_init96() ((void)0)
#define dyn_ptc_indices(x) ((void)0)
""" + arena + init + r"""
int main(void){
    for (int mode=0;mode<2;mode++) for(fail=0;fail<16;fail++){
        calls=0;
        skin163=mode;
        dyn_ready=false;
        bool success=dyn_init();
        assert(dyn_ready==success && live==(success?2:0));
        if(!success){
            assert(!dyn_arena[0] && !dyn_arena[1] && extra163==DYN_EXTRA_NV);
            continue;
        }
        assert(extra163==(mode && !(fail&3)?DYN_SKIN_NV:DYN_EXTRA_NV));
        for(unsigned j=0;j<extra163;j++) dyn_arena[0]->extra[j][3]=j;
        for(unsigned j=0;j<extra163;j++) dyn_arena[1]->extra[j][3]=dyn_arena[0]->extra[j][3];
        assert(dyn_arena[1]->extra[extra163-1][3]==(u8)(extra163-1));
        linearFree(dyn_arena[0]);linearFree(dyn_arena[1]);
        assert(!live);
    }
    assert(!extended163 && !large163 && !small163);
    puts("PASS: skin banks, normal and extended limits, allocation failures and rollback");
}
"""
with tempfile.TemporaryDirectory() as work:
    subprocess.run(["cc", "-O2", "-Wall", "-Werror", "-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all", "-x", "c", "-", "-o", "test"],
                   cwd=work, input=src, text=True, check=True)
    subprocess.run(["./test"], cwd=work, check=True)
