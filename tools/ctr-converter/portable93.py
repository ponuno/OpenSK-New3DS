"""Portable CTR update builder. Use the same host tools and stage code as Vita."""
import argparse
import os
from pathlib import Path
import re
import sys
import cache95
import options95

import convert_all as vita
from pack93 import CORE, PACKS
from world95 import World, WORLD, SIDE_FILES
from skin95 import stage_skin95

ROOT = Path(__file__).resolve().parents[1]
SCRIPTS = ROOT / "scripts"
LISTS = ROOT / "lists"


def ini_language(path):
    try:
        raw = path.read_bytes()
    except OSError:
        return None
    encoding = "utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"
    # LE also writes ANSI files. The key and language names are ASCII.
    general = True
    for line in raw.decode(encoding, errors="replace").splitlines():
        line = line.split(";", 1)[0].split("#", 1)[0].strip()
        if line.startswith("["):
            general = line.lower() == "[general]"
        elif general:
            match = re.fullmatch(r'''sLanguage\s*=\s*["']?([a-z]+)["']?''', line, re.I)
            if match:
                return match[1]


def select_language(data):
    available = [lang for lang in vita.LANGUAGES if vita.has_strings(str(data), lang)]
    if not available:
        raise ValueError("Game strings were not found in Data/Strings.")
    # A portable install may have its own profile. Never use an INI to
    # select a language absent from the source game.
    profiles = [data.parent/"Skyrim.ini", data/"Skyrim.ini"]
    for root in (Path.home(), *(Path(os.environ[k]) for k in ("OneDrive", "OneDriveConsumer") if os.getenv(k))):
        profiles.append(root/"Documents/My Games/Skyrim/Skyrim.ini")
    for ini in profiles:
        choice = ini_language(ini)
        if choice:
            for lang in available:
                if choice.lower() == lang.lower():
                    return lang, available, "Skyrim.ini"
    return ("Russian" if "Russian" in available else available[0]), available, "Data/Strings"


