"""Run after motion + actors, in the disposable CTR staging directory."""
from pathlib import Path
import argparse
import subprocess
import tempfile


def stage_skin95(converter, profile="Balanced"):
    generate(Path(converter.out), converter.t("osk-skin95"), profile, converter.run)


def generate(root, exe, profile, run):
    names = ("actors.osk", "actors_npc.osk", "player_skin.osk", "bows.osk", "wardrobe.osk")
    with tempfile.TemporaryDirectory(prefix="skin95-", dir=root) as tmp:
        for name in names:
            run(str(exe), profile, str(root / name), str(Path(tmp) / name))
        for name in names:
            (Path(tmp) / name).replace(root / name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("staging", type=Path)
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--profile", default="Balanced", choices=("Performance", "Balanced", "Quality"))
    args = parser.parse_args()
    generate(args.staging, args.exe.resolve(), args.profile,
             lambda *cmd: subprocess.run(cmd, check=True))
