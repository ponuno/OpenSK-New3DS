"""Verify an exported folder independently of the source installation."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys


def sha(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def write(path, text):
    temp = path.with_name(path.name + ".new")
    temp.write_text(text, encoding="utf-8", newline="\n")
    temp.replace(path)


def entries(out):
    result = {}
    for line in (out/"OpenSK58.sha256").read_text(encoding="utf-8-sig").splitlines():
        match = re.fullmatch(r"([0-9a-fA-F]{64})  ([a-zA-Z0-9_.-]+)", line)
        if not match or match[2].endswith(".") or match[2].lower() in result:
            raise ValueError("Invalid or duplicate SHA-256 entry: " + line)
        result[match[2].lower()] = match[1].lower()
    if not result:
        raise ValueError("Empty SHA-256 manifest")
    return result


def verify(out, expected=None):
    manifest = entries(out)
    if expected is not None and manifest != {k.lower(): v for k, v in expected.items()}:
        raise ValueError("Published manifest differs from conversion")
    errors = []
    folder = (out/"OpenSK58").absolute()
    if folder.resolve() != folder:
        raise ValueError("Linked output folder")
    for i, (name, digest) in enumerate(manifest.items(), 1):
        print(f"[{i}/{len(manifest)}] SHA-256: {name}", flush=True)
        path = folder/name
        if path.resolve() != path or not path.is_file():
            errors.append("Missing or linked: " + name)
        elif sha(path) != digest:
            errors.append("SHA-256 mismatch: " + name)
    if errors:
        raise ValueError("\n".join(errors))
    print(f"SHA-256 verified: {len(manifest)} files")


def collect(args, missing):
    """Read native reports before scratch cleanup or another invocation overwrites them."""
    tool = Path(args[0]).stem
    if tool not in ("osk-mesh", "osk-skin", "osk-tex"):
        return
    def option(flag, default):
        return args[args.index(flag)+1] if flag in args else default
    root = Path(option("--outdir", "."))
    base = {"osk-mesh": "meshes", "osk-tex": "textures", "osk-skin": "actors"}[tool]
    prefix = Path(option("--report", root/(base+"_report")))
    if tool == "osk-skin":
        for line in prefix.with_suffix(".txt").read_text(encoding="utf8", errors="replace").splitlines():
            if line.startswith("MISSING "):
                missing["models"].add(line[8:])
        return
    reports = [(prefix, "textures" if tool == "osk-tex" else "models")]
    if "--textures" in args:
        reports.append((root/"textures_report", "textures"))
    for prefix, kind in reports:
        info = json.loads(prefix.with_suffix(".json").read_text(encoding="utf8", errors="replace"))
        missing[kind].update(info["missing"])


def report(out, stages):
    rows = []
    for kind in ("models", "textures"):
        items = sorted({item for stage in stages.values() for item in stage[kind]})
        summary = f"Missing {kind}: {len(items)}"
        rows.extend([summary, *items, ""])
        print(summary)
    write(out/"missing-assets.txt", "\n".join(rows))


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf8")
    sys.stderr.reconfigure(encoding="utf8")
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, required=True)
    try:
        verify(parser.parse_args().output.resolve())
    except (OSError, ValueError) as error:
        sys.exit(f"Error: {error}")
