# ARM11 shared simulation (Test 49)

Title 0004000000f73800 renders the first 120 ready frames from the upstream
draw list, then switches to undrawn mode. Test 49 binds resident PICA maps by
OSKM diffuse key, using the Test 37 surface shader. Test 89 adds OpenDSP/ndsp
audio output (`engine/platform/ctr/device_ctr.c`, see `audio89.md`).

From the project root after the host build, with devkitARM/libctru, the local
makerom and ctrtool builds, and the Riverwood RSF template in build/river:

```powershell
wsl bash engine/app/ctr/data.sh
wsl bash engine/app/ctr/dungeon.sh
wsl bash engine/app/ctr/models.sh
wsl bash engine/app/ctr/maps.sh
wsl bash engine/app/ctr/build.sh
$dest="$env:APPDATA\Azahar\sdmc\3ds\OpenSK45"
New-Item -ItemType Directory -Force $dest
Copy-Item build\ctr45\*.osk $dest -Exclude 'collision*.osk'
Copy-Item build\ctr45\collision45.osk "$dest\collision.osk"
Copy-Item build\ctr48\meshes.osk $dest
Copy-Item build\ctr48\maps.bin "$dest\maps49.bin"
powershell -ExecutionPolicy Bypass -File engine\app\ctr\test.ps1
python engine/app/ctr/check49.py # requires archived land48a/b.png
```

Use `build.sh relink` only if all upstream objects, patches and menu `.c.inc`
adapters are current. The fifteen paks
are actor_records, collision, env, records, roomenv, scripts, world_tamriel,
anims, quest_ai, navmesh, navroute, interiors, physics, doors and ui_records. Install
OpenSK49.cia over Test 48 with the base files plus meshes.osk and maps49.bin in `sdmc:/3ds/OpenSK45/`. This test owns
`probe.sav` there. It waits for the arrival transition, walks, jumps, saves,
changes the time, reloads and runs the engine's load checks. Test 41 samples
scheduled NPCs by reference before and after the clock change, allowing three
seconds for their two-second package update. It checks paths, animation and
displacement, calls the dialogue API on a loaded actor, selects a response,
then drives a power attack and a spell through input. After those 450 steps
Test 43 reloads the snapshot and runs nine checks. The build appends controller
adapters to temporary copies of three menu sources. The alchemy patch skips
the discovery popup and movie refresh without a movie. Test inputs supply
materials, a lock angle, training XP, follower commands and a separate crime
state. The physics probe drops a sphere and triggers a one-shot tripwire;
archery uses inventory actions and checks ammunition after shooting.
The town scenario reloads again, activates both Riverwood Trader doors with CROSS,
selects Lucan's MS13 topics (stage 5 to 10), rejects an unaffordable purchase
and checks a real exchange using the barter backend with 1000 test gold.
The harness positions the player for doors and melee. It checks retaliation,
health loss, death and a corpse transfer. The snapshot precedes the fight.
Test 44 reloads the pre-fight save three more times and compares memory use,
inventory totals, health, position and NPC death state after settling.
Test 45 checks MS13 objective 10, travels directly to Bleak Falls Temple,
returns to Riverwood and tests blocking and counterattacking.
Test 46 positions the player by each pillar, aims and activates it, checks
five 120-degree turns and the lever script counter, then checks the gate's
open animation after pulling the lever. Run check-puzzle.ps1 and check-log.ps1
with -Path pointing at the hardware log.
Look for `CTR49 PASS`, nine `CTR49 check` results and six pairs of
`load check:` comparisons in `sdmc:/OpenSK49.txt`. Missing
visual resources and the visual arrival timeout are expected. The 30-cell
fixture is centred on the upstream Riverwood spawn, not a full world install.

The hardware rejected Test 38's 116 MiB heap before main (dump 95).
Use 64 MiB plus a 40 MiB linear-backed OskHeap (56 MiB before Test 45) for large shared-object
allocations. On exhaustion allocations fall back to newlib. Test 39 also
checks the script load and save comparison: motion alone can pass when
script classes failed to allocate.

Dump 96: Test 39 dereferenced the optional room entry while logging the
environment size. The CTR build applies env-size.patch to a temporary copy
of app.c. Test both with and without roomenv.osk: the env payload must be
176280 bytes either way for this fixture (Azahar silently read 0 before).
