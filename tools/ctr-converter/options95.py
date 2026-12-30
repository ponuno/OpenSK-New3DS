"""Portable New 3DS options and the read-only WinForms discovery endpoint."""
import argparse
from pathlib import Path
import re
import os
import shutil
import sys

import cache95
import verify95


ROOT = Path(__file__).resolve().parents[1]
VOICE_FILES = ("voices.osk", "voices_generic.osk", "voices_quests.osk")
# Match language_archives in tools/oskc/bsa.cpp, including split localized BSAs.
CODES = dict(English="en", German="de ger", French="fr fre", Italian="it ita",
             Spanish="es spa", Polish="pl pol", Czech="cs cz", Russian="ru rus", Japanese="ja jp")
CAPS = {"Performance": (128, 256, 64), "Balanced": (256, 512, 128),
        "Quality": (512, 1024, 256)}
TEXT_LANGUAGES = (*CODES, "Chinese")


def arguments(parser):
    parser.add_argument("--profile", choices=CAPS, default="Balanced")
    parser.add_argument("--text", choices=["Auto", *TEXT_LANGUAGES], default="Auto")
    parser.add_argument("--voice", choices=["Off", "Original", *CODES], default="Off")
    parser.add_argument("--rebuild", action="store_true")
    parser.add_argument("--pvs", action="store_true", help="Precompute visibility for the five walled cities (optional, may take hours on CPU)")
    parser.add_argument("--spatial", action="store_true", help="Experimental: cluster static triangles and atlas compatible textures")
    parser.add_argument("--probes", action="store_true", help="Experimental baked interior RGB light probes")
    parser.add_argument("--terrain-batches", choices=("cut","both"), help="Experimental Tamriel static batches: prune buried faces, optionally split visible parts")
    parser.add_argument("--redo", action="append", choices=cache95.VERSIONS, default=[])


def voices(data, root):
    if os.name != "nt":
        if not shutil.which("ffmpeg") or not (root/"bin/osk-audio").is_file():
            return [], "Requires FFmpeg and bin/osk-audio"
    elif not all((root/"bin"/name).is_file() for name in ("ffmpeg.exe", "osk-audio.exe")):
        return [], "Requires bin/ffmpeg.exe and osk-audio.exe"
    archives = {p.name.lower() for p in data.glob("*") if p.is_file() and p.stat().st_size}
    if "skyrim - sounds.bsa" not in archives:
        return [], "Requires Skyrim - Sounds.bsa"
    found = ["Original"] if "skyrim - voices.bsa" in archives else []
    for language, codes in CODES.items():
        tags = [language.lower(), *(c+n for c in codes.split() for n in ("", "0", "1", "2"))]
        if any(f"skyrim - voices{sep}{tag}.bsa" in archives
               for sep in ("_", " - ", " ") for tag in tags):
            found.append(language)
    if not found:
        return [], "No supported voice archive"
    return found, ("Original = untagged Voices.bsa" if "Original" in found else "Localized voice archives detected")


def select(args, data, root, automatic):
    lang, available, source = automatic
    if args.text != "Auto":
        if args.text not in available:
            raise ValueError("Text language not installed: " + args.text)
        lang, source = args.text, "manual"
    if args.voice != "Off":
        installed, reason = voices(data, root)
        if args.voice not in installed:
            raise ValueError(f"Voice unavailable: {args.voice}. {reason}")
    return lang, available, source


def estimate(data, profile, voice):
    # Planning heuristic, not a hard free-space threshold. Source BSAs are compressed.
    def size(name):
        return (data/name).stat().st_size if (data/name).is_file() else 0
    textures = size("Skyrim - Textures.bsa")
    total = sum(size(n) for n in ("Skyrim.esm", "Update.esm", "Skyrim - Meshes.bsa",
                                  "Skyrim - Animations.bsa", "Skyrim - Interface.bsa"))
    total = 2*total + textures*{"Performance": .20, "Balanced": .45, "Quality": .90}[profile]
    return int(total + (3*1024**3 if voice != "Off" else 0) + 512*1024**2)


def probe():
    parser = argparse.ArgumentParser()
    parser.add_argument("--data", type=Path, required=True)
    data = parser.parse_args().data
    if (data/"Data/Skyrim.esm").is_file():
        data /= "Data"
    if not (data/"Skyrim.esm").is_file():
        raise ValueError("Select Skyrim LE Data")
    found, reason = voices(data, ROOT)
    strings = {p.name.lower() for p in (data/"Strings").glob("*") if p.is_file()}
    print("Text", *(lang for lang in TEXT_LANGUAGES if f"Skyrim_{lang}.strings".lower() in strings))
    print("Voice", *found)
    print("Hint", reason)
    for profile in CAPS:
        print(profile, estimate(data, profile, "Off"), estimate(data, profile, "Original"))


