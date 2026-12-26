#!/usr/bin/env python3
"""Stand-in for engine/app/ctr/convert93.py, used only by the GUI selftest.

It speaks the same command line and prints the same shape of output as the
real backend, but reads no Skyrim files and writes only tiny placeholder files
inside the temporary test output folder.  CTR_FAKE_MODE selects success,
check, error, hang or slow behaviour.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import time

ORDER = ("core", "effects", "maps", "ui", "title", "package")
CORE_NAMES = ("records.osk", "actor_records.osk", "ui_records.osk")
PACK_NAMES = ("sky.osk", "anims.osk", "particles.osk")
UI_NAMES = tuple("movie%02d.oswz" % i for i in range(1, 25))


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def dump_args(args, out, stages):
    target = os.environ.get("CTR_FAKE_ARGS_FILE")
    if not target:
        return
    Path(target).write_text(json.dumps({
        "data": str(args.data),
        "output": str(out),
        "stages_raw": args.stages,
        "stages": stages,
        "check": bool(args.check),
        "cwd": os.getcwd(),
        "argv": sys.argv[1:],
    }, ensure_ascii=False, indent=2), encoding="utf8")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--data", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--stages", required=True)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    out = args.output.resolve()
    selected = set(args.stages.split(",")) if args.stages else set()
    unknown = selected - set(ORDER)
    stages = [s for s in ORDER if s in selected]
    dump_args(args, out, stages)
    mode = os.environ.get("CTR_FAKE_MODE", "success")
    delay = float(os.environ.get("CTR_FAKE_DELAY", "0.04"))
    print("Skyrim LE:", args.data, "→", out / "OpenSK58", flush=True)
    if unknown:
        print("Ошибка: Неизвестный этап: " + args.stages, file=sys.stderr, flush=True)
        return 1
    if mode == "check":
        if os.environ.get("CTR_FAKE_CHECK_BAD"):
            print("Ошибка: Проверка не пройдена: нет файла Skyrim - Interface.bsa", file=sys.stderr, flush=True)
            return 1
        print("Проверка пройдена:", args.stages, flush=True)
        return 0
    if mode == "hang":
        print("[1/%d] %s" % (max(1, len(stages)), stages[0] if stages else "core"), flush=True)
        child = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(120)"])
        pidfile = os.environ.get("CTR_FAKE_CHILD_PID")
        if pidfile:
            Path(pidfile).write_text(str(child.pid), encoding="ascii")
        print("  тестовый этап выполняется, ожидание отмены…", flush=True)
        deadline = time.time() + 120
        while time.time() < deadline:
            time.sleep(0.2)
            print("  …ожидание отмены", flush=True)
        return 0
    work = out / ".ctr93-work"
    target = out / "OpenSK58"
    source = work / "source.txt"
    if source.exists() and source.read_text(encoding="utf8") != str(args.data):
        print("Ошибка: Рабочая папка относится к другой установке Skyrim", file=sys.stderr, flush=True)
        return 1
    if not stages:
        print("Ошибка: Не выбран ни один этап", file=sys.stderr, flush=True)
        return 1
    if stages == ["package"] and not any((work / (g + ".sha256")).is_file() for g in ORDER[:-1]):
        print("Ошибка: Сначала выполните конвертацию", file=sys.stderr, flush=True)
        return 1
    work.mkdir(parents=True, exist_ok=True)
    if any(s != "package" for s in stages):
        source.write_text(str(args.data), encoding="utf8")
    if mode == "error":
        print("[1/%d] %s" % (len(stages), stages[0]), flush=True)
        print("  " + stages[0] + ": тестовый вывод перед ошибкой", flush=True)
        time.sleep(delay)
        print("Ошибка: Нет файла: build/ctr58/meshes.osk", file=sys.stderr, flush=True)
        return 1
    slow = mode == "slow"
    for i, stage in enumerate(stages, 1):
        print("[%d/%d] %s" % (i, len(stages), stage), flush=True)
        time.sleep(0.18 if slow else delay)
        if stage == "package":
            manifest = []
            for group in ORDER[:-1]:
                marker = work / (group + ".sha256")
                if not marker.is_file():
                    continue
                saved = marker.read_text(encoding="utf8").splitlines()
                for name, path in payloads(work, group):
                    sha = digest(path)
                    if ("%s  %s" % (sha, name)) not in saved:
                        print("Ошибка: Изменён файл: " + str(path), file=sys.stderr, flush=True)
                        return 1
                    manifest.append((name, path, sha))
            if not manifest:
                print("Ошибка: Нет готовых файлов", file=sys.stderr, flush=True)
                return 1
            target.mkdir(exist_ok=True)
            for name, path, sha in manifest:
                tmp = target / (name + ".partial")
                tmp.write_bytes(path.read_bytes())
                if digest(tmp) != sha:
                    print("Ошибка: Копия не совпала: " + str(tmp), file=sys.stderr, flush=True)
                    return 1
                tmp.replace(target / name)
                print(sha, name, flush=True)
                if slow:
                    time.sleep(0.03)
            (out / "OpenSK58.sha256").write_text(
                "".join("%s  %s\n" % (sha, name) for name, _, sha in manifest), encoding="utf8")
            continue
        print("  %s: тестовый вывод, файлов: %d" % (stage, len(payload_names(stage))), flush=True)
        if slow:
            time.sleep(0.35)
            print("  %s: обработка…" % stage, flush=True)
            time.sleep(0.35)
        else:
            time.sleep(delay)
        entries = []
        for name, path in payloads(work, stage):
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(("placeholder %s/%s\n" % (stage, name)).encode("utf8"))
            entries.append("%s  %s\n" % (digest(path), name))
        (work / (stage + ".sha256")).write_text("".join(entries), encoding="utf8")
    print("Готово", flush=True)
    return 0


def payload_names(stage):
    if stage == "core":
        return CORE_NAMES
    if stage == "effects":
        return PACK_NAMES
    if stage == "maps":
        return ("maps58.bin", "maps58.idx")
    if stage == "ui":
        return UI_NAMES
    if stage == "title":
        return ("title93.bin",)
    return ()


def payloads(work, stage):
    if stage == "core":
        return [(n, work / "core" / n) for n in CORE_NAMES]
    if stage == "effects":
        return [(n, work / "packs" / n) for n in PACK_NAMES]
    if stage == "maps":
        return [("maps58.bin", work / "maps58.bin"), ("maps58.idx", work / "maps58.idx")]
    if stage == "ui":
        return [(n, work / "ui" / n) for n in UI_NAMES]
    if stage == "title":
        return [("title93.bin", work / "title93.bin")]
    return []


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf8", line_buffering=True)
    sys.stderr.reconfigure(encoding="utf8")
    try:
        sys.exit(main())
    except (ValueError, OSError) as exc:
        print("Ошибка: " + str(exc), file=sys.stderr, flush=True)
        sys.exit(1)
