#pragma once
#include "river.h"
#include "game/player.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <math.h>

static OskCollisionWorld *worlds[2];
static void *world_mem[2];
static unsigned char *ext_shapes, *room_shapes;
static OskGameSettings settings;
static OskPlayer player;
static bool inside;

static bool physics_read_world(FILE *f,OskCollisionWorld *w,unsigned char *blob,uint32_t bytes,
                               uint32_t count,bool room) {
    if (!blob || fread(blob,1,bytes,f)!=bytes) return false;
    for (uint32_t i=0;i<count;++i) {
        RwInstance a;
        if (!fread(&a,sizeof(a),1,f) || a.inside>1 || a.offset%16 ||
            a.offset>bytes-sizeof(OskColShape)) return false;
        if (!room && a.inside) return false;
        const OskColShape *s=(const OskColShape *)(blob+a.offset);
        if (s->magic!=OSK_COLSHAPE_MAGIC ||
            !osk_collision_add_instance(w,s,a.matrix,0,i)) return false;
    }
    return true;
}

// Allocate an exterior collision world. Empty regions (ocean/fields with no
// placed solid models) have bytes=0 and instances=0 and are valid.
static bool physics_ext_alloc(const RwHeader *h,OskCollisionWorld **out_w,void **out_mem) {
    if (h->bytes>32*1024*1024 || h->instances>8192 ||
        (h->instances && h->bytes<sizeof(OskColShape))) return false;
    enum { CELLS = RW_CELLS_X*RW_CELLS_Y };
    OskCollisionConfig cfg={CELLS,h->instances,h->instances*16};
    size_t n=osk_collision_world_size(&cfg);
    void *mem=calloc(1,n);
    OskCollisionWorld *w=mem ? osk_collision_world_init(mem,n,&cfg) : NULL;
    if (!w) { free(mem); return false; }
    osk_collision_set_exterior(w,1);
    *out_w=w; *out_mem=mem;
    return true;
}

static bool physics_ext_build(OskCollisionWorld *w,const RwHeader *h,const unsigned char *blob,
                              const RwInstance *insts) {
    for (u32 i=0;i<h->instances;++i) {
        const RwInstance *a=&insts[i];
        if (a->inside>1 || a->offset%16 || a->offset>h->bytes-sizeof(OskColShape)) return false;
        const OskColShape *s=(const OskColShape *)(blob+a->offset);
        if (s->magic!=OSK_COLSHAPE_MAGIC || !osk_collision_add_instance(w,s,a->matrix,0,i)) return false;
    }
    return true;
}

static void physics_free_ext(OskCollisionWorld *w,void *mem,unsigned char *shapes) {
    (void)w;
    free(mem); free(shapes);
}

// Instances reference their shape blob, so transfer all three together.
static void physics_swap_exterior(OskCollisionWorld **w,void **mem,unsigned char **shapes) {
    OskCollisionWorld *old=worlds[0]; worlds[0]=*w; *w=old;
    void *storage=world_mem[0]; world_mem[0]=*mem; *mem=storage;
    unsigned char *blob=ext_shapes; ext_shapes=*shapes; *shapes=blob;
}

static bool physics_load_exterior(FILE *f,const RwHeader *h) {
    OskCollisionWorld *w=NULL; void *mem=NULL;
    if (!physics_ext_alloc(h,&w,&mem)) return false;
    unsigned char *shapes=malloc(h->bytes ? h->bytes : 16);
    if (!shapes) { free(mem); return false; }
    if (h->bytes && fread(shapes,1,h->bytes,f)!=h->bytes) {
        physics_free_ext(w,mem,shapes); return false;
    }
    RwInstance *inst=h->instances ? malloc(h->instances*sizeof(RwInstance)) : NULL;
    if (h->instances && (!inst || fread(inst,sizeof(RwInstance),h->instances,f)!=h->instances)) {
        free(inst); physics_free_ext(w,mem,shapes); return false;
    }
    bool ok=physics_ext_build(w,h,shapes,inst);
    free(inst);
    if (!ok) { physics_free_ext(w,mem,shapes); return false; }
    free(world_mem[0]); world_mem[0]=mem; worlds[0]=w;
    free(ext_shapes); ext_shapes=shapes;
    osk_game_settings_defaults(&settings);
    settings.stick_y_down_positive=0;
    settings.btn_walk=settings.btn_sneak=0;
    settings.btn_jump=1;
    settings.btn_sprint=2;
    static const float origin[3]={0,0,0};
    osk_player_init(&player,&settings,origin,0);
    return true;
}

static void physics_unload_room(void);

static bool physics_load_room(FILE *f,const RwRoomHeader *h) {
    if (h->bytes<sizeof(OskColShape) || h->bytes>RW_ROOM_BLOB ||
        !h->instances || h->instances>8192) return false;
    physics_unload_room();
    room_shapes=malloc(h->bytes);
    // Interior pieces cover many 512-unit buckets: budget up to 64 links each.
    OskCollisionConfig cfg={4,h->instances,h->instances*64};
    size_t n=osk_collision_world_size(&cfg);
    world_mem[1]=calloc(1,n);
    worlds[1]=world_mem[1] ? osk_collision_world_init(world_mem[1],n,&cfg) : NULL;
    if (!room_shapes || !worlds[1]) return false;
    osk_collision_set_exterior(worlds[1],0);
    return physics_read_world(f,worlds[1],room_shapes,h->bytes,h->instances,true);
}

static void physics_unload_room(void) {
    free(world_mem[1]); world_mem[1]=NULL; worlds[1]=NULL;
    free(room_shapes); room_shapes=NULL;
}

static void physics_cleanup(void) {
    physics_unload_room();
    free(world_mem[0]); world_mem[0]=NULL; worlds[0]=NULL;
    free(ext_shapes); ext_shapes=NULL;
}

// Terrain heights/water for a 12-cell region into an explicit collision world.
static bool physics_land_for(const RwHeader *h,unsigned char **land,OskCollisionWorld *w,
                             float ox,float oy) {
    float z[33*33];
    int ocx=(int)lroundf(ox/RW_CELL_SIZE), ocy=(int)lroundf(oy/RW_CELL_SIZE);
    for (int y=0;y<RW_ROWS;y+=2) for (int x=0;x<RW_COLS;x+=2) {
        int p=y*RW_COLS+x,gx=ocx+x/2,gy=ocy+y/2;
        for (int q=0;q<4;++q) {
            const RwDraw *d=(const RwDraw *)land[p+q%2+q/2*RW_COLS];
            if (!d || d->vertices!=289) return false;
            const RwVertex *v=(const RwVertex *)(d+1);
            for (int j=0;j<17;++j) for (int i=0;i<17;++i)
                z[(j+16*(q/2))*33+i+16*(q%2)]=v[j*17+i].xyz[2];
        }
        if (osk_collision_add_terrain_heights(w,gx,gy,z,NULL)!=OSK_OK) return false;
        for (int q=0;q<4;++q) {
            const RwPage *pg=&h->pages[p+q%2+q/2*RW_COLS];
            if (!pg->wet) continue;
            if (osk_collision_set_water(w,gx,gy,pg->water)!=OSK_OK) return false;
            break;
        }
    }
    return true;
}

static bool physics_land(const RwHeader *h,unsigned char **land) {
    return physics_land_for(h,land,worlds[0],rw_origin_x,rw_origin_y);
}
