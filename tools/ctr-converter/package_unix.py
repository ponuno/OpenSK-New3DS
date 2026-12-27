"""Prepare a self-contained native source tree and share Windows' stage lists."""
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile

root = Path(__file__).resolve().parents[2]
here = Path(__file__).resolve().parent
dest = root/"build/unix125"
src = dest/"src"


def prepare():
    subprocess.run([sys.executable, here/"package93.py", "--prepare"], check=True)
    for folder in ("scripts", "lists", "licenses"):
        shutil.rmtree(dest/folder, ignore_errors=True)
    prepared = root/"build/portable93"
    for folder, pattern in (("scripts", "**/*.py"), ("lists", "*.txt")):
        for path in (prepared/folder).glob(pattern):
            if path.name == "combined58.txt":
                continue
            target = dest/path.relative_to(prepared)
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, target)
    (dest/"licenses").mkdir()
    shutil.copyfile(root/"third_party/meshoptimizer/LICENSE.md", dest/"licenses/meshoptimizer.md")
    shutil.copyfile(root/"LICENSE", dest/"LICENSE")
    shutil.copyfile(here/"unix/gui.py", dest/"scripts/gui.py")
    shutil.copyfile(here/"unix/OpenSK", dest/"OpenSK")
    (dest/"OpenSK").chmod(0o755)
    shutil.rmtree(src, ignore_errors=True)
    src.mkdir()
    shutil.copyfile(here/"unix/CMakeLists.txt", src/"CMakeLists.txt")
    patterns = ["tools/oskc/*."+ext for ext in ("cpp", "inc", "h")]
    patterns += ["shared/include/osk/*.h", "third_party/meshoptimizer/src/*.cpp",
                 "third_party/meshoptimizer/src/*.h", "engine/game/collision.c", "engine/game/collision.h",
                 "engine/game/game_math.h", "engine/gfx/gfx_actorshade.h", "engine/shaders/shader_abi.h",
                 "tools/oskview/png_io.h", "tools/oskview/pak_view.h", "tools/common/pak_writer.h",
                 "engine/app/ctr/maps.cpp", "engine/app/ctr/skin95.h", "tools/ctr-converter/options95.h",
                 "tools/ctr-converter/light95.cpp", "tools/ctr-converter/skin95.cpp"]
    patterns += ["engine/world/world_prop_ambush.h", "engine/audio/adpcm.h", "engine/anim/anim.h",
                 "engine/anim/anim_format_inc.h", "engine/anim/anim.c", "engine/core/neon_cmp.h",
                 "third_party/stb/stb_truetype.h"]
    patterns += [f"engine/gfx/ctr/{n}.h" for n in ("scene","river","npc","talk","journal","horizon")]
    for pattern in patterns:
        for path in root.glob(pattern):
            target = src/path.relative_to(root)
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, target)
    main = (src/"tools/oskc/main_ctr.cpp").read_text(encoding="utf8")
    prefix = main[:main.index("static bool portraits=false;")]
    sig = "static Texture convert(const BsaArchive &archive, const std::string &name, u32 limit = 128) {"
    assert prefix.count(sig) == 1
    (src/"engine/app/ctr/.maps_ctr_prefix.inc").write_text(
        '#include "options95.h"\n'+prefix.replace(sig, sig+"\n    limit = map_limit95(name);"), encoding="utf8")


def package():
    tools = sorted(p for p in (dest/"bin").glob("osk-*") if p.name != "osk-sunshade")
    if len(tools) != 44 or any(not p.read_bytes().startswith(b"\x7fELF\x02\x01") or
                               p.read_bytes()[18:20] != b"\x3e\x00" for p in tools):
        sys.exit("Build and install the 44 Linux x86-64 tools first.")
    common = [dest/"OpenSK", dest/"LICENSE", here/"unix/README.md"]
    for folder in ("scripts", "lists", "licenses", "src"):
        common.extend(p for p in sorted((dest/folder).rglob("*")) if p.is_file()
                      and p.suffix in {".py", ".txt", ".md", ".cpp", ".h", ".c", ".inc"})
    for name, files in (("Linux-x64", common+tools), ("macOS-source", common)):
        archive = dest.parent/f"OpenSK-3DS-{name}.tar.gz"
        with tarfile.open(archive, "w:gz") as tar:
            for path in files:
                if path.is_symlink():
                    raise ValueError(path)
                rel = path.relative_to(dest) if path.is_relative_to(dest) else Path(path.name)
                info = tar.gettarinfo(str(path), "OpenSK-3DS/"+rel.as_posix())
                info.uid = info.gid = 0
                info.uname = info.gname = ""
                info.mode = 0o755 if rel.parts[0] in ("bin", "OpenSK") else 0o644
                with path.open("rb") as stream:
                    tar.addfile(info, stream)
        print(archive, archive.stat().st_size)


if __name__ == "__main__":
    if sys.argv[1:] == ["--pack"]:
        package()
    else:
        prepare()
