// Test 45: after town(), fast-travel into Bleak Falls Barrow's first interior cell (BleakFallsBarrow01,
// the cell dungeon.sh added to interiors.osk), check the floor, location, NPC and navmesh state there,
// then travel back out to the Tamriel exterior (0x3c) near Riverwood. Included after town.h: uses its
// step/idle/settle/scene (as stress.h does); the actor and nav stats come from main.c's actor/actor.h and
// actor/nav.h includes. Coords: build/ctr45/interiors_report.txt's entry marker for the cell (from the
// exterior door 0x15DA5) and the Riverwood exterior spot town() left the player at.
enum { BARROW=0x371DE };
static bool dungeon(void) {
    if (!settle(0) || !idle(60) || !scene) return false;
    /* Into the barrow: interiors_report.txt lists entry (-7329.4,978.9,573.1) rotz 1.571 for 0x371DE.
       Interiors have no terrain to snap to, so the marker Z is the floor height (route.c). */
    const float entry[3]={-7329.4f,978.9f,573.1f};
    unsigned next=scene->transitions_done+1;
    if (osk_app_travel(0,BARROW,entry,1.571f)!=OSK_OK) {
        OSK_LOGI("CTR91 dungeon FAIL travel into %08lx",(unsigned long)BARROW);
        return false;
    }
    if (!settle(next) || !idle(90) || !scene) {
        OSK_LOGI("CTR91 dungeon FAIL settle inside %08lx",(unsigned long)BARROW);
        return false;
    }
    /* Location: inside the barrow cell. Floor: at the entry height and not sinking over the next second. */
    float z0=scene->player_pos[2];
    bool inside=scene->interior && scene->location_form==BARROW &&
                isfinite(z0) && fabsf(z0-entry[2])<=128.f;
    if (!idle(30) || !scene) return false;
    inside=inside && isfinite(scene->player_pos[2]) && fabsf(scene->player_pos[2]-z0)<=16.f;
    /* NPCs: loaded actors placed in the barrow cell (interiors_report.txt counts 56 ACHR there). */
    static OskActorState seen[64];
    u32 n=osk_actors_list(seen,64),npcs=0;
    for (u32 i=0;i<n;i++) if (!seen[i].world && seen[i].cell==BARROW) ++npcs;
    const OskActorStats *as=osk_actors_stats();
    /* Nav: the fixture's navmesh.osk carries the interior cells (dungeon.sh --interiors-pak). */
    const OskNavStats *nav=osk_nav_stats();
    bool nav_ok=nav && nav->cells_loaded && nav->tris_loaded;
    OSK_LOGI("CTR91 dungeon interior loc %08lx interior %u pos %.1f %.1f %.1f floor %d npcs %u of %u active %u loc_cell %08lx nav cells %u tris %u static %lu",
             (unsigned long)scene->location_form,(unsigned)scene->interior,
             scene->player_pos[0],scene->player_pos[1],scene->player_pos[2],(int)inside,
             (unsigned)npcs,(unsigned)n,as?(unsigned)as->active:0,
             as?(unsigned long)as->location_cell:0ul,
             nav?(unsigned)nav->cells_loaded:0,nav?(unsigned)nav->tris_loaded:0,
             (unsigned long)scene->static_instances);
    if (!inside || !npcs || !nav_ok) {
        OSK_LOGI("CTR91 dungeon FAIL interior");
        return false;
    }
    if (!screen.last_parts || !land_capture("sdmc:/temple56.bgr")) return false;
    OSK_LOGI("CTR91 temple parts %u free %lu KiB",screen.last_parts,(unsigned long)linearSpaceFree()/1024);
    if (!puzzle()) return false;
    /* Back outside: the Tamriel exterior near Riverwood, where town() left the player. */
    next=scene->transitions_done+1;
    if (osk_app_travel(CTR91_WORLD,0,(float[]){21600.f,-45600.f,-121.f},2.35619f)!=OSK_OK) {
        OSK_LOGI("CTR91 dungeon FAIL travel out to %08lx",(unsigned long)CTR91_WORLD);
        return false;
    }
    if (!settle(next) || !idle(60) || !scene) {
        OSK_LOGI("CTR91 dungeon FAIL settle outside");
        return false;
    }
    float z1=scene->player_pos[2];
    bool outside=!scene->interior && scene->location_form==CTR91_WORLD &&
                 isfinite(z1) && fabsf(z1+121.f)<=64.f;
    if (!idle(30) || !scene) return false;
    outside=outside && isfinite(scene->player_pos[2]) && fabsf(scene->player_pos[2]-z1)<=16.f;
    OSK_LOGI("CTR91 dungeon exterior loc %08lx interior %u pos %.1f %.1f %.1f floor %d static %lu",
             (unsigned long)scene->location_form,(unsigned)scene->interior,
             scene->player_pos[0],scene->player_pos[1],scene->player_pos[2],(int)outside,
             (unsigned long)scene->static_instances);
    bool ok=inside && outside;
    OSK_LOGI("CTR91 dungeon %s",ok?"OK":"FAIL");
    return ok;
}
