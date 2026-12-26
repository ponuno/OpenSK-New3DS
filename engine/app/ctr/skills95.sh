#!/usr/bin/env bash
# Only stage generated CTR sources. Fail on drift in the modal dispatch.
set -eu
out=$1
ctr=engine/app/ctr
tr -d '\r' < engine/ui/ui_swf_skills.c > "$out/ui_swf_skills.c"
patch --batch --fuzz=0 "$out/ui_swf_skills.c" < "$ctr/skills95_sky.patch"
printf '\n' >> "$out/ui_swf_skills.c"
cat "$ctr/skills95_menu.inc" >> "$out/ui_swf_skills.c"
tr -d '\r' < engine/ui/ui_box.c > "$out/ui_box.c"
patch --batch --fuzz=0 "$out/ui_box.c" < "$ctr/skills95_box.patch"
