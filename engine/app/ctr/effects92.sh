#!/usr/bin/env bash
# Test 93 (CTR v1.1.1): regenerate the optional animation / actor / effect
# paks used by the CTR renderer, following the upstream scripts/convert_all.py
# stages env, anims, horses, werewolf, killmoves, tails, player, actors and
# effects. Outputs stay in build/ctr93/packs; earlier build directories are
# read-only inputs. Run under WSL/Linux from the repository root.
set -euo pipefail
cd "$(dirname "$0")/../../.."
root=$(pwd)
data=${1:-"/mnt/c/Program Files (x86)/Steam/steamapps/common/Skyrim/Data"}
out=${2:-build/ctr93/packs}
work=${3:-build/ctr93/work}
tools=build/host/tools/oskc
shared=${4:-build/ctr93/core}
anim="$data/Skyrim - Animations.bsa"
mesh_bsa="$data/Skyrim - Meshes.bsa"
update="$data/Update.bsa"
[[ -f "$update" ]] || update="$data/Skyrim - Update.bsa"
base_meshes=build/ctr58/meshes.osk
mkdir -p "$out" "$work/lists" "$work/env" "$work/skyfx" "$work/horses" \
    "$work/werewolf" "$work/killmoves" "$work/player/bows" "$work/actors" \
    "$work/actors_npc" "$work/actors_static" "$work/magicfx" "$work/effects_worn"

need() { [[ -e $1 ]] || { echo "effects92: missing $1" >&2; exit 1; }; }
for t in osk-anim osk-ragdoll osk-sky osk-emittance osk-snow osk-effpal osk-particles \
    osk-pakorder osk-tex osk-mesh osk-skin osk-combatsnd osk-castart osk-bodyfx; do
    need "$tools/$t"
done
need "$shared/env.osk"
need "$base_meshes"
need "$shared/actors_meshes_needed.txt"
need "$shared/actors_static_needed.txt"
need "$shared/actors_variants.txt"

