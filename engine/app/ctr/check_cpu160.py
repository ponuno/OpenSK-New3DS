"""Exercise APT fallback and reader placement without touching console settings."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
runtime = (root/"engine/platform/ctr/runtime.c").read_text()
limits = runtime[runtime.index("unsigned ctr_mode160;"):runtime.index("static void reader_main160")]
branch = runtime[runtime.index("    if (core==1)"):runtime.index("    } else if (core==2")]
source = r"""
#include <assert.h>
#include <stdio.h>
typedef int Result;
typedef unsigned u32;
static int fail30,fail2,fail25,actual,created,attempts;
#define R_FAILED(r) ((r)<0)
#define R_SUCCEEDED(r) ((r)>=0)
#define OSK_LOGW(...) ((void)0)
#define OSK_LOGI(...) ((void)query)
static int APT_SetAppCpuTimeLimit(unsigned value) {
    attempts++;
    if ((value==30 && fail30) || (value==25 && fail25)) return -1;
    actual=value;
    return 0;
}
static int APT_GetAppCpuTimeLimit(unsigned *value) { *value=actual; return 0; }
#define threadCreate(fn,t,stack,prio,cpu,detached) ((cpu)==2 && fail2 ? 0 : (created=(cpu)))
""" + limits + r"""
static void check(int mode,int target,int pct,int calls) {
    int core=1,h=0;
    ctr_mode160=mode;
    ctr_reader160=1;
    created=actual=attempts=0;
""" + branch + r"""
    }
    assert(actual==pct && attempts==calls && created==target);
    if (target) assert(ctr_reader160==target);
}
int main(void) {
    check(0,1,25,1);
    check(1,1,30,1);
    fail30=1;
    check(1,1,25,2);
    check(2,2,0,1);
    fail2=1;
    check(2,1,25,1);
    fail25=1;
    check(1,0,0,2);
    puts("PASS: APT 25/30, Core 2, thread and APT failures");
}
"""
with tempfile.TemporaryDirectory() as work:
    subprocess.run(["cc", "-Wall", "-Werror", "-O2", "-x", "c", "-", "-o", "check"],
                   input=source, cwd=work, text=True, check=True)
    subprocess.run(["./check"], cwd=work, check=True)
