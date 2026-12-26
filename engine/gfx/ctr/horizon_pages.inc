// One fixed linear texture and scratch arrays sized to the busiest page.
// No per-crossing heap churn. draw_horizon runs after acquire_frame, so
// the previous frame has finished sampling before we overwrite the atlas.
static bool hz_open_pages(void) {
    FILE *f=open_data_file("oct94.bin","rb");
    if (!f) return false;
    unsigned models=0,refs=0;
    if (fread(&hz_dir,sizeof hz_dir,1,f)!=1 || hz_dir.magic!=HZ94_MAGIC ||
        fseek(f,0,SEEK_END)) goto fail;
    long length=ftell(f);
    if (length<0) goto fail;
    for (unsigned i=0;i<HZ94_PAGES;++i) {
        HzPage p=hz_dir.pages[i];
        if (!p.refs) continue;
        if (!p.models || p.models>HZ94_MAX_MODELS || p.refs>HZ94_MAX_REFS ||
            p.tile<8 || p.tile>64 || !p.rows || p.rows>HZ_ATLAS || (p.rows&7) ||
            p.offset<sizeof hz_dir || p.offset>(unsigned long)length) goto fail;
        unsigned bytes=p.models*HZ_VIEWS*HZ_VIEWS*sizeof(HzCrop)+p.rows*HZ_ATLAS*2+
                       p.refs*(sizeof(HzRef)+sizeof(float));
        if (bytes>(unsigned long)length-p.offset) goto fail;
        if (p.models>models) models=p.models;
        if (p.refs>refs) refs=p.refs;
    }
    if (!models || !refs) goto fail;
    hz_crops=malloc(models*HZ_VIEWS*HZ_VIEWS*sizeof *hz_crops);
    hz_refs=malloc(refs*sizeof *hz_refs);
    hz_next=malloc(refs*sizeof *hz_next);
    hz_bridge=malloc(refs*sizeof *hz_bridge);
    if (!hz_crops || !hz_refs || !hz_next || !hz_bridge ||
        !C3D_TexInit(hz_atlas,HZ_ATLAS,HZ_ATLAS,GPU_RGBA4)) goto fail;
    C3D_TexSetFilter(hz_atlas,GPU_LINEAR,GPU_LINEAR);
    C3D_TexSetWrap(hz_atlas,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
    hz_file=f;
    return true;
fail:
    free(hz_crops); hz_crops=NULL;
    free(hz_refs); hz_refs=NULL;
    free(hz_next); hz_next=NULL;
    free(hz_bridge); hz_bridge=NULL;
    fclose(f);
    record("Invalid or unavailable oct94; trying legacy horizon",false);
    return false;
}

static bool hz_stream(float x,float y) {
    if (hz_page>=0) {
        float dx=x-(HZ94_X+hz_page%HZ94_COLS)*HZ94_SIDE;
        float dy=y-(HZ94_Y+hz_page/HZ94_COLS)*HZ94_SIDE;
        // Half the halo slack on each axis (including diagonal crossings).
        if (dx>=-HZ94_PAD/2 && dy>=-HZ94_PAD/2 &&
            dx<HZ94_SIDE+HZ94_PAD/2 && dy<HZ94_SIDE+HZ94_PAD/2) return hz_tile!=0;
    }
    int i=(int)floorf(x/HZ94_SIDE)-HZ94_X,j=(int)floorf(y/HZ94_SIDE)-HZ94_Y;
    if (i<0 || j<0 || i>=HZ94_COLS || j>=HZ94_ROWS) return false;
    hz_page=j*HZ94_COLS+i;
    HzPage p=hz_dir.pages[hz_page];
    hz_tile=0;
    if (!p.refs) return false;
    unsigned crops=p.models*HZ_VIEWS*HZ_VIEWS;
    if (fseek(hz_file,p.offset,SEEK_SET) ||
        fread(hz_crops,sizeof *hz_crops,crops,hz_file)!=crops) goto fail;
    for (unsigned k=0;k<crops;++k) {
        HzCrop c=hz_crops[k];
        if (c.w<2 || c.h<2 || c.x+c.w>HZ_ATLAS || c.y+c.h>p.rows ||
            c.left+c.w>p.tile || c.top+c.h>p.tile) goto fail;
    }
    unsigned bytes=p.rows*HZ_ATLAS*2;
    if (fread(hz_atlas->data,1,bytes,hz_file)!=bytes ||
        fread(hz_refs,sizeof *hz_refs,p.refs,hz_file)!=p.refs) goto fail;
    GSPGPU_FlushDataCache(hz_atlas->data,bytes);
    memset(hz_heads,0xff,sizeof hz_heads);
    float heights[256];
    for (unsigned k=0;k<p.refs;++k) {
        if (!(k%256)) {
            unsigned n=p.refs-k>256?256:p.refs-k;
            if (fread(heights,sizeof(float),n,hz_file)!=n) goto fail;
        }
        HzRef *r=hz_refs+k;
        if (r->model>=p.models || !isfinite(r->x+r->y+r->z+r->co+r->si+r->radius+heights[k%256]) ||
            fabsf(r->x)>500000 || fabsf(r->y)>500000 || r->radius<=0 || r->radius>100000) goto fail;
        hz_bridge[k]=(struct HzBridge){r->z,0};
        r->z=heights[k%256];
        int bx=(int)floorf(r->x/HZ_BIN_SIZE)-HZ_X0/8;
        int by=(int)floorf(r->y/HZ_BIN_SIZE)-HZ_Y0/8;
        if (bx<0 || by<0 || bx>=HZ_BINS_X || by>=HZ_BINS_Y) continue;
        hz_next[k]=hz_heads[by][bx]; hz_heads[by][bx]=k;
    }
    hz_tile=p.tile;
    return true;
fail:
    record("Unreadable oct94 page; cards disabled in this region",false);
    return false;
}
