"""Run the lab in a dedicated portable Azahar installation on Windows."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

OUT = Path(__file__).resolve().parents[4] / "build/ctr-maestro"
PROFILES = ("controls", "matrix", "bench", "all")
SHADERS = ("fixed", "point", "variable", "all")
LAB2 = ("check", "area", "cache", "length", "burst", "grass", "switch", "all", "remaining")
LAB3 = ("all", "grass", "canopy", "particles", "ribbon", "terrain", "check", "opaque", "cutout")
LAB4 = ("probe", "check", "cull", "lod", "all")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=Path(r"C:\Program Files\Azahar\azahar.exe"))
    parser.add_argument("--profile", choices=PROFILES, default="controls")
    parser.add_argument("--shader", choices=SHADERS, default="all")
    parser.add_argument("--repeats", type=int, choices=range(1, 11), default=1)
    parser.add_argument("--timeout", type=int, default=240)
    series = parser.add_mutually_exclusive_group()
    series.add_argument("--lab2", choices=LAB2)
    series.add_argument("--lab3", choices=LAB3)
    series.add_argument("--lab4", choices=LAB4)
    series.add_argument("--lab5", action="store_true")
    series.add_argument("--lab6", action="store_true")
    args = parser.parse_args()
    if os.name != "nt":
        parser.error("Use Windows Python for Azahar, WSL for build.sh")
    suffix = next((str(i) for i in range(2,7) if getattr(args,f"lab{i}")), "")
    if suffix and (args.profile != "controls" or args.shader != "all" or args.repeats != 1):
        parser.error("Labs 2–6 select their own shaders and repeat count")
    image = OUT / f"lab{suffix}.3dsx"
    if not image.is_file() or not args.exe.is_file():
        parser.error("Build lab.3dsx and specify the installed Azahar executable")
    digest = hashlib.sha256(args.exe.read_bytes()).hexdigest()
    root = OUT / ("azahar-" + digest[:12])
    if not root.exists():
        shutil.copytree(args.exe.parent, root, ignore=shutil.ignore_patterns("user", "tests.exe", "uninst.exe"))
    user = root / "user"
    sd = user / "sdmc" / f"OpenSK-Lab{suffix}"
    sd.mkdir(parents=True, exist_ok=True)
    (user / "config").mkdir(exist_ok=True)
    lock = root / "running.lock"
    with lock.open("x") as f:
        f.write(str(os.getpid()))
    trigger = sd / "once.txt"
    proc = None
    own_trigger = False
    try:
        (user / "config/qt-config.ini").write_text(
            "[Miscellaneous]\ncheck_for_update_on_start\\default=false\ncheck_for_update_on_start=false\n"
            "[UI]\nfirstStart\\default=false\nfirstStart=false\nconfirmClose\\default=false\nconfirmClose=false\n"
            "[Audio]\nvolume\\default=false\nvolume=0\n", encoding="ascii")
        previous = set(sd.glob("run-*"))
        with trigger.open("x", encoding="ascii") as f:
            own_trigger = True
            if args.lab5 or args.lab6:
                f.write("all\n")
            elif args.lab4:
                f.write(f"{LAB4.index(args.lab4)}\n")
            elif args.lab3:
                f.write(f"{LAB3.index(args.lab3)}\n")
            elif args.lab2:
                f.write(f"{LAB2.index(args.lab2)}\n")
            else:
                f.write(f"{PROFILES.index(args.profile)} {SHADERS.index(args.shader)} {args.repeats}\n")
        proc = subprocess.Popen([root / args.exe.name, image], cwd=root)
        deadline = time.monotonic() + args.timeout
        while True:
            new = set(sd.glob("run-*")) - previous
            if len(new) > 1:
                raise RuntimeError("Ambiguous run directories")
            run = next(iter(new), None)
            if run and (run / "events.csv").exists():
                try:
                    text = (run / "events.csv").read_text(encoding="ascii")
                except PermissionError:
                    text = ""
                if "\nend," in text and text.endswith("\n"):
                    break
            if proc.poll() is not None or time.monotonic() > deadline:
                raise RuntimeError(f"No final record. Inspect {run or sd} and {user / 'log'}")
            time.sleep(.25)
    finally:
        if proc and proc.poll() is None:
            proc.terminate()
            proc.wait(timeout=15)
        if own_trigger:
            trigger.unlink(missing_ok=True)
        lock.unlink()
    (run / "origin.txt").write_text(
        f"Azahar exe SHA256 {digest}\n3DSX SHA256 {hashlib.sha256(image.read_bytes()).hexdigest()}\n",
        encoding="ascii")
    print(run, flush=True)
    return subprocess.call([sys.executable, Path(__file__).with_name(f"report{suffix}.py"), run])


if __name__ == "__main__":
    sys.exit(main())