class Ctr(options95.Options, World):
    def call(self, args, stdout=None):
        args = [self.update if str(x) == self.data + "/Update.bsa" else x for x in args]
        return super().call(args, stdout)

    def stage_core(self):
        self.stage_records()
        self.stage_questai()
        self.stage_env()
        d, o = self.data, self.o
        self.run(self.t("osk-uirec"), "--data", d, "--lang", self.lang,
                 "--out", o("ui_records.osk"), "--models", o("items.txt"))
        self.run(self.t("osk-doors"), "--data", d, "--out", o("doors.osk"),
                 "--textures-needed", o("doors_textures_needed.txt"))

    def stage_motion(self):
        self.stage_anims()
        self.stage_horses()
        self.stage_werewolf()
        self.stage_killmoves()
        self.stage_tails()
        self.stage_player()
        self.stage_chargen()

    def stage_fx(self):
        # CTR stores the textures separately in a single tiled, indexed file.
        d, o = self.data, self.o
        for n in ("emittance", "snow", "effpal"):
            self.run(self.t("osk-"+n), "--data", d, "--out", o(n+".osk"))
        fx = self.read_lines(LISTS/"fx93.txt")
        self.run(self.t("osk-particles"), "--data", d, "--out", o("particles.osk"),
                 "--magic-art", o("magic.txt"), "--shader-textures", o("shader_tex.txt"),
                 "--shader-bakes", o("bakes.osk"), "--placed", o("placed.txt"), o("placed.osk"),
                 *[a for m in fx for a in ("--mesh", m)])
        art = self.read_lines(o("magic.txt")) + ["meshes/"+m for m in fx]
        extra = set(self.read_lines(LISTS/"placed93.txt"))
        self.write_lines(o("models.txt"), art + sorted(extra.difference(art)))
        self.run(self.t("osk-mesh"), "--data", d, "--outdir", self.scratch("fx"), "--list", o("models.txt"),
                 "--balls", "--out", o("fx.osk"), *self.th)
        self.run(self.t("osk-castart"), "--data", d, "--list", o("magic.txt"), "--out", o("cast.osk"))
        worn = ["meshes/actors/dragon/character assets/alduinunderskin.nif"]
        self.write_lines(o("worn.txt"), worn)
        self.write_lines(o("bodies.txt"), self.read_lines(o("actors_meshes_needed.txt")) + worn)
        self.run(self.t("osk-skin"), "--outdir", self.scratch("worn"), "--data", d, "--list",
                 o("worn.txt"), "--anims", o("anims.osk"), "--out", o("worn.osk"), *self.th)
        self.run(self.t("osk-bodyfx"), "--data", d, "--bodies", o("bodies.txt"), "--variants",
                 o("actors_variants.txt"), "--arts", o("magic.txt"), "--out", o("body.osk"))
        vita.merge_paks(o("magicfx.osk"), [o(n+".osk") for n in ("fx","placed","cast","worn","body")])

    def stage_maps(self):
        self.run(self.t("osk-ctr"), self.data, "Horizon", self.o("oct94.bin"))
        self.build_maps()
        self.run(sys.executable, SCRIPTS/"index58.py", self.o("maps58.bin"), self.o("maps58.idx"))
        self.build_land()

    def stage_interface(self):
        d, o = self.data, self.o
        self.run(self.t("osk-skillsky"), "--data", d, "--out", o("skillsky.osk"))
        with open(o("interface.txt"), "wb") as stream:
            self.run(self.t("osk-bsa"), "list", "--prefix", "interface/",
                     d+"/Skyrim - Interface.bsa", self.update, stdout=stream)
        movies = {s.split()[-1].lower() for s in self.read_lines(o("interface.txt")) if s.split()}
        movies.update(p.relative_to(d).as_posix().lower() for p in (Path(d)/"Interface").rglob("*"))
        for name in vita.UI_MOVIES:
            variants = (name+".swf","exported/"+name+".gfx",name+".gfx","exported/"+name+".swf")
            source = next((v for v in variants if "interface/"+v in movies), None)
            if not source:
                raise ValueError("Missing interface: "+name)
            fonts = ["$SkyrimBooks=18,34","$HandwrittenFont=18,30","$DaedricFont=18,34",
                     "$DragonFont=18,34","$DwemerFont=18","$FalmerFont=18","$MageScriptFont=18",
                     "$SkyrimBooks_UnreadableFont=18"] if name=="book" else []
            self.run(self.t("osk-hud"), "swf", d, source, o(name+".oswf"), *fonts, "--lang", self.lang)
        self.run(self.t("osk-oswz"), self.out, *sorted(o(m+".oswf") for m in vita.UI_MOVIES))
        self.run(self.t("osk-hud"), "bake", d, o("hud.osk"), "--lang", self.lang)
        self.run(sys.executable, SCRIPTS/"hud95.py", o("hud.osk"), o("hud95.bin"))
        self.run(self.t("osk-hud"), "bake-menus", d, o("title-menus.osk"), "--lang", self.lang)
        self.run(sys.executable, SCRIPTS/"title_dragon93.py", "--data", d, "--pack", self.out,
                 "--out", o("dragon93.png"))
        self.run(sys.executable, SCRIPTS/"title93.py", o("title-menus.osk"), self.out, self.lang)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--data", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    options95.arguments(parser)
    args = parser.parse_args()
    data, out = args.data.resolve(), args.output.resolve()
    if (data/"Data/Skyrim.esm").is_file():
        data /= "Data"
    if out.is_relative_to(data) or out.name.lower() in ("opensk","opensk58") or not out.name:
        raise ValueError("Choose a separate output folder.")
    update = next((data/x for x in ("Update.bsa","Skyrim - Update.bsa") if (data/x).is_file()), None)
    if not update:
        raise ValueError("Update.bsa was not found in the Skyrim 2011 Data folder.")
    for n in ("Skyrim.esm","Update.esm","Skyrim - Meshes.bsa","Skyrim - Textures.bsa",
              "Skyrim - Interface.bsa","Skyrim - Animations.bsa","Skyrim - Misc.bsa"):
        if not (data/n).is_file():
            raise ValueError("Missing "+n)
    lang, available, source = options95.select(args, data, ROOT, select_language(data))
    out.mkdir(parents=True, exist_ok=True)
    target = out/"OpenSK58"
    if target.resolve()!=target:
        raise ValueError("The OpenSK58 folder is a link.")
    with cache95.workspace(out) as tmp, \
            (out/"conversion.log").open("w",encoding="utf8") as log:
        c = Ctr(dict(data=data.as_posix(), out=Path(tmp).as_posix(), bin=(ROOT/"bin").as_posix(),
                     lists=LISTS.as_posix(), view=None, ffmpeg=None, lang=lang, extra_voices=False,
                     threads=str(min(5,os.cpu_count() or 1))))
        c.update, c.log = update.as_posix(), log
        c.options95 = args
        message = f"Language: {lang} ({source}); installed: {', '.join(available)}"
        c.echo(message)
        print(message, flush=True)
        Path(c.o("logs")).mkdir()
        stages = (("core",c.stage_core),("motion",c.stage_motion),("actors",c.stage_actors),
                  ("effects",c.stage_fx),("world",c.stage_full_world),
                  ("light95",c.stage_light95),("maps",c.stage_maps),
                  ("fx95",lambda: c.run(sys.executable,SCRIPTS/"fx95.py",tmp,"--profile",args.profile)),
                  ("ui",c.stage_interface),
                  ("skin95",lambda: stage_skin95(c,args.profile)))
        voice_files = options95.convert(c, stages, args, vita)
        names = [n+".osk" for n in (CORE+" "+PACKS).split()] + [m+".oswz" for m in vita.UI_MOVIES]
        (Path(tmp)/"language93.txt").write_bytes((lang+"\n").encode("ascii"))
        names += ["chargen.osk","chargen_tex.osk","skillsky.osk","hud95.bin","fx95.bin","maps58.bin","maps58.idx","oct94.bin","title93.bin","language93.txt"]
        names += [n+".osk" for n in WORLD] + SIDE_FILES
        names += voice_files
        missing = [n for n in names if not (Path(tmp)/n).is_file()]
        if missing:
            c.echo("Missing outputs: "+", ".join(missing))
            raise ValueError(f"Missing outputs: {len(missing)}. First: {missing[0]}. See {log.name}")
        options95.publish(out, Path(tmp), names)
    print("Done",flush=True)


if __name__=="__main__":
    sys.stdout.reconfigure(encoding="utf8")
    sys.stderr.reconfigure(encoding="utf8")
    try:
        main()
    except (ValueError,OSError) as exc:
        sys.exit(f"Error: {exc}")
