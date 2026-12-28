"""Compare logged rolling FPS and timing samples, not individual frame times."""
from pathlib import Path
import re
from statistics import median
import sys


def parse(path):
    stages, samples, config = {}, [], []
    for line in Path(path).read_text(errors="replace").splitlines():
        stamp = re.match(r"\[\s*([\d.]+)\] I (.*)", line)
        if not stamp:
            continue
        t, msg = float(stamp[1]), stamp[2]
        if msg.startswith(("CTR110 maps ", "CTR111 VRAM ", "CTR114 cull ", "CTR122 overlap ",
                           "CTR127 decor ", "CTR130 pin ", "CTR131 seams ", "CTR135 matrices ", "CTR135 end ",
                           "CTR138 mode ", "CTR139 unlocked ", "CTR145 mixer target ",
                           "CTR148 observed ", "CTR149 geometry ", "CTR149 jobs ", "CTR156 frames ",
                           "CTR91 GPU kicks ", "CTR157 groups ", "CTR158 submitted ", "CTR159 records ")):
            config.append(msg)
        stage = re.search(r"stage MQ101 (\d+)$", msg)
        if stage:
            stages.setdefault(int(stage[1]), t)
        if msg.startswith("CTR150 "):
            samples.extend((t, name, float(value)) for name, value in
                           re.findall(r"(overlap|join|blocked|lead) ([\d.]+)", msg))
        if msg.startswith(("CTR91 play frames ", "CTR91 profile interior 0 ", "CTR105 skin stage ", "CTR91 simulation ", "CTR140 cap ")):
            for name, value in re.findall(r"(recent|app|render|GPU|skin stage|actors|models|frame wait|pace|slept|over40|game|world|quest|combat) ([\d.]+)", msg):
                if name != "recent" or ("interior 0" in msg and float(value)>0):
                    samples.append((t, name, float(value)))
    print(path, *config, sep="\n  ")
    return stages, samples


def window(run, start, end):
    stages, samples = run
    if start not in stages or end not in stages:
        return None
    result = []
    for field in ("recent", "app", "render", "skin stage", "GPU", "actors", "models", "frame wait", "pace", "slept", "over40",
                  "overlap", "join", "blocked", "lead", "game", "world", "quest", "combat"):
        vals = [v for t, name, v in samples if stages[start] <= t < stages[end] and name == field]
        if field == "recent":
            if not vals:
                return None
            result.append(len(vals))
        result.append(median(vals) if vals else float("nan"))
    return result


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("Usage: compare_mq122.py baseline.txt candidate.txt")
    runs = [parse(p) for p in sys.argv[1:]]
    print("Early submission: GPU ms excludes early work. Worker times can overlap frame wait.")
    print("MQ101    samples    FPS      delta   app ms    render ms    skin ms    GPU ms    actors ms    models ms    wait ms    pace ms    slept %    over40 %    overlap ms    join ms    blocked ms    lead ms    game ms    world ms    quest ms    combat ms")
    for start, end in [(10,20), (20,25), (25,30), (30,40), (40,70), (70,82)]:
        a, b = [window(r, start, end) for r in runs]
        if not a or not b:
            print(f"{start}-{end}: incomplete")
            continue
        print(f"{start}-{end}    {a[0]:2}/{b[0]:2}   {a[1]:.2f}/{b[1]:.2f} {b[1]-a[1]:+.2f}",
              *(f"{x:.2f}/{y:.2f}" for x,y in zip(a[2:],b[2:])))
