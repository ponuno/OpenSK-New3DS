#pragma once
#include <stdbool.h>
#include <osk/hash.h>

/* Options are immutable after startup. Only procedural GRAS instances can
 * enter the density filter. Placed plants and ingredients never do. */
extern bool decor126, grass127;
extern unsigned rocks126, detail126, thinned127;

static inline bool ground_cover126(u64 key) {
    return key == osk_path_key("meshes/landscape/grass/rockgrass01.nif") ||
           key == osk_path_key("meshes/landscape/grass/rockgrasssnowobj01.nif") ||
           key == osk_path_key("meshes/landscape/grass/rockgrasswater01.nif") ||
           key == osk_path_key("meshes/landscape/grass/waterkelpshort01.nif") ||
           key == osk_path_key("meshes/landscape/grass/waterkelptall01.nif");
}

static inline bool small_rock126(u64 key) {
    /* Build this table once on the game thread, outside the per-ref hash loop. */
    static u64 keys[7];
    if (!keys[0]) {
        keys[0] = osk_path_key("meshes/landscape/rocks/rocks01.nif");
        keys[1] = osk_path_key("meshes/landscape/rocks/rocks02.nif");
        keys[2] = osk_path_key("meshes/landscape/rocks/rocks03.nif");
        keys[3] = osk_path_key("meshes/landscape/rocks/rockpiles01.nif");
        keys[4] = osk_path_key("meshes/landscape/rocks/rockpiles02.nif");
        keys[5] = osk_path_key("meshes/landscape/rocks/rockpiles03.nif");
        keys[6] = osk_path_key("meshes/landscape/rocks/rockpiles04.nif");
    }
    for (unsigned i=0;i<7;i++) if (keys[i]==key) return true;
    return false;
}

static inline unsigned grass_tier127(float roll, float density, bool cover) {
    if (roll >= density) return 1;
    if (decor126 && cover) { detail126++; return 1; }
    if (grass127 && !cover && roll >= density * 0.6f) { thinned127++; return 1; }
    return 0;
}
