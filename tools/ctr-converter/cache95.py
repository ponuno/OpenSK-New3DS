"""One committed checkpoint per stage. Work files never alias the cache."""
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import shutil

from verify95 import WORKERS, copy_sha, sha, sha_many, write, report


VERSIONS = dict(core=1, motion=2, actors=1, effects=1, maps=2, ui=6, etc1=1, probes168=1,
                world=1, textures=1, voices=1, skin95=1, light95=1, fx95=1, audio=1, pvs=2, spatial=1, buried167=1)
DEPENDENCIES = dict(actors=("core", "motion"), effects=("actors", "motion"), probes168=("world",),
                    etc1=("maps", "skin95", "effects", "ui", "textures", "light95"),
                    world=("core", "motion", "actors", "effects"),
                    textures=("world",), maps=("world", "effects"),
                    ui=("core", "maps", "actors"), voices=("core",),
                    skin95=("motion", "actors"), light95=("world",), fx95=("maps", "effects"),
                    audio=("core",), pvs=("world", "light95"), spatial=("maps", "light95"), buried167=("world","light95"))
FORMAT_GROUPS = dict(etc1="", core="records questai env doors", motion="anims horses werewolf killmoves tails player chargen",
                      actors="actors", effects="effects", maps="worldmap ctr_horizon ctr_sky ctr_detail", ui="ui ctr_radar", probes168="world",
                     world="world world2 meshes waters lodblk collision physics navmesh scripts worldmap",
                     textures="meshes", voices="audio voices", skin95="player actors",
                      light95="world world2 meshes ctr_contact", fx95="effects", audio="audio", pvs="pvs", spatial="meshes", buried167="world meshes")
# Replacements can have the same size and timestamp as the base archives.
OVERLAYS = {
    "buried167": ("world_tamriel_batched.osk",),
    "spatial": ("meshes.osk", "maps58.idx", "maps58.bin"),
    "skin95": ("actors.osk", "actors_npc.osk", "player_skin.osk", "bows.osk", "wardrobe.osk"),
    "light95": ("meshes.osk", "world_tamriel.osk", "world_tamriel_batched.osk", "worlds.osk"),
}


def digest(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True).encode()).hexdigest()


@contextmanager
def workspace(out):
    root = out/".opensk95"
    if root.resolve() != root:
        raise ValueError("Linked cache directory")
    root.mkdir(exist_ok=True)
    with (root/"lock").open("a+b") as lock:
        try:
            if os.name == "nt":
                import msvcrt
                msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
            else:
                import fcntl
                fcntl.flock(lock, fcntl.LOCK_NB | fcntl.LOCK_EX)
        except OSError as exc:
            raise ValueError("Another conversion is using this output folder") from exc
        work = root/"work"
        if work.exists():
            shutil.rmtree(work)
        work.mkdir()
        try:
            yield work
        finally:
            shutil.rmtree(work, ignore_errors=True)


def sources(data, root, need_voice=True):
    # Hash contents, including loose overrides. Do not rely on archive mtimes.
    common, voice, text = {}, {}, {}
    jobs = []
    for path in data.rglob("*"):
        if not path.is_file():
            continue
        rel = path.relative_to(data).as_posix().lower()
        if rel.startswith("skyrim - voices"):
            if not need_voice:
                continue
            group = voice
        else:
            group = text if rel.startswith("strings/") else common
        jobs.append((rel, group, path))
    for folder in ("lists", "scripts"):
        for path in (root/folder).rglob("*"):
            if (path.is_file() and "__pycache__" not in path.parts
                    and path.name not in ("skin95.py", "fx95.py", "maps110.py")):
                jobs.append(("package/"+path.relative_to(root).as_posix(), common, path))
    # Keep the same content digests; hashing independent files in parallel only
    # shortens the wait before the first stage starts.
    values = sha_many(job[2] for job in jobs)
    for (key, group, _), value in zip(jobs, values):
        group[key] = value
    return digest(common), digest(voice), digest(text)


def snapshot(work):
    # build_maps scans scratch texture lists too (notably effects).
    files = set(work.iterdir()) | set(work.glob("logs/*")) | set(work.rglob("*.txt"))
    result = {}
    for path in files:
        if path.is_file():
            s = path.stat()
            result[path.relative_to(work).as_posix()] = (s.st_size, s.st_mtime_ns, s.st_ino)
    return result