class Options:
    def t(self, name):
        tool = super().t(name)
        self.tools95.add(Path(tool))
        return tool

    def call(self, args, stdout=None):
        start = self.log.tell() if Path(args[0]).stem == "osk-maps" else None
        rc = super().call(args, stdout)
        if start is not None:
            with open(self.log.name, "rb") as stream:
                stream.seek(start)
                for line in stream:
                    if line.startswith(b"maps: not found in "):
                        self.missing95["textures"].add(line.rsplit(b": ", 1)[-1].decode("utf8", "replace").strip())
        try:
            verify95.collect(args, self.missing95)
        except (OSError, ValueError, KeyError) as error:
            if not rc:
                raise ValueError(f"Cannot read asset report: {error}") from error
        return rc

    def stage_meshes(self):
        # osk-mesh --textures does not expose caps. Keep its exact dependency list
        # before the second world pass or another mesh conversion can overwrite it.
        self.run(self.t("osk-mesh"), "--outdir", self.out, "--data", self.data,
                 "--variants", self.o("mesh_variants.txt"), *self.mesh_lists(dmdl=True),
                 "--prefix", "meshes/sky", "--prefix", "meshes/landscape/grass",
                 "--out", self.o("meshes.osk.tmp"), *self.th)
        self.publish("meshes.osk")
        lists = ("textures_referenced", "textures_needed", "worlds_textures_needed",
                 "interiors_textures_needed", "env_textures_needed", "actors_textures_referenced",
                 "player_textures_referenced", "doors_textures_needed")
        with open(self.o("world95_textures.txt"), "wb") as stream:
            for name in lists:
                path = Path(self.o(name+".txt"))
                if path.is_file() or name == "textures_referenced":
                    stream.write(path.read_bytes()+b"\n")

    def stage_textures95(self):
        base, hero, normal = CAPS[self.options95.profile]
        caps = dict(default=base, arch=base, terrain=base, foliage=base, hero=hero,
                    normal=normal, lod=min(base, 256))
        self.run(self.t("osk-tex"), "--outdir", self.out, "--data", self.data,
                 "--list", self.o("world95_textures.txt"), "--out", self.o("textures.osk.tmp"),
                 *(arg for k, v in caps.items() for arg in ("--cap", f"{k}={v}")), *self.th)
        self.publish("textures.osk")

    def stage_voices95(self):
        voice = self.options95.voice
        args = [self.t("osk-audio"), "--data", self.data, "--out", self.out, "--ffmpeg", self.ffmpeg]
        if voice != "Original":
            args.extend(("--lang", voice))
        self.run(*args, "--only", "voices")
        if not re.search(r"^voices\.osk: [1-9]\d* files", Path(self.o("audio_report.txt")).read_text(
                encoding="utf8", errors="replace"), re.M):
            raise ValueError("No dialogue decoded from the selected archives")
        self.run(*args, "--slice-voices", "--records", self.o("records.osk"),
                 "--actor-records", self.o("actor_records.osk"), "--exclude-pak", self.o("voices.osk"),
                 "--quest-pak", "voices_quests.osk")


def convert(c, stages, args, vita):
    c.options95 = args
    os.environ["OSK_CTR_PROFILE"] = args.profile
    c.ffmpeg = (Path(c.bin)/"ffmpeg.exe").as_posix() if os.name=="nt" else shutil.which("ffmpeg")
    if not c.ffmpeg:
        raise ValueError("Install FFmpeg and add it to PATH.")
    stages = list(stages)
    if not any(name == "world" for name, _ in stages):
        stages.append(("world", c.stage_full_world))
    stages.insert(next(i for i, (n, _) in enumerate(stages) if n == "world")+1,
                  ("textures", c.stage_textures95))
    if args.terrain_batches or "buried167" in args.redo:
        import buried167
        after_light = next(i for i, (n, _) in enumerate(stages) if n=="light95")+1
        stages.insert(after_light, ("buried167", lambda: buried167.bake(c.out,c.echo,args.terrain_batches!="cut")))
    if args.spatial or "spatial" in args.redo:
        import spatial165
        after_maps = next(i for i, (n, _) in enumerate(stages) if n == "maps")+1
        stages.insert(after_maps, ("spatial", lambda: spatial165.bake(c.out, c.echo)))
    if args.voice != "Off":
        stages.append(("voices", c.stage_voices95))
    if args.probes or "probes168" in args.redo:
        import probes168
        stages.append(("probes168",lambda: probes168.bake(c.out,c.echo)))
    if args.pvs or "pvs" in args.redo:
        stages.append(("pvs", c.stage_pvs))
    message = f"Profile: {args.profile}; text: {c.lang}; voice: {args.voice}"
    c.echo(message)
    print(message, flush=True)
    try:
        cache95.run(c, stages, args, {**vita.STAGE_FORMAT, **getattr(vita, "CTR_STAGE_FORMAT", {})})
    except vita.StageFail as error:
        raise ValueError(f"Conversion failed. Details: {c.log.name}") from error
    optional = list(VOICE_FILES) if args.voice != "Off" else []
    if args.probes or "probes168" in args.redo:
        optional.append("probes168.bin")
    if args.pvs or "pvs" in args.redo:
        optional.append("pvs.osk")
    return optional


def publish(out, work, names):
    target = out/"OpenSK"
    target.mkdir(exist_ok=True)
    for name in names:
        path = work/name
        if path.stat().st_size > 0xffffffff:
            raise ValueError("File exceeds the FAT32 limit: " + name)
        if not path.stat().st_size:
            raise ValueError("Empty file: " + name)
    checksums = verify95.sha_many(work/name for name in names)
    manifest = dict(zip(names, checksums))
    for name, checksum in manifest.items():
        (work/name).replace(target/name)
        print(checksum, name, flush=True)
    # Remove only previously managed optional outputs.
    if (out/"OpenSK.sha256").exists():
        try:
            previous = verify95.entries(out)
        except ValueError:
            previous = {}
        for name in (*VOICE_FILES, "letters.osk", "pvs.osk", "probes168.bin"):
            if name in previous and name not in manifest:
                (target/name).unlink(missing_ok=True)
    verify95.write(out/"OpenSK.sha256", "".join(f"{h}  {n}\n" for n,h in manifest.items()))
    verify95.verify(out, manifest)


if __name__ == "__main__":
    try:
        probe()
    except (OSError, ValueError) as error:
        sys.exit(f"Error: {error}")
