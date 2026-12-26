// Host check: follow the upstream Riverwood path with the handheld movement code.
#include "walk.h"
#include <stdio.h>
#include <stdlib.h>

static RwFloor grid;
float rw_origin_x=4*4096.f, rw_origin_y=-13*4096.f;
int main(int argc,char **argv) {
    if (argc!=3) return 2;
    FILE *pack=fopen(argv[1],"rb"), *route=fopen(argv[2],"r");
    RwHeader h;
    if (!pack || !route || !fread(&h,sizeof(h),1,pack) || h.magic!=RW_MAGIC ||
        !fread(grid,sizeof(grid),1,pack)) return 2;
    fclose(pack);
    rw_origin_x=h.origin_cx*RW_CELL_SIZE; rw_origin_y=h.origin_cy*RW_CELL_SIZE;
    char line[512];
    float x=0,y=0,tx,ty;
    int points=0, blocked=0;
    while (fgets(line,sizeof(line),route)) {
        if (sscanf(line,"wp %*f %f %f",&tx,&ty)!=2) continue;
        if (!points++) { x=tx; y=ty; }
        for (int i=0;i<500;++i) {
            float distance=hypotf(tx-x,ty-y);
            if (distance<6) break;
            float ox=x,oy=y;
            rw_move(grid,&x,&y,6*(tx-x)/distance,6*(ty-y)/distance);
            if (ox==x && oy==y) break;
        }
        if (hypotf(tx-x,ty-y)>12) {
            fprintf(stderr,"Blocked at %.0f %.0f en route to %.0f %.0f\n",x,y,tx,ty);
            ++blocked;
            x=tx;y=ty;
        }
    }
    fclose(route);
    printf("%d waypoints, %d blocked segments\n",points,blocked);
    return blocked || points<2;
}