def restore(folder, key, work, binary):
    try:
        record = json.loads((folder/"checkpoint.json").read_text(encoding="utf8"))
        if record["key"] != key or not record["files"]:
            return None
        if not set(OVERLAYS.get(folder.name, ())).issubset(record["files"]):
            return None
        for name, value in record["tools"].items():
            if Path(name).name != name or sha(binary/name) != value:
                return None
        for name, value in record["files"].items():
            path = folder/"files"/name
            if (Path(name).anchor or ".." in Path(name).parts or ":" in name or
                    path.resolve() != path):
                return None
        for kind in ("models", "textures"):
            if not isinstance(record["missing"][kind], list):
                return None
    except (OSError, KeyError, TypeError, ValueError, AttributeError):
        return None
    # Verify and copy each cached file in the same read pass. Temporary copies
    # keep the work folder untouched until every file matches its checksum.
    names = list(record["files"])
    def cached_size(name):
        try:
            return (folder/"files"/name).stat().st_size
        except OSError:
            return -1
    names.sort(key=cached_size, reverse=True)
    def prepare(name):
        target = work/name
        target.parent.mkdir(parents=True, exist_ok=True)
        temp = target.with_name(target.name + ".opensk-restore")
        try:
            if copy_sha(folder/"files"/name, temp) != record["files"][name]:
                raise ValueError("Cached file changed: " + name)
            return temp, target
        except BaseException:
            try:
                temp.unlink(missing_ok=True)
            except OSError:
                pass
            raise
    prepared = []
    pool = ThreadPoolExecutor(max_workers=WORKERS)
    try:
        futures = [pool.submit(prepare, name) for name in names]
        for future in futures:
            try:
                prepared.append(future.result())
            except Exception:
                for pending in futures:
                    pending.cancel()
                for done in futures:
                    if done.cancelled():
                        continue
                    try:
                        temp, _ = done.result()
                        temp.unlink(missing_ok=True)
                    except Exception:
                        pass
                return None
    finally:
        pool.shutdown(wait=True)
    for temp, target in prepared:
        temp.replace(target)
    return record


def save(folder, key, work, before, converter):
    if folder.exists():
        shutil.rmtree(folder)
    (folder/"files/logs").mkdir(parents=True)
    changes = [name for name, stamp in snapshot(work).items()
               if name in OVERLAYS.get(folder.name, ()) or before.get(name) != stamp]
    changes.sort(key=lambda name: (work/name).stat().st_size, reverse=True)
    def commit(name):
        copy = folder/"files"/name
        copy.parent.mkdir(parents=True, exist_ok=True)
        return name, copy_sha(work/name, copy)
    files = {}
    if changes:
        with ThreadPoolExecutor(max_workers=WORKERS) as pool:
            for name, value in pool.map(commit, changes):
                files[name] = value
    record = dict(key=key, files=files, tools={p.name: sha(p) for p in converter.tools95},
                  missing={k: sorted(v) for k, v in converter.missing95.items()})
    write(folder/"checkpoint.json", json.dumps(record))
    return record


def run(converter, stages, options, formats):
    work = Path(converter.out)
    root = Path(converter.bin).parent
    out = work.parents[1]
    print("Checking source and converter SHA-256…", flush=True)
    common, voice, text = sources(Path(converter.data), root,
                                  any(name == "voices" for name, _ in stages))
    stamps, reports = {}, {}
    forced = set(options.redo)
    if forced.difference(dict(stages)):
        raise ValueError("Unavailable rebuild stage: " + ", ".join(forced.difference(dict(stages))))
    for i, (name, stage) in enumerate(stages, 1):
        print(f"[{i}/{len(stages)+1}] {name}", flush=True)
        deps = DEPENDENCIES.get(name, ())
        if name in ("maps","etc1","pvs","ui") and "buried167" in stamps:
            deps += ("buried167",)
        if name in ("etc1", "fx95", "pvs", "ui") and "spatial" in stamps:
            deps += ("spatial",)
        versions = {s: formats.get(s, 1) for s in FORMAT_GROUPS[name].split()}
        inputs = [common, VERSIONS[name], versions, {d: stamps[d] for d in deps}]
        if name in ("core", "ui", "world", "audio"):
            inputs.extend((converter.lang, text))
        if name in ("textures", "maps", "skin95", "light95", "fx95"):
            inputs.append(options.profile)
        if name=="buried167":
            inputs.append(options.terrain_batches or "both")
        if name in ("skin95", "fx95", "buried167", "probes168"):
            inputs.append(sha(Path(__file__).with_name(name+".py")))
        if name == "etc1":
            inputs.append(sha(Path(__file__).with_name("maps110.py")))
        if name == "pvs":
            inputs.append(os.environ.get("OSK_PVS_WORLDS"))
        if name == "fx95":
            import fx95
            inputs.append(fx95.STAGE_FORMAT)
            inputs.extend(sha(work/p) for p in ("maps58.bin", "maps58.idx", "particles.osk"))
        if name == "voices":
            inputs.extend((voice, options.voice, sha(Path(converter.ffmpeg))))
        if name == "audio":
            inputs.append(sha(Path(converter.ffmpeg)))
        key = digest(inputs)
        folder = work.parent/name
        record = None
        if not options.rebuild and name not in forced:
            record = restore(folder, key, work, Path(converter.bin))
        message = ("Reused: " if record else "Building: ") + name
        converter.echo(message)
        print(message, flush=True)
        if record is None:
            before = snapshot(work)
            converter.tools95 = set()
            converter.missing95 = dict(models=set(), textures=set())
            try:
                stage()
            except Exception:
                reports[name] = converter.missing95
                report(out, reports)
                raise
            record = save(folder, key, work, before, converter)
        stamps[name] = digest([key, record["files"]])
        reports[name] = record["missing"]
    report(out, reports)
    print(f"[{len(stages)+1}/{len(stages)+1}] package", flush=True)