# The repository checkout on Windows has CRLF line ends; the converters take
# bare LF paths. Work on sanitised copies so the inputs stay untouched.
clean() { tr -d '\r' < "$1" > "$2"; }
for l in tools/oskc/lists/*.txt "$shared/actors_meshes_needed.txt" \
    "$shared/actors_static_needed.txt" "$shared/actors_variants.txt"; do
    clean "$l" "$work/lists/$(basename "$l")"
done
lists="$work/lists"

if [[ ${CTR93_RESUME:-} != horses ]]; then
echo "== environment =="
"$tools/osk-sky" --data "$data" --outdir "$work/env" --out "$out/sky.osk" --env "$shared/env.osk"
"$tools/osk-sky" --stars --data "$data" --outdir "$work/env" --out "$out/stars.osk"
"$tools/osk-tex" --data "$data" --list "$work/env/stars_textures.txt" --outdir "$work/env" \
    --out "$out/stars_tex.osk" --report "$work/env/stars_tex_report"
"$tools/osk-sky" --statics --data "$data" --outdir "$work/skyfx" --out "$work/skyfx/skyfx_table.osk"
"$tools/osk-mesh" --data "$data" --outdir "$work/skyfx" --list "$work/skyfx/skyfx_meshes.txt" \
    --out "$work/skyfx/skyfx_meshes.osk" --report "$work/skyfx/skyfx_mesh_report" \
    --textures --tex-out "$work/skyfx/skyfx_tex.osk" --tex-list "$work/skyfx/skyfx_textures.txt"
python3 scripts/pak_merge.py "$out/skyfx.osk" "$work/skyfx/skyfx_table.osk" \
    "$work/skyfx/skyfx_meshes.osk" "$work/skyfx/skyfx_tex.osk"

echo "== animations / player =="
"$tools/osk-anim" convert "$anim" "$out/anims.osk" "$work/anims_report.md" --meshes "$mesh_bsa"
"$tools/osk-anim" convert "$anim" "$out/anims_turn.osk" "$work/anims_turn_report.md" "$lists/anims_turn.txt"
"$tools/osk-ragdoll" --data "$data" --out "$out/ragdoll.osk"
"$tools/osk-anim" fpcam "$anim" "$out/fpcam.osk"

# horses: the gaits and jumps in Animations.bsa, the mounted fighting in Update.bsa
"$tools/osk-anim" convert "$anim" "$work/horses/ride.osk" "$work/horses_report.md" "$lists/horses.txt"
fi
"$tools/osk-anim" convert "$update" "$work/horses/fight.osk" "$work/horses_fight_report.md" \
    "$lists/horses_fight.txt" --base "$anim"
python3 scripts/pak_merge.py "$out/horses.osk" "$work/horses/ride.osk" "$work/horses/fight.osk"

# werewolf: the player-as-werewolf clips and the fur that comes through while he changes
"$tools/osk-anim" convert "$anim" "$work/werewolf/clips.osk" "$work/werewolf_report.md" "$lists/werewolf.txt"
"$tools/osk-skin" --outdir "$work/werewolf" --data "$data" --anims "$out/anims.osk" --matanim \
    --out "$work/werewolf/fur.osk" meshes/effects/fxwerewolftransitionskin.nif
python3 scripts/pak_merge.py "$out/werewolf.osk" "$work/werewolf/clips.osk" "$work/werewolf/fur.osk"

# killmoves: finishing-move clips plus the cameras from Skyrim - Meshes.bsa
"$tools/osk-anim" convert "$anim" "$work/killmoves/clips.osk" "$work/killmoves_report.md" "$lists/killmoves.txt"
cams=()
for a in playeractioncam01 playeractioncam02 playerfacecam01; do
    for b in r l; do cams+=("$a$b"); done
done
for s in r l; do
    for c in sidecam01 sidecam02 sidebackcam01 sidebackcam02; do cams+=("$s$c"); done
done
cams+=(killcam_frontsidecloseup killcam_frontsidefara killcam_leftsidecloseupa killcam_leftsidefara
    killcam_rightsidefara killcam_1hmkillmoveshortb)
for a in a b c d; do
    for b in r l; do cams+=("dragonkillcam${a}01${b}"); done
done
cams+=(killcam_dragonrodeostab playerdeathcam01 playerdeathcam02 playerdeathcam03
    projectilecam01 bulletflybycam01 base baseleft)
"$tools/osk-anim" killcam "$mesh_bsa" "$work/killmoves/cams.osk" "${cams[@]}"
python3 scripts/pak_merge.py "$out/killmoves.osk" "$work/killmoves/clips.osk" "$work/killmoves/cams.osk"

# tails of the beast races, built from the body clips of the paks just made
"$tools/osk-anim" tails "$anim" "$out/tails.osk" "$out/anims.osk" "$out/anims_turn.osk" "$out/horses.osk"

# player: first person, moves, body, arrows/quivers, bows and combat sounds
"$tools/osk-anim" convert "$anim" "$out/player_anims.osk" "$work/player_anims_report.md" "$lists/player_anims_1st.txt"
"$tools/osk-anim" convert "$anim" "$out/player_moves.osk" "$work/player_moves_report.md" "$lists/player_moves_1st.txt"
"$tools/osk-skin" --outdir "$work/player" --data "$data" --list "$lists/player_meshes.txt" \
    --out "$out/player_skin.osk" --report "$work/player_skin_report"
cp "$work/player/actors_textures_referenced.txt" "$out/player_textures_referenced.txt"
"$tools/osk-mesh" --outdir "$work/player" --data "$data" --list "$lists/player_arrows.txt" \
    --out "$work/player/arrows.osk"
mkdir -p "$work/player/quivers"
"$tools/osk-mesh" --outdir "$work/player/quivers" --data "$data" --list "$lists/player_quivers.txt" \
    --quivers --out "$work/player/quivers.osk"
python3 scripts/pak_merge.py "$out/arrows.osk" "$work/player/arrows.osk" "$work/player/quivers.osk"
"$tools/osk-anim" convert "$anim" "$work/player/bow_anims.osk" "$work/player/bows_report.md" \
    "$lists/player_bows_anims.txt"
"$tools/osk-skin" --outdir "$work/player/bows" --data "$data" --list "$lists/player_bows.txt" \
    --bows --out "$work/player/bow_skins.osk"
python3 scripts/pak_merge.py "$out/bows.osk" "$work/player/bow_anims.osk" "$work/player/bow_skins.osk"
if [ -f "$work/player/textures_referenced.txt" ]; then
    cat "$work/player/textures_referenced.txt" >> "$out/player_textures_referenced.txt"
fi
"$tools/osk-combatsnd" --data "$data" --out "$out/combatsnd.osk"

echo "== actors =="
"$tools/osk-skin" --outdir "$work/actors" --data "$data" --default-set --anims "$out/anims.osk" \
    --out "$out/actors.osk" --report "$work/actors_report" --threads 5
cp "$work/actors/actors_textures_referenced.txt" "$out/actors_textures_referenced.txt"
set +e
"$tools/osk-skin" --outdir "$work/actors_npc" --data "$data" --list "$lists/actors_meshes_needed.txt" \
    --variants "$lists/actors_variants.txt" --anims "$out/anims.osk" --out "$out/actors_npc.osk" \
    --report "$work/actors_npc_report" --lip --threads 5
rc=$?
set -e
if (( rc != 0 )); then
    # LE shields occur in both lists. Only tolerate a rigid mesh when the
    # static converter below has also been asked to build that exact variant.
    (( rc == 1 )) || exit "$rc"
    python3 - "$work/actors_npc_report.txt" "$lists/actors_static_needed.txt" <<'PY'
from pathlib import Path
import re, sys
report, rigid = [Path(p).read_text(encoding="utf-8") for p in sys.argv[1:]]
failed, missing = map(int, re.search(r"failed (\d+) missing (\d+)", report).groups())
skipped = re.findall(r"^FAILED (.+): no skinned geometry$", report, re.M)
if missing or not failed or len(skipped) != failed or set(skipped) - set(rigid.splitlines()):
    sys.exit("Unexpected NPC skin conversion failure; inspect actors_npc_report.txt")
print("Rigid models deferred to actors_static:", failed)
PY
fi
cp "$work/actors_npc/actors_textures_referenced.txt" "$out/actors_npc_textures_referenced.txt"
"$tools/osk-tex" --outdir "$work/actors_npc" --data "$data" --list "$out/actors_npc_textures_referenced.txt" \
    --cap hero=512 --out "$out/actors_npc_tex.osk" --report "$work/actors_npc_tex_report" --threads 5
"$tools/osk-mesh" --outdir "$work/actors_static" --data "$data" --list "$lists/actors_static_needed.txt" \
    --variants "$lists/actors_variants.txt" --out "$out/actors_static.osk" --textures \
    --tex-out "$out/actors_static_tex.osk" --threads 5
cp "$work/actors_static/textures_referenced.txt" "$out/actors_static_textures_referenced.txt" 2>/dev/null || true

echo "== effects =="
"$tools/osk-emittance" --data "$data" --out "$out/emittance.osk"
"$tools/osk-snow" --data "$data" --out "$out/snow.osk"
printf 'textures/effects/projectednoise.dds\ntextures/blood/screenbloodalpha01opt.dds\ntextures/blood/screenbloodcolor01opt.dds\n' \
    > "$work/snow_tex.txt"
"$tools/osk-tex" --outdir "$work" --data "$data" --list "$work/snow_tex.txt" --out "$out/snow_tex.osk"
"$tools/osk-effpal" --data "$data" --out "$out/effpal.osk"
fx=(magic/magdragonfire01.nif magic/magdragonfrost01.nif effects/impacteffects/fxdragonfireimpact.nif
    effects/fxfire01new.nif effects/impacteffects/bloodsprayimpact01.nif
    effects/impacteffects/bloodsprayalduinimpact.nif effects/impacteffects/bloodspraylargeimpact01.nif
    effects/bloodspraydecap01.nif
    effects/fxcameraattachblowingfog.nif effects/fxcameraattachfluffs.nif
    effects/fxcameraattachneedleswindy.nif)
args=()
for m in "${fx[@]}"; do args+=(--mesh "$m"); done
"$tools/osk-particles" --data "$data" --out "$out/particles.osk" --magic-art "$work/magic_models.txt" \
    --shader-textures "$work/shader_tex.txt" --shader-bakes "$work/shader_bakes.osk" \
    --placed "$work/placed_models.txt" "$work/placed.osk" "${args[@]}"
clean "$out/particles_textures_needed.txt" "$lists/particles_textures_needed.txt"
clean "$work/magic_models.txt" "$lists/magic_models.txt"
clean "$work/placed_models.txt" "$lists/placed_models.txt"
clean "$work/shader_tex.txt" "$lists/shader_tex.txt"
"$tools/osk-tex" --outdir "$work" --data "$data" --list "$lists/particles_textures_needed.txt" \
    --out "$out/particles_tex.osk" --threads 5
python3 -I -X utf8 scripts/pak_missing.py "$work/placed_models.txt" "$base_meshes" \
    > "$work/magicfx/placed_new.raw"
python3 - "$work/magicfx/placed_new.raw" "$lists/magic_models.txt" "$work/magicfx/magicfx.txt" \
    "${fx[@]}" <<'PY'
import sys
raw, magic, out, fx = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:]
with open(magic, encoding="utf-8", errors="surrogateescape") as f:
    art = [l.rstrip("\r\n") for l in f]
art += ["meshes/" + m for m in fx]
new = set()
with open(raw, encoding="utf-8", errors="surrogateescape") as f:
    for l in f:
        s = l.rstrip("\r\n")
        if s:
            new.add(s)
with open(out, "w", encoding="utf-8", errors="surrogateescape", newline="\n") as f:
    for s in art + sorted(new - set(art)):
        f.write(s + "\n")
PY
"$tools/osk-mesh" --outdir "$work/magicfx" --data "$data" --list "$work/magicfx/magicfx.txt" \
    --balls --out "$work/magicfx/magicfx.osk" --threads 5
"$tools/osk-castart" --data "$data" --list "$lists/magic_models.txt" --out "$work/magicfx/castart.osk"
printf 'meshes/actors/dragon/character assets/alduinunderskin.nif\n' > "$work/magicfx/worn.txt"
"$tools/osk-skin" --outdir "$work/effects_worn" --data "$data" --list "$work/magicfx/worn.txt" \
    --anims "$out/anims.osk" --out "$work/magicfx/worn.osk" --threads 5
cat "$lists/actors_meshes_needed.txt" "$work/magicfx/worn.txt" > "$work/magicfx/bodies.txt"
"$tools/osk-bodyfx" --data "$data" --bodies "$work/magicfx/bodies.txt" \
    --variants "$lists/actors_variants.txt" --arts "$lists/magic_models.txt" \
    --out "$work/magicfx/bodyfx.osk"
python3 scripts/pak_merge.py "$out/magicfx.osk" "$work/magicfx/magicfx.osk" "$work/placed.osk" \
    "$work/magicfx/castart.osk" "$work/magicfx/worn.osk" "$work/magicfx/bodyfx.osk"
python3 - "$work/magicfx/textures_referenced.txt" "$work/shader_tex.txt" \
    "$work/effects_worn/actors_textures_referenced.txt" "$work/magicfx/tex_all.txt" <<'PY'
import sys
out = set()
for path in sys.argv[1:4]:
    try:
        with open(path, encoding="utf-8", errors="surrogateescape") as f:
            for line in f:
                s = line.rstrip("\r\n")
                if s:
                    out.add(s)
    except OSError:
        pass
with open(sys.argv[4], "w", encoding="utf-8", errors="surrogateescape", newline="\n") as f:
    for s in sorted(out):
        f.write(s + "\n")
PY
python3 -I -X utf8 scripts/pak_missing.py "$work/magicfx/tex_all.txt" \
    "$out/particles_tex.osk" > "$work/magicfx/tex_new.raw"
clean "$work/magicfx/tex_new.raw" "$work/magicfx/tex_new.txt"
"$tools/osk-tex" --outdir "$work/magicfx" --data "$data" --list "$work/magicfx/tex_new.txt" \
    --out "$work/magicfx/magicfx_tex.osk" --threads 5
python3 scripts/pak_merge.py "$out/magicfx_tex.osk" "$work/magicfx/magicfx_tex.osk" \
    "$work/shader_bakes.osk"

ls -lh "$out"
