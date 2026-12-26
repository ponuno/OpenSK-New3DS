#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
data=${1:-"/mnt/c/Program Files (x86)/Steam/steamapps/common/Skyrim/Data"}
out=build/magic88
tools=build/host/tools/oskc
mkdir -p "$out"
"$tools/osk-mesh" --bsa "$data/Skyrim - Meshes.bsa" --prefix meshes/magic/maginv \
    --prefix meshes/magic/fireballinvart --outdir "$out" --out "$out/menu_meshes.osk" --threads 4
python3 - "$out" <<'PY'
import json,sys,pathlib,re
root=pathlib.Path(sys.argv[1])
models=sorted(set(re.findall(r'meshes/magic/[a-z0-9_]+\.nif',(root/'meshes_report.json').read_text().lower())))
assert len(models)>=30,models
(root/'signs.txt').write_text('\n'.join(models)+'\n')
PY
"$tools/osk-particles" --data "$data" --menu "$out/signs.txt" --out "$out/menu_particles.osk"
