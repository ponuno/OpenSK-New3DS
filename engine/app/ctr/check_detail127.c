/* Host-only check. Compile with -ffunction-sections and --gc-sections to
 * exercise the CTR grass generator without starting the rest of the game. */
#define OSK_CTR 1
#define main host_grass_tests
#include "../../../tests/world_grass_test.c"
#undef main

bool decor126, grass127;
Stats138 stats138;
unsigned mode138;
const OskMeshHeader *templates138[TYPES138];
unsigned rocks126, detail126, thinned127;
OskGpuTexture osk_res_texture_gpu(OskResTexture h) { (void)h; return 0; }

static void check_ranges(unsigned split) {
    /* Reuse the one-triangle source and change the group start and tier size. */
    build_colors(1);
    Inst blades[16];
    for (unsigned i=0;i<16;i++) blades[i]=BS.dst[0];
    BS.dst=blades;
    BS.lay=osk_synth_layout(2,1,51,51);
    osk_synth_header((void *)BS.mem,&BS.lay,OSK_SYNTH_GRASS,2,1,51,51);
    s_grp[0]=(Grp){0,0,0,16,split,3,48,3,48};
    chunk_build_group(0);
    for (unsigned i=0;i<16;i++) chunk_build_instance(0,i);
    const OskSubmesh *sub=(const void *)(BS.mem+BS.lay.submesh_offset);
    const u16 *ix=(const void *)(BS.mem+BS.lay.index_offset);
    CHECK(sub[0].index_count==3*split);
    CHECK(sub[1].index_count==48-3*split);
    if (grass127) CHECK(sub[0].vertex_count+sub[1].vertex_count==48);
    for (unsigned tier=0;tier<2;tier++) {
        const OskSubmesh *s=sub+tier;
        for (unsigned i=s->index_first;i<s->index_first+s->index_count;i++) {
            CHECK(ix[i]<s->vertex_count);
            CHECK(s->vertex_first+ix[i]==i);
        }
    }
}

static void check_points(unsigned split,unsigned verts) {
    build_colors(1);
    Inst blades[16];
    for (unsigned i=0;i<16;i++) {
        blades[i]=BS.dst[0];
        blades[i].m[3]=i*33.f;
        blades[i].shade=100+i;
    }
    BS.dst=blades;
    BS.lay=osk_synth_layout(2,1,67,51);
    osk_synth_header((void *)BS.mem,&BS.lay,OSK_SYNTH_GRASS,2,1,67,51);
    s_grp[0]=(Grp){0,0,0,16,split,3,16*verts,3,24*verts};
    compact138[0]=1;
    BS.tris_far=0;
    chunk_build_group(0);
    for (unsigned i=0;i<16;i++) chunk_build_instance(0,i);
    CHECK(BS.vo==67 && BS.io==51 && BS.tris_far==split*verts/2);
    const OskSubmesh *sub=(const void *)(BS.mem+BS.lay.submesh_offset);
    const u16 *ix=(const void *)(BS.mem+BS.lay.index_offset);
    for (unsigned i=0;i<16;i++) {
        const OskSubmesh *s=sub+(i>=split);
        unsigned j=i>=split?i-split:i;
        CHECK(s->flags==PLANT138 && ix[s->index_first+j]==j && j*4<s->vertex_count);
        Plant138 point;
        memcpy(&point,BS.mem+BS.lay.vertex_offset+(s->vertex_first+j*4)*sizeof(OskSynthVert),sizeof point);
        CHECK(point.shade==100+i && point.up[2]==127 && point.m[3]==i*33.f);
    }
    compact138[0]=0;
}

int main(void) {
    CHECK(small_rock126(osk_path_key("Meshes\\Landscape\\Rocks\\Rocks01.nif")));
    CHECK(!small_rock126(osk_path_key("meshes/landscape/rocks/rockshelf01.nif")));
    CHECK(ground_cover126(osk_path_key("meshes/landscape/grass/waterkelptall01.nif")));
    CHECK(!ground_cover126(osk_path_key("meshes/landscape/grass/fieldgrass01.nif")));
    for (int flags=0;flags<4;flags++) {
        decor126=flags&1;
        grass127=flags&2;
        for (unsigned split=0;split<=16;split++) {
            check_ranges(split);
            check_points(split,12);
            check_points(split,16);
        }
        for (unsigned i=0;i<10000;i++) {
            float r=(i+0.5f)/10000;
            CHECK(grass_tier127(r,.35f,true)==(decor126 || i>=3500));
            CHECK(grass_tier127(r,.35f,false)==(i>=(grass127?2100:3500)));
        }
    }
    puts("PASS: D/G independently, 17 tier splits, near geometry, relative indices, 3/4-card points");
    return 0;
}
