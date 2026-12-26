"""Generate a reviewable diff and an isolated ARM link script; never patch the tree."""
from difflib import unified_diff
from pathlib import Path

ctr = Path(__file__).resolve().parent
out = ctr.parents[2] / "build/intro95"
out.mkdir(exist_ok=True)
original = (ctr/"play.h").read_text()
play = original

def replace(before, after):
    global play
    if play.count(before)!=1:
        raise ValueError(f"Check integration point: {before}")
    play = play.replace(before,after)

replace('static void play56(bool replay,bool exit_only) {', '''#include "intro95_ctr.h"
static void play56(bool replay,bool exit_only,bool intro95) {''')
replace('printf("Loading Riverwood...', 'printf("%s",intro95?"Loading MQ101...\\n":"Loading Riverwood...')
replace('if (replay) fe93_cfg_path=', '''if (intro95) fe93_cfg_path="sdmc:/3ds/OpenSK58/settings_intro95.cfg";
    if (replay) fe93_cfg_path=''')
replace('const bool oss_ok=!replay', 'const bool oss_ok=!intro95 && !replay')
replace('saves93_init(fe93_continue_probe?', '''saves93_init(intro95?"sdmc:/3ds/OpenSK58/intro95-saves/":
                 fe93_continue_probe?''')
replace('    loadplates88();', '''    if (intro95 && !intro95_begin()) { report("MQ101 failed"); goto finish93; }
    loadplates88();''')
replace('        if (replay && (down&KEY_START)) break;', '''        if (intro95) {
            if (start && !loading93 && !tab83 && osk_app_race_menu()->open) {
                if (!intro95_pick(held,down)) break;
                window=0;
                continue;
            }
            if (!tab83 && (down&KEY_START)) break;
            intro95_keys(&held,&down);
        }
        if (replay && (down&KEY_START)) break;''')
replace('        if (!replay && !tab83 && !loading93 &&\n            (osk_ui_box_active()',
        '''        if (intro95) intro95_trace(scene);
        if (!replay && !tab83 && !loading93 &&
            (osk_ui_box_active()''')
replace('if (!replay && fe93_was_interactive() && fe93_action()==FE93_ACT_PLAY &&',
        'if (!intro95 && !replay && fe93_was_interactive() && fe93_action()==FE93_ACT_PLAY &&')
main = (ctr/"main.c").read_text()
call = "detail_only || short_run,short_run);"
if main.count(call)!=1:
    raise ValueError("Check play56 caller")
patched = main.replace(call, """detail_only || short_run,short_run,
               option=='I' && fe93_was_interactive() && fe93_action()==FE93_ACT_PLAY);""")
hooks = (ctr/"hooks93.patch").read_text()
start = "        if (start_game) osk_quest_sys_start_game(osk_quest_app_sys(), qc.new_game_quest);"
fixed = """        if (start_game) {
            /* Match quest_app.c: boot fragments must run before async class streaming.
             * No frame pumps IO here; otherwise the deferred queue drops MQ101 0/0. */
            OskScriptVM *vm = osk_quest_app_vm();
            osk_script_set_async_classes(vm, 0);
            osk_quest_sys_start_game(osk_quest_app_sys(), qc.new_game_quest);
            osk_script_set_async_classes(vm, osk_stream_initialized());
        }"""
header = "@@ -12354,6 +12396,9 @@"
if hooks.count(header)!=1 or hooks.count(start)!=1:
    raise ValueError("Check CTR quest boot hook")
updated = hooks.replace(header,"@@ -12354,6 +12396,16 @@").replace(start,fixed.replace("\n","\n+"))
(out/"hooks93.patch").write_text(updated)
with (out/"integration.diff").open("w") as diff:
    for name,before,after in [("main.c",main,patched),("play.h",original,play),("hooks93.patch",hooks,updated)]:
        path = "engine/app/ctr/"+name
        diff.writelines(unified_diff(before.splitlines(True),after.splitlines(True),"a/"+path,"b/"+path))
(out/"play.h").write_text(play)
(out/"main.c").write_text(patched)
check = (ctr.parents[1]/"gfx/ctr/check_shared.sh").read_text()
check = check.replace('cd "$(dirname "$0")/../../.."','')
check = check.replace('out=${CTR_CHECK_OUT:-build/ctr-shared}','out=build/intro95/arm')
check = check.replace("engine/app/ctr/hooks93.patch","build/intro95/hooks93.patch")
if "out=build/intro95/arm" not in check or "build/intro95/hooks93.patch" not in check or "ctr-shared" in check:
    raise ValueError("Check isolated build paths")
(out/"check.sh").write_text(check)
build = (ctr/"build.sh").read_text()
link = build[build.index("export DEVKITPRO"):build.index("out=build/ctr-shared")]
link += "out=build/intro95/arm\n"
link += build[build.index("arm-none-eabi-objcopy"):build.index('mkdir -p "$out/cia_romfs"')]
link = link.replace("engine/app/ctr/main.c", "-iquote engine/app/ctr build/intro95/main.c")
(out/"link.sh").write_text("set -euo pipefail\n"+link)
