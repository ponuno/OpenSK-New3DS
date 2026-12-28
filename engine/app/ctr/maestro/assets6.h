/* Only read the selected installed records. Never write game content to the SD. */
#include <osk/pak.h>
#include <osk/mesh.h>
#include <osk/landscape.h>
#include <math.h>

#define DATA "sdmc:/3ds/OpenSK/"
typedef struct {float pos[4],uv[4];} Vertex;
typedef struct {
    Vertex local[16];
    C3D_Tex tex;
    int nv,alpha;
    u64 key;
} Plant;
static Plant plants[3];
static const int types[]={1,2,17};

static bool record(const char *file,u64 key,u16 type,u32 offset,void *dst,u32 size)
{
    FILE *f=fopen(file,"rb");
    if (!f) return false;
    OskPakHeader h;
    OskPakEntry e;
    bool ok=false;
    if (fread(&h,sizeof h,1,f)!=1 || h.magic!=OSK_PAK_MAGIC ||
        h.entry_count>1000000 || h.toc_offset>0x78000000) goto done;
    u32 lo=0,hi=h.entry_count;
    while (lo<hi) {
        u32 m=(lo+hi)/2;
        if (fseek(f,h.toc_offset+m*sizeof e,SEEK_SET) || fread(&e,sizeof e,1,f)!=1) break;
        if (e.key<key) lo=m+1;
        else if (e.key>key) hi=m;
        else {
            if (e.type==type && !e.flags && e.offset<0x78000000 && offset<0x4000000 &&
                offset<=e.size && size<=e.size-offset && !fseek(f,e.offset+offset,SEEK_SET))
                ok=fread(dst,size,1,f)==1;
            break;
        }
    }
done:
    fclose(f);
    return ok;
}

static bool texture(Plant *p)
{
    FILE *f=fopen(DATA "maps58.idx","rb");
    if (!f) return false;
    u32 count,off=0;
    if (fread(&count,4,1,f)==1 && count<=9215) {
        for (u32 i=0;i<count;i++) {
            u64 key;
            u32 fields[3];
            if (fread(&key,8,1,f)!=1 || fread(fields,12,1,f)!=1) break;
            if (key==p->key && fields[1]==(128u<<16|128u) && fields[2]==0) {
                off=fields[0];
                break;
            }
        }
    }
    fclose(f);
    if (off<20 || off>0x78000000) return false;
    f=fopen(DATA "maps58.bin","rb");
    if (!f) return false;
    u64 key;
    u32 header[3];
    bool ok=!fseek(f,off-20,SEEK_SET) && fread(&key,8,1,f)==1 && key==p->key &&
        fread(header,12,1,f)==1 && header[0]==128 && header[1]==128 && !header[2] &&
        C3D_TexInit(&p->tex,128,128,GPU_RGBA4) && fread(p->tex.data,32768,1,f)==1;
    fclose(f);
    if (!ok) return false;
    C3D_TexSetFilter(&p->tex,GPU_LINEAR,GPU_LINEAR);
    C3D_TexSetWrap(&p->tex,GPU_REPEAT,GPU_REPEAT);
    C3D_TexFlush(&p->tex);
    return true;
}

static float half_float(u16 h)
{
    int exp=(h>>10)&31;
    if (exp==31) return NAN;
    return ldexpf((h&0x8000?-1.f:1.f)*((h&1023)+(exp?1024:0)),exp?exp-25:-24);
}

static bool load_plant(int id)
{
    Plant *p=&plants[id];
    OskGrassHeader g;
    OskGrassType type;
    OskMeshHeader h;
    OskMaterial material;
    u64 key=osk_grass_table_key(60);
    if (!record(DATA "world_tamriel.osk",key,5,0,&g,sizeof g) || g.magic!=OSK_GRASS_MAGIC ||
        g.version!=OSK_GRASS_VERSION || g.type_count<=(u32)types[id] || g.type_offset>0x100000 ||
        !record(DATA "world_tamriel.osk",key,5,g.type_offset+types[id]*sizeof type,&type,sizeof type)) return false;
    key=type.mesh_key;
    p->nv=id==2?16:12;
    if (!record(DATA "meshes.osk",key,1,0,&h,sizeof h) || h.magic!=OSK_MESH_MAGIC ||
        h.vertex_count!=(u32)p->nv || h.index_count!=h.vertex_count*3/2 ||
        h.submesh_count!=1 || h.material_count!=1 ||
        !((h.vertex_format==OSK_VF_STATIC && h.vertex_stride==20) ||
          (h.vertex_format==OSK_VF_STATIC_NM && h.vertex_stride==24))) return false;
    u16 idx[24],data[16*12];
    if (!record(DATA "meshes.osk",key,1,h.material_offset,&material,sizeof material) ||
        !record(DATA "meshes.osk",key,1,h.index_offset,idx,2*h.index_count) ||
        !record(DATA "meshes.osk",key,1,h.vertex_offset,data,h.vertex_count*h.vertex_stride)) return false;
    p->key=material.diffuse_key;
    p->alpha=material.alpha_ref;
    for (unsigned i=0;i<h.index_count;i++) {
        static const int quad[]={0,1,2,2,3,0};
        if (idx[i]!=4*(i/6)+quad[i%6]) return false;
    }
    for (int i=0;i<p->nv;i++) {
        const u16 *w=data+i*h.vertex_stride/2;
        const u8 *rgba=(const u8*)w+16;
        const s8 *normal=(const s8*)w+8;
        float xyz[3];
        for (int k=0;k<3;k++) {
            float t=(s16)w[k]*h.pos_scale[k]+h.pos_bias[k];
            if (!isfinite(t) || fabsf(t)>128) return false;
            xyz[k]=roundf(t*16)/16;
        }
        float u=half_float(w[6])*material.uv_scale[0]+material.uv_offset[0];
        float v=half_float(w[7])*material.uv_scale[1]+material.uv_offset[1];
        if (!isfinite(u) || !isfinite(v) || fabsf(u)>32 || fabsf(v)>32) return false;
        // Two-sided diffuse + ambient, evaluated once per template vertex.
        float ndl=fabsf(.36f*normal[0]-.48f*normal[1]+.8f*normal[2])/127;
        float light=(.55f+.45f*fminf(ndl,1))*(rgba[0]+rgba[1]+rgba[2])/765.f;
        p->local[i]=(Vertex){{xyz[0],xyz[2],-xyz[1],roundf(rgba[3]/32.f)/4},
                             {u,v,roundf(light*256)/256,1}};
    }
    return texture(p);
}
