"""Run the CTR creation probe in an already-built Ninja osk-sim (WSL)."""
from pathlib import Path
import shlex
import subprocess
import sys

root = Path(__file__).resolve().parents[3]
host = root / "build/host"
out = root / "build/chargen93"
data = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else out
if not all((data / n).is_file() for n in ("chargen.osk", "world_tamriel.osk")):
    sys.exit("Supply a data directory containing chargen.osk and world_tamriel.osk")
out.mkdir(parents=True, exist_ok=True)
# Reuse the host engine and wrap only the simulator's call to frame; internal
# neutral frames go directly to the real implementation.
source = out / "probe.c"
source.write_text(r'''
#include <stdlib.h>
#include "app/app.h"
#include <stdbool.h>
extern const OskAppFrame *__real_osk_app_frame(const OskInput *,f32);
static bool chargen93_tick(void) {
    return __real_osk_app_frame(&(OskInput){0},1.f/30)!=NULL;
}
#include "app/ctr/chargen93_core.h"
const OskAppFrame *__wrap_osk_app_frame(const OskInput *in,f32 dt) {
    static int frames;
    if (++frames==3) {
        if (!chargen93_test()) abort();
        OskCgLook before=*osk_app_player_look();
        static unsigned char buf[512*1024];
        u32 n=osk_app_save_state(buf,sizeof buf,NULL,NULL,NULL);
        osk_app_set_player_look(NULL);
        if (!n || osk_app_player_look() || osk_app_load_state(buf,n)!=OSK_OK) abort();
        const OskCgLook *after=osk_app_player_look();
        if (!after || memcmp(&before,after,sizeof before)) abort();
        OSK_LOGI("CTR93 chargen save/load PASS");
    }
    return __real_osk_app_frame(in,dt);
}
''')
obj = out / "probe.o"
subprocess.run(["cc", "-std=gnu11", "-DOSK_HOST=1", "-Iengine", "-Ishared/include",
                "-Ibuild/host/generated", "-c", source, "-o", obj], cwd=root, check=True)
cmd = subprocess.check_output(["ninja", "-t", "commands", "osk-sim"], cwd=host, text=True)
link = shlex.split(cmd.splitlines()[-1].split("&&")[1])
link = [s for s in link if not s.startswith("-Wl,--dependency-file=")]
exe = out / "probe"
link[link.index("-o")+1] = str(exe)
link.insert(link.index("-o"), obj)
subprocess.run(link + ["-Wl,--wrap=osk_app_frame"], cwd=host, check=True)
log = out / "probe.log"
with log.open("w") as f:
    run = subprocess.run([exe, "--data", str(data)+"/", "--frames", "8"], cwd=out,
                         stdout=f, stderr=subprocess.STDOUT, timeout=90)
lines = log.read_text(errors="replace").splitlines()
for line in lines:
    if "chargen:" in line or "CTR93 chargen" in line:
        print(line)
if run.returncode or not any("CTR93 chargen save/load PASS" in line for line in lines):
    sys.exit(f"Probe failed; see {log}")
