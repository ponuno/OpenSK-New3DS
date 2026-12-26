#include "physics.h"
#include "walk.h"
#include <assert.h>

float rw_origin_x=4*4096.f, rw_origin_y=-13*4096.f;
static void tick(OskInput input,int frames) {
    while (frames--) {
        osk_player_update(&player,&input,OSK_PLAYER_STEP_DT,worlds[inside]);
        input.pressed=0;
    }
}

int main(int argc,char **argv) {
    assert(argc==2);
    const char *dir=argv[1];
    char path[512];
    snprintf(path,sizeof(path),"%s/regions/r0.bin",dir);
    FILE *f=fopen(path,"rb");
    RwHeader h;
    static RwFloor grid;
    unsigned char *tiles[RW_PAGES];
    assert(f && fread(&h,sizeof(h),1,f) && h.magic==RW_MAGIC && h.doors && h.doors<=RW_DOORS);
    rw_origin_x=h.origin_cx*RW_CELL_SIZE; rw_origin_y=h.origin_cy*RW_CELL_SIZE;
    assert(fread(grid,sizeof(grid),1,f) && physics_load_exterior(f,&h));
    for (int p=0;p<RW_PAGES;p++) {
        RwRange r=h.pages[p].land;
        tiles[p]=(unsigned char *)malloc(r.size);
        assert(!fseek(f,r.offset,SEEK_SET) && fread(tiles[p],r.size,1,f));
    }
    assert(physics_land(&h,tiles));
    float start[]={21300,-45420,(float)rw_floor(grid,21300,-45420)+2};
    osk_player_place(&player,start,.82f);
    tick((OskInput){0},90);
    assert(player.grounded);
    float z=player.pos[2];
    tick((OskInput){.buttons=1,.pressed=1},12);
    printf("jump %.1f\n",player.pos[2]-z);
    assert(player.pos[2]>z+10);
    tick((OskInput){0},120);
    assert(player.grounded && fabsf(player.pos[2]-z)<2);
    tick((OskInput){.ly=1,.buttons=2},60);
    printf("sprint %.1f\n",hypotf(player.pos[0]-start[0],player.pos[1]-start[1]));
    assert(player.sprinting && player.pos[0]>start[0]+100);

    for (uint32_t i=0;i<h.doors;i++) {
        RwDoor d=h.door[i];
        snprintf(path,sizeof(path),"%s/rooms/%s",dir,d.file);
        FILE *rf=fopen(path,"rb");
        RwRoomHeader rh;
        assert(rf && fread(&rh,sizeof(rh),1,rf) && rh.magic==RW_ROOM_MAGIC);
        assert(physics_load_room(rf,&rh));
        fclose(rf);
        inside=true;
        osk_player_place(&player,d.inside_spawn,d.inside_spawn[5]);
        tick((OskInput){0},120);
        float dx=player.pos[0]-d.inside_door[0],dy=player.pos[1]-d.inside_door[1];
        printf("room %s (%s) feet %.1f %.1f %.1f door %.1f\n",d.file,d.name,player.pos[0],player.pos[1],player.pos[2],hypotf(dx,dy));
        assert(player.grounded && player.pos[2]>d.inside_spawn[2]-80 && player.pos[2]<d.inside_spawn[2]+80);
        assert(dx*dx+dy*dy<220*220);
        float x=player.pos[0],y=player.pos[1];
        tick((OskInput){.lx=1},45);
        printf("  walk %.1f %.1f %.1f\n",player.pos[0],player.pos[1],player.pos[2]);
        assert(player.pos[2]>d.inside_spawn[2]-100 && hypotf(player.pos[0]-x,player.pos[1]-y)>5);
        physics_unload_room();
        inside=false;
    }

    for (int p=0;p<RW_PAGES;p++) if (h.pages[p].wet) {
        float water;
        assert(osk_collision_water_height(worlds[0],rw_x(p),rw_y(p),&water));
        const RwVertex *v=(const RwVertex *)(tiles[p]+sizeof(RwDraw));
        for (int j=1;j<16;j++) for (int i=1;i<16;i++) {
            const float *point=v[j*17+i].xyz;
            if (point[2]>water-settings.swim_depth-20) continue;
            float river[]={point[0],point[1],water-40};
            osk_player_place(&player,river,0);
            tick((OskInput){0},90);
            if (player.swimming) {
                printf("swimming %.0f %.0f %.0f\n",player.pos[0],player.pos[1],player.pos[2]);
                physics_cleanup();
                return 0;
            }
        }
    }
    physics_cleanup();
    return 1;
}
