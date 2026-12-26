/* Cache only distance candidates. Any head turn, moving occluder or change
 * of the visible mesh set still goes through the exact current-frame tests.
 * The extra two units protect threshold comparisons from float rounding. */
static struct {
    float x,y;
    int bx,by,page;
    unsigned tile,hits,builds,overflows;
    bool valid,full;
    unsigned first[50],refs[4096];
} hz111;
static bool hz_candidates111(float x,float y,int bx,int by) {
    float dx=x-hz111.x,dy=y-hz111.y;
    if (hz111.valid && hz111.page==hz_page && hz111.tile==hz_tile &&
        hz111.bx==bx && hz111.by==by && dx*dx+dy*dy<=256.f*256.f) {
        hz111.hits++;
        return !hz111.full;
    }
    hz111.valid=true; hz111.full=false;
    hz111.x=x; hz111.y=y; hz111.bx=bx; hz111.by=by;
    hz111.page=hz_page; hz111.tile=hz_tile;
    hz111.builds++;
    unsigned n=0;
    for (int b=0;b<49;b++) {
        int i=bx+b%7-3,j=by+b/7-3;
        hz111.first[b]=n;
        if (i<0 || j<0 || i>=HZ_BINS_X || j>=HZ_BINS_Y) continue;
        for (int k=hz_heads[j][i];k>=0;k=hz_next[k]) {
            const HzRef *r=hz_refs+k;
            float radius=hz_tile?r->radius:r->radius*(r->model<HZ_LARGE?62.f/64:30.f/32);
            if (radius<160.f) continue;
            float lo=fmaxf(2800.f,4.f*radius)-258.f;
            float hi=(hz_tile && radius<300.f?11000.f:hz_tile && radius<480.f?16000.f:HZ94_RANGE)+258.f;
            dx=x-r->x; dy=y-r->y;
            float d=dx*dx+dy*dy;
            if (d<lo*lo || d>hi*hi) continue;
            if (n==sizeof hz111.refs/sizeof *hz111.refs) {
                hz111.full=true;
                hz111.overflows++;
                return false;
            }
            hz111.refs[n++]=k;
        }
    }
    hz111.first[49]=n;
    return true;
}
