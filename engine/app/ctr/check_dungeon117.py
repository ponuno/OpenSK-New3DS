"""Exercise the CTR room selection and arrival policy without console data."""
from pathlib import Path
import subprocess
import tempfile

here = Path(__file__).resolve().parent
world = (here / "../../world/world.c").read_text()
play = (here / "play.h").read_text()
adjacency = world[world.index("    W.room_near = vis;"):world.index("#endif", world.index("    W.room_near = vis;"))]
arrival = play[play.index("    bool actors_ready="):play.index('    OSK_LOGI("CTR96 preload %s')]
jump = play[play.index("    static float previous117"):play.index("    if (!drawn) memset(&warm96")]
source = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
typedef uint64_t u64;
typedef uint32_t u32;
struct {
    u64 room_near, room_links[64];
    unsigned portal_count, room_count;
    unsigned char portal_rooms[4][2];
} W = {.room_count=64, .portal_count=4,
       .portal_rooms={{0,63},{1,2},{3,0},{255,0}}, .room_links={[0]=2}};
static u64 neighbours(u64 vis) {
""" + adjacency + r"""
    return W.room_near;
}
typedef struct {unsigned room_waiting,draws_overflow,refs_pending;} OskWorldStats;
static OskWorldStats ws_test;
#define osk_world_stats() (&ws_test)
#define OSK_LOGI(...) ((void)0)
#define warm_room_maps117(n) ((void)0)
static struct {unsigned interior,location_form; float player_pos[3];} player = {1,1}, *scene=&player;
static bool moved(bool drawn) {
""" + jump + r"""
    return jump117;
}
static struct {unsigned parts,skins,stable,passes;} warm96;
static struct {unsigned interior;} frame = {1}, *f=&frame;
static struct {unsigned pending,in_flight,budget_stalls;} queue = {299,28,0}, *r=&queue;
static struct {unsigned parts,unloaded;} stats={250,8};
static unsigned reads, dyn_skin_count, intro_preload96=1;
static int step(unsigned ms) {
    warm96.passes++;
""" + arrival + r"""
    return ready ? 1 : -1;
}
int main(void) {
    assert(!moved(true));
    player.player_pos[0]=100;
    assert(!moved(true));
    player.player_pos[1]=-19930;
    assert(moved(true) && !moved(true));
    player.location_form++;
    player.player_pos[1]=0;
    assert(!moved(true));
    assert(!moved(false));
    player.player_pos[0]=8000;
    assert(!moved(true));
    assert(neighbours(1)==((UINT64_C(1)<<63)|11)); /* one hop only */
    assert(neighbours(UINT64_C(1)<<63)==((UINT64_C(1)<<63)|1));
    assert(neighbours(0)==0);
    assert(step(6179)==0); /* slow first SD pass in Helgen */
    stats.unloaded=0;
    ws_test.room_waiting=1;
    for (int i=0;i<8;i++) assert(step(7000)==0);
    ws_test.room_waiting=0;
    assert(step(7010)==0 && step(7020)==1); /* distant requests don't block */
    ws_test.draws_overflow=1;
    assert(step(7100)==0 && step(12000)==-1);
    warm96.passes=179;
    assert(step(8000)==-1);
    frame.interior=0;
    warm96.passes=0;
    assert(step(5000)==-1); /* exterior timeout unchanged */
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp)/"rooms"
    subprocess.run(["cc", "-std=c11", "-fsanitize=address,undefined", "-no-pie",
                    "-x", "c", "-", "-o", exe], input=source, text=True, check=True)
    subprocess.run([exe], check=True)
print("PASS: portal masks, missing surfaces, slow SD, background queue, time and pass limits")
