"""Windows/WSL converter for the CTR port. Export to a staging directory only."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
from pack93 import payloads

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
TOOLS=ROOT/"build/host/tools/oskc"
STAGES=("core","effects","maps","ui","title","package")
sys.path.insert(0,str(ROOT/"scripts"))
from convert_all import UI_MOVIES

def linux(*args, capture=False):
    cmd=["wsl.exe","--exec"] if os.name=="nt" else []
    return subprocess.run(cmd+list(map(str,args)),cwd=ROOT,check=True,
                          stdout=subprocess.PIPE if capture else None).stdout

def unix(p):
    if os.name!="nt":
        return str(p)
    if len(p.drive)!=2 or p.drive[1]!=":":
        raise ValueError(f"Выберите локальный диск: {p}")
    return "/mnt/"+p.drive[0].lower()+p.as_posix()[2:]

def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f,"sha256").hexdigest()

def require(p):
    if not p.is_file() or not p.stat().st_size:
        raise ValueError(f"Нет файла: {p}")
    return p

def ui(data,folder):
    folder.mkdir(exist_ok=True)
    d=unix(data)
    archives=[d+"/Skyrim - Interface.bsa"]
    for update in ("Update.bsa","Skyrim - Update.bsa"):
        if (data/update).is_file():
            archives.append(d+"/"+update)
            break
    raw=linux(unix(TOOLS/"osk-bsa"),"list","--prefix","interface/",*archives,capture=True)
    movies={s.split()[-1].lower() for s in raw.decode(errors="replace").splitlines() if s.split()}
    movies.update(p.relative_to(data).as_posix().lower() for p in (data/"Interface").rglob("*") if p.is_file())
    generated=[]
    for name in UI_MOVIES:
        candidates=(name+".swf","exported/"+name+".gfx",name+".gfx","exported/"+name+".swf")
        src=next((x for x in candidates if "interface/"+x in movies),None)
        if not src:
            raise ValueError("Нет интерфейса: "+name)
        fonts=[]
        if name=="book":
            fonts=["$SkyrimBooks=18,34","$HandwrittenFont=18,30","$DaedricFont=18,34","$DragonFont=18,34",
                   "$DwemerFont=18","$FalmerFont=18","$MageScriptFont=18","$SkyrimBooks_UnreadableFont=18"]
        generated.append(unix(folder/(name+".oswf")))
        linux(unix(TOOLS/"osk-hud"),"swf",d,src,generated[-1],*fonts,"--lang","Russian")
    linux(unix(TOOLS/"osk-oswz"),unix(folder),*generated)

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--data",type=Path,required=True)
    parser.add_argument("--output",type=Path,required=True)
    parser.add_argument("--stages",required=True)
    parser.add_argument("--check",action="store_true")
    args=parser.parse_args()
    data=args.data.resolve()
    if (data/"Data/Skyrim.esm").is_file():
        data=data/"Data"
    output=args.output.resolve()
    if output.is_relative_to(data) or output.name.lower() in ("opensk58","opensk") or output==Path(output.anchor):
        raise ValueError("Выберите отдельную рабочую папку вне игры и установленного порта")
    work=output/".ctr93-work"
    target=output/"OpenSK58"
    selected=set(args.stages.split(","))
    if not selected.issubset(STAGES):
        raise ValueError("Неизвестный этап: "+args.stages)
    files=payloads(work)
    files["ui"]={m+".oswz":work/"ui"/(m+".oswz") for m in UI_MOVIES}
    files["ui"]["hud95.bin"]=work/"ui"/"hud95.bin"
    require(data/"Skyrim.esm")
    d=unix(data)
    w=unix(work)
    if selected-{"package"}:
        linux("test","-r",d+"/Skyrim.esm")
    if "title" in selected:
        import PIL, numpy
        for n in ("Meshes","Textures"):
            require(data/f"Skyrim - {n}.bsa")
    if selected & {"title","ui"}:
        require(data/"Skyrim - Interface.bsa")
        require(TOOLS/"osk-hud")
    if "ui" in selected:
        require(TOOLS/"osk-oswz")
        require(TOOLS/"osk-bsa")
    if "core" in selected:
        require(ROOT/"build/ctr58/combined58.txt")
        require(ROOT/"build/ctr45/interiors.osk")
    if "effects" in selected:
        require(ROOT/"build/ctr58/meshes.osk")
        require(data/"Skyrim - Animations.bsa")
    if "maps" in selected:
        require(TOOLS/"osk-ctr")
        require(data/"Skyrim - Meshes.bsa")
        require(data/"Skyrim - Textures.bsa")
        require(ROOT/"build/ctr51/osk-maps")
        require(ROOT/"build/ctr92/list92.txt")
    def marker(stage):
        return work/(stage+".sha256")
    for stage,dep in (("effects","core"),("maps","effects")):
        if stage in selected and dep not in selected:
            require(marker(dep))
    if selected=={"package"} and not any(marker(s).exists() for s in files):
        raise ValueError("Сначала выполните конвертацию")
    if (work/"source.txt").exists() and (work/"source.txt").read_text(encoding="utf8")!=str(data):
        raise ValueError("Рабочая папка относится к другой установке Skyrim")
    print("Skyrim LE:",data,"→",target,flush=True)
    if args.check:
        print("Проверка пройдена:",args.stages)
        return
    work.mkdir(parents=True,exist_ok=True)
    (work/"source.txt").write_text(str(data),encoding="utf8")
    stages=[s for s in STAGES if s in selected]
    for i,stage in enumerate(stages,1):
        print(f"[{i}/{len(stages)}] {stage}",flush=True)
        if stage=="package":
            manifest=[]
            for group,entries in files.items():
                if not marker(group).is_file():
                    continue
                saved=marker(group).read_text().splitlines()
                for name,p in entries.items():
                    sha=digest(require(p))
                    if f"{sha}  {name}" not in saved:
                        raise ValueError(f"Изменён файл: {p}")
                    manifest.append((name,p,sha))
            if not manifest:
                raise ValueError("Нет готовых файлов")
            target.mkdir(exist_ok=True)
            for name,p,sha in manifest:
                tmp=target/(name+".partial")
                shutil.copyfile(p,tmp)
                if digest(tmp)!=sha:
                    raise IOError(tmp)
                tmp.replace(target/name)
                print(sha,name,flush=True)
            (output/"OpenSK58.sha256").write_text("".join(f"{sha}  {name}\n" for name,_,sha in manifest))
            continue
        marker(stage).unlink(missing_ok=True)
        if stage=="core":
            linux("bash","engine/app/ctr/core93.sh",d,w+"/core")
        elif stage=="effects":
            linux("bash","engine/app/ctr/effects92.sh",d,w+"/packs",w+"/work",w+"/core")
        elif stage=="maps":
            linux(unix(TOOLS/"osk-ctr"),d,"Horizon",w+"/oct94.bin")
            linux("bash","engine/app/ctr/maps93.sh",d,w)
        elif stage=="ui":
            ui(data,work/"ui")
            atlas=work/"hud.osk"
            linux(unix(TOOLS/"osk-hud"),"bake",d,unix(atlas),"--lang","Russian")
            subprocess.run([sys.executable,HERE/"hud95.py",atlas,work/"ui"/"hud95.bin"],check=True)
        elif stage=="title":
            atlas=work/"title-menus.osk"
            linux(unix(TOOLS/"osk-hud"),"bake-menus",d,unix(atlas),"--lang","Russian")
            subprocess.run([sys.executable,HERE/"title_dragon93.py","--data",data,"--pack",work,
                            "--out",work/"dragon93.png"],check=True)
            subprocess.run([sys.executable,HERE/"title93.py",atlas,work],check=True)
        marker(stage).write_text("".join(f"{digest(require(p))}  {name}\n" for name,p in files[stage].items()))
    print("Готово",flush=True)

if __name__=="__main__":
    sys.stdout.reconfigure(encoding="utf8",line_buffering=True)
    sys.stderr.reconfigure(encoding="utf8")
    try:
        main()
    except (ValueError,OSError,subprocess.CalledProcessError,ImportError) as e:
        sys.exit(f"Ошибка: {e}")
