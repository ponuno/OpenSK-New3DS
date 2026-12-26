"""WSL: isolated host run using Ninja's existing osk-sim objects."""
import os
import hashlib
from pathlib import Path
import re
import shlex
import subprocess as sp
import sys

root = Path(__file__).resolve().parents[3]
ctr = root / "engine/app/ctr"
out = root / "build/intro95"
host = root / "build/host"
world = root / "build/world95/Resumed/OpenSK58"
out.mkdir(exist_ok=True)
editor = "--editor" in sys.argv
manifest = dict(line.split("  ",1)[::-1] for line in (world.parent/"OpenSK58.sha256").read_text().splitlines())
for base in "records scripts quest_ai actor_records player_anims anims world_tamriel navmesh navroute".split():
    name = base+".osk"
    with (world/name).open("rb") as f:
        if hashlib.file_digest(f,"sha256").hexdigest()!=manifest[name]:
            sys.exit("Export checksum mismatch: "+name)
print("MQ101: 9 export checksums OK")
if "--check-data" in sys.argv:
    sys.exit(0)
data = world
if editor:
    data = out / "data"
    data.mkdir(exist_ok=True)
    for src in [*world.glob("*"), *(root/"build/chargen95"/n for n in ("chargen.osk","chargen_tex.osk"))]:
        dest = data / src.name
        if not src.is_file():
            sys.exit(f"missing {src}")
        if dest.is_symlink():
            dest.unlink()
        dest.symlink_to(src)

def compile_c(source, obj):
    sp.run(["cc", "-std=gnu11", "-O2", "-DOSK_HOST=1", "-Iengine", "-Ishared/include",
            "-Ibuild/host/generated", "-iquote", "engine/app", "-c", source, "-o", out/obj],
           cwd=root, check=True)

cmd = sp.check_output(["ninja", "-t", "commands", "osk-sim"], cwd=host, text=True)
link = shlex.split(cmd.splitlines()[-1].split("&&")[1])
link = [s for s in link if not s.startswith("-Wl,--dependency-file=")]
tag = ("ctr" if "--ctr" in sys.argv else "host") + ("-editor" if editor else "-raw")
compile_c(ctr/"intro95_probe.c", tag+".o")
if "--ctr" in sys.argv:
    compile_c(out/"arm/app.ctr.c", tag+"-app.o")
    compile_c(root/"engine/gfx/ctr/font_atlas.c", tag+"-font.o")
    link.insert(link.index("-o"), out/(tag+"-font.o"))
    link[link.index("engine/app/CMakeFiles/osk-sim.dir/app.c.o")] = out/(tag+"-app.o")
exe = out/tag
link[link.index("-o")+1] = exe
link.insert(link.index("-o"), out/(tag+".o"))
sp.run(link+["-Wl,--wrap=osk_app_frame", "-Wl,--wrap=osk_app_init"], cwd=host, check=True)
env = {k:v for k,v in os.environ.items() if not k.startswith("OSK_")}
log = out/(tag+".log")
with log.open("w") as f:
    sp.run([exe, "--data", str(data)+"/", "--still", "--fast", "--frames", "18000"],
           stdout=f, stderr=sp.STDOUT, cwd=out, env=env, check=True, timeout=1200)
text = log.read_text(errors="replace")
for line in text.splitlines():
    if any(k in line for k in ("pitch test","yaw test","intro95: vehicle","race menu","editor confirmed")):
        print(line)
assert not re.search(r"\b(FORCED|STUCK|FELL)\b|deferred queue full",text)
assert re.search(r"stage=15 cart=1 disabled=f7.*stage=70 cart=0.*stage=75 cart=0.*stage=80 cart=0",text,re.S)
pitch = [float(x) for x in re.findall(r"pitch test \d+ delta=([-\d.]+)",text)]
assert len(pitch)==2 and abs(pitch[0])>.1 and abs(pitch[1])<.05, pitch
yaw = [float(x) for x in re.findall(r"yaw test \d+ delta=([-\d.]+)",text)]
assert len(yaw)==2 and abs(yaw[0])>.1 and abs(yaw[1])<.1, yaw
assert ("CTR editor confirmed" if editor else "menu=1") in text
assert ("race menu closed, MQ101 continues" if editor else "race menu closed:") in text
print(tag, "PASS; last MQ101 stage:",re.findall(r"intro95: frame=\d+ stage=(\d+)",text)[-1])
