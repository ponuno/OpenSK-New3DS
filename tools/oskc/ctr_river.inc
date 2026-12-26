// Riverwood packer, included by osk-ctr to share the BSA and tiled DDS path.
// Test 10: exterior scene plus lazy-loaded interior room files.
#include "terrain_convert.h"
#include "collision.h"
#include "anim_build.h"
#include "hkx.h"
#include "hkx_bsa.h"
#include "strings_table.h"
#include "../../engine/anim/anim.h"
#include "../../engine/gfx/ctr/npc.h"
#include "../../engine/gfx/ctr/river.h"
#include "../../engine/gfx/ctr/talk.h"
#include "../../engine/gfx/ctr/journal.h"
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <stdexcept>
#include <unordered_map>

float rw_origin_x = 4*4096.f, rw_origin_y = -13*4096.f;

namespace river {
static u32 exterior_world=0x3c;
using namespace osk::world;
using RGB = std::array<float, 3>;
struct Mesh {
    std::vector<RwPoint> points;
    std::vector<u32> indices;
    u32 tex = 0, cut = 0;
};
struct Tile {
    Mesh ground, distant;
    std::map<std::pair<u32,u32>, Mesh> groups;
};
struct RoomLight { float pos[3]; u32 radius; u8 rgb[3]; };
struct RoomBuild {
    std::vector<RoomLight> lights;
    Tile tile;
    std::map<std::string,u32> shapes;
    std::vector<u8> blob;
    std::vector<RwInstance> instances;
    std::string edid, file;
};
static RwHeader header{};
static Tile tiles[RW_PAGES];
static std::vector<RoomBuild> rooms;
static std::vector<Texture> images(1);
static std::map<std::string,u32> ids;
static std::map<u32,Texture> layers;
static float terrain[RW_H][RW_W], floor_z[RW_H][RW_W], wall[RW_H][RW_W];
static float canopy[RW_H][RW_W];
static s16 walk[RW_H][RW_W];
static unsigned swizzle(unsigned x,unsigned y,unsigned width);
static RGB sample(const Texture &t,float u,float v);
#include "ctr_npc.inc"
#include "ctr_dialogue.inc"
#include "ctr_journal.inc"

static unsigned swizzle(unsigned x, unsigned y, unsigned width) {
    constexpr unsigned b[] = {0,1,4,5,16,17,20,21};
    return (y/8*(width/8)+x/8)*64 + b[x%8] + 2*b[y%8];
}
static RGB sample(const Texture &t, float u, float v) {
    unsigned x = unsigned((u-std::floor(u))*t.w) % t.w;
    unsigned y = unsigned((v-std::floor(v))*t.h) % t.h;
    auto c = t.pixels[swizzle(x,y,t.w)];
    if (t.format==RW_FMT_RGB565)
        return {float(c>>11)/31, float((c>>5)&63)/63, float(c&31)/31};
    return {float(c>>12)/15, float((c>>8)&15)/15, float((c>>4)&15)/15};
}
static const Texture &layer(const LoadOrder &db, const BsaArchive &tex, u32 id) {
    auto [it, fresh] = layers.try_emplace(id);
    if (fresh) {
        RecordData l, t;
        u32 tx;
        std::string path;
        auto base = db.winner(id);
        if (base && db.read(*base,l) && l.get(tag("TNAM"),tx)) {
            auto set = db.winner(tx);
            if (set && db.read(*set,t)) path = norm_texture_path(t.zstring(tag("TX00")));
        }
        it->second = convert(tex, path.empty() ? "textures/landscape/dirt02.dds" : path, hd ? 128:64);
    }
    return it->second;
}

static float bilinear(const float *z, int stride, float a, float b) {
    return (1-b)*((1-a)*z[0]+a*z[1])+b*((1-a)*z[stride]+a*z[stride+1]);
}
static void land(const LoadOrder &db, const BsaArchive &tex, const LandData &data,
                 int page, int q, float water) {
    auto &mesh = tiles[page].ground;
    auto &meta = header.pages[page];
    meta.water = water;
    auto &quad = data.quad[q];
    const auto &base = layer(db,tex,quad.base_ltex);
    Texture map;
    if (visual) map.format=RW_FMT_RGB565;
    bool village=hd && rw_x(page)>=19456 && rw_x(page)<=25600 &&
                 rw_y(page)>=-46080 && rw_y(page)<=-39936;
    map.w = map.h = village ? 512:256;
    map.pixels.resize(map.w*map.h);
    int start = (q%2)*16+(q/2)*16*33;
    for (u32 y=0;y<map.h;++y) for (u32 x=0;x<map.w;++x) {
        float u = (x+.5f)*16/map.w, v = (y+.5f)*16/map.h;
        int i = int(u), j = int(v);
        float a=u-i, b=v-j;
        auto color = sample(base,u/4,-v/4);
        for (auto &l : quad.layers) {
            float w = std::clamp(bilinear(l.opacity+j*17+i,17,a,b),0.f,1.f);
            if (w <= 0) continue;
            auto c = sample(layer(db,tex,l.ltex),u/4,-v/4);
            for (int k=0;k<3;++k) color[k] += w*(c[k]-color[k]);
        }
        u16 pixel = 15;
        for (int k=0;k<3;++k) pixel |= int(color[k]*15+.5f) << (12-k*4);
        map.pixels[swizzle(x,y,map.w)] = visual ? rgb565(color[0],color[1],color[2],x,y) : pixel;
    }
    for (int y=0;y<128;++y) for (int x=0;x<128;++x) {
        float u=(x+.5f)/8, v=(y+.5f)/8;
        int i=int(u), j=int(v);
        int gx=rw_col(page)*128+x, gy=rw_row(page)*128+y;
        float z=bilinear(data.heights+start+j*33+i,33,u-i,v-j);
        terrain[gy][gx]=floor_z[gy][gx]=z;
        canopy[gy][gx]=z;
        wall[gy][gx]=-32768;
        if (z < water) meta.wet=1;
    }
    mesh.tex=images.size();
    images.push_back(std::move(map));
    for (int y=0;y<=16;++y) for (int x=0;x<=16;++x) {
        int i=start+y*33+x;
        RwPoint p{{{rw_x(page)-1024+x*128,rw_y(page)-1024+y*128,data.heights[i]},{}},{x/16.f,y/16.f}};
        auto n=data.normals+3*i;
        float sun=data.has_normals ? std::max(0.f,(RW_SUN_X*n[0]+RW_SUN_Y*n[1]+RW_SUN_Z*n[2])/127) : .8f;
        for (int k=0;k<3;++k)
            p.v.rgba[k]=(.57f+.43f*sun)*(data.has_colors ? data.colors[3*i+k]/255.f : 1);
        p.v.rgba[3]=1;
        mesh.points.push_back(p);
    }
    std::vector<u16> indices;
    terrain_quad_indices(indices);
    mesh.indices.assign(indices.begin(),indices.end());
}

// Project solid faces onto a walk grid. Retain low steps, decks and bridge
// spans as floors. Sample steep edges too: walls can be edge-on from above.
static void collide(const float *a,const float *b,const float *c,bool bridge) {
    float bx=b[0]-a[0], by=b[1]-a[1], bz=b[2]-a[2];
    float cx=c[0]-a[0], cy=c[1]-a[1], cz=c[2]-a[2];
    float det=bx*cy-cx*by, nx=by*cz-bz*cy, ny=bz*cx-bx*cz;
    if (det*det < nx*nx+ny*ny) {
        const float *corners[]={a,b,c,a};
        for (int k=0;k<3;++k) {
            auto p=corners[k], r=corners[k+1];
            int steps=1+int(std::max({std::abs(p[0]-r[0]),std::abs(p[1]-r[1]),std::abs(p[2]-r[2])})/10);
            for (int s=0;s<=steps;++s) {
                float t=float(s)/steps;
                int x=int(std::floor((p[0]+(r[0]-p[0])*t-rw_origin_x)/RW_STEP));
                int y=int(std::floor((p[1]+(r[1]-p[1])*t-rw_origin_y)/RW_STEP));
                if (x<0 || x>=RW_W || y<0 || y>=RW_H) continue;
                float z=p[2]+(r[2]-p[2])*t;
                if (visual) canopy[y][x]=std::max(canopy[y][x],z);
                if (z < terrain[y][x]+112) wall[y][x]=std::max(wall[y][x],z);
            }
        }
        return;
    }
    if (std::abs(det)<.01f) return;
    int x0=std::max(0,int((std::min({a[0],b[0],c[0]})-rw_origin_x)/RW_STEP));
    int y0=std::max(0,int((std::min({a[1],b[1],c[1]})-rw_origin_y)/RW_STEP));
    int x1=std::min(int(RW_W)-1,int((std::max({a[0],b[0],c[0]})-rw_origin_x)/RW_STEP));
    int y1=std::min(int(RW_H)-1,int((std::max({a[1],b[1],c[1]})-rw_origin_y)/RW_STEP));
    for (int y=y0;y<=y1;++y) for (int x=x0;x<=x1;++x) {
        float dx=rw_origin_x+(x+.5f)*RW_STEP-a[0], dy=rw_origin_y+(y+.5f)*RW_STEP-a[1];
        float u=(dx*cy-dy*cx)/det, v=(dy*bx-dx*by)/det;
        if (u<0 || v<0 || u+v>1) continue;
        float z=a[2]+u*bz+v*cz;
        if (visual) canopy[y][x]=std::max(canopy[y][x],z);
        if (z < terrain[y][x]+(bridge ? 800 : 90)) floor_z[y][x]=std::max(floor_z[y][x],z);
    }
}

static void append(Mesh &mesh, const std::vector<RwPoint> &v, const std::vector<u32> &idx) {
    for (auto i:idx) mesh.indices.push_back(mesh.points.size()+i);
    mesh.points.insert(mesh.points.end(),v.begin(),v.end());
}
static void model(const BsaArchive &tex, const NifFile &nif, const float *m,
                  float scale, const std::string &path, bool solid, Tile *room_tile) {
    bool interior = room_tile != nullptr;
    bool bridge=path.find("bridge")!=std::string::npos;
    for (auto &g:nif.geoms) {
        size_t n=g.pos.size()/3;
        auto &mat=g.mat;
        if (!n || !scale || g.editor_marker || g.tris.empty() || mat.kind==NifMaterial::EFFECT ||
            *std::max_element(g.tris.begin(),g.tris.end())>=n) continue;
        auto name=norm_texture_path(mat.textures[0]);
        if (name.empty() || name.find("_n.dds")!=std::string::npos) continue;
        // PICA has no Skyrim decal pass. Separate the overlay from its
        // receiver before quantization, retaining the painted vertex mask.
        bool decal=exterior_world!=0x3c && (mat.flags1&(SLSF1_DECAL|SLSF1_DYNAMIC_DECAL));
        std::vector<RwPoint> v(n);
        float lo[3]={1e8f,1e8f,1e8f}, hi[3]={-1e8f,-1e8f,-1e8f};
        for (size_t i=0;i<n;++i) {
            RwPoint &p=v[i];
            xform_point(m,&g.pos[3*i],p.v.xyz);
            if (decal && g.nrm.size()==3*n)
                for (int k=0;k<3;++k) for (int j=0;j<3;++j)
                    p.v.xyz[k]+=3.f*m[4*k+j]*g.nrm[3*i+j]/scale;
            float sun=0;
            for (int k=0;k<3;++k) {
                lo[k]=std::min(lo[k],p.v.xyz[k]);
                hi[k]=std::max(hi[k],p.v.xyz[k]);
                if (g.nrm.size()==3*n)
                    sun+=(RW_SUN_X*m[k]+RW_SUN_Y*m[k+4]+RW_SUN_Z*m[k+8])*g.nrm[3*i+k]/scale;
            }
            for (int k=0;k<3;++k)
                p.v.rgba[k]=(.55f+.45f*std::max(0.f,sun))*
                    ((mat.flags2&32) && g.col.size()==4*n ? std::max(.4f,g.col[i*4+k]) : 1.f);
            p.v.rgba[3]=decal && (mat.flags1&SLSF1_VERTEX_ALPHA) && g.col.size()==4*n ? g.col[i*4+3]:1;
            if (g.uv.size()==2*n) for (int k=0;k<2;++k)
                p.uv[k]=g.uv[2*i+k]*mat.uv_scale[k]+mat.uv_offset[k];
        }
        float size=std::max({hi[0]-lo[0],hi[1]-lo[1],hi[2]-lo[2]});
        int x=int(std::floor(((lo[0]+hi[0])*.5f-rw_origin_x)/RW_SIDE));
        int y=int(std::floor(((lo[1]+hi[1])*.5f-rw_origin_y)/RW_SIDE));
        if (interior ? size<10 : (size<45 || size>12000 || x<0 || x>=RW_COLS || y<0 || y>=RW_ROWS)) continue;
        auto &tile = interior ? *room_tile : tiles[y*RW_COLS+x];
        u32 &id=ids[name];
        if (!id) {
            id=images.size();
            int limit=name.find("branch")!=std::string::npos ? 128:64;
            if (hd) {
                limit=128;
                for (auto key:{"architecture","rock","stone","bridge","wood","road","cobble"})
                    if (name.find(key)!=std::string::npos) limit=256;
            }
            images.push_back(convert(tex,name,limit));
        }
        u32 cut=(mat.alpha_flags & 512) ? std::max(1,int(mat.alpha_threshold)) : (mat.alpha_flags & 1 ? 80:0);
        if (decal) cut=std::max(cut,64u);
        if (!interior && solid && !cut && size>60)
            for (size_t j=0;j+2<g.tris.size();j+=3)
                collide(v[g.tris[j]].v.xyz,v[g.tris[j+1]].v.xyz,v[g.tris[j+2]].v.xyz,bridge);
        auto &group=tile.groups[{id,cut}];
        group.tex=id;
        group.cut=cut;
        auto idx=g.tris;
        // Simplifying one half of a layered paving mesh independently can
        // push it straight back through the decal on uneven streets.
        bool paving=exterior_world!=0x3c && name.find("/solitude/sstonefloor")!=std::string::npos;
        if (idx.size()>96 && !decal && !paving) {
            size_t target=interior ? std::max<size_t>(48,idx.size()*40/100)
                                   : std::max<size_t>(48,idx.size()/(size<240 ? 6:3));
            float error=interior ? .012f:.024f;
            unsigned options=interior ? meshopt_SimplifyLockBorder:0;
            idx.resize(meshopt_simplify(idx.data(),g.tris.data(),g.tris.size(),g.pos.data(),n,12,
                                         target,error,options));
        }
        if (idx.empty()) continue;
        append(group,v,idx);
        if (interior || decal || size<330 || (cut && size<600)) continue;
        for (auto &p:v) {
            auto rgb=sample(images[id],p.uv[0],p.uv[1]);
            for (int k=0;k<3;++k) p.v.rgba[k]*=rgb[k];
        }
        append(tile.distant,v,idx);
    }
}

static void reduce(Mesh &m,size_t triangles) {
    if (m.indices.empty()) return;
    auto &v=m.points;
    auto &idx=m.indices;
    if (idx.size()>3*triangles) {
        std::vector<u32> tmp(idx.size());
        size_t len=meshopt_simplifySloppy(tmp.data(),idx.data(),idx.size(),v.front().v.xyz,
            v.size(),sizeof(RwPoint),triangles*3,1.f);
        if (len) { tmp.resize(len); idx.swap(tmp); }
    }
    meshopt_optimizeVertexCache(idx.data(),idx.data(),idx.size(),v.size());
    v.resize(meshopt_optimizeVertexFetch(v.data(),idx.data(),idx.size(),v.data(),v.size(),sizeof(RwPoint)));
    // 16-bit index draws need <= 65535 vertices: decimate further if a dense
    // texture group (forests, city walls) still exceeds that after the first pass.
    for (int pass=0;pass<10 && v.size()>65000 && triangles>32;++pass) {
        triangles=triangles*3/4;
        std::vector<u32> tmp(idx.size());
        size_t len=meshopt_simplifySloppy(tmp.data(),idx.data(),idx.size(),v.front().v.xyz,
            v.size(),sizeof(RwPoint),triangles*3,1.f);
        if (!len) break;
        tmp.resize(len); idx.swap(tmp);
        meshopt_optimizeVertexCache(idx.data(),idx.data(),idx.size(),v.size());
        v.resize(meshopt_optimizeVertexFetch(v.data(),idx.data(),idx.size(),v.data(),v.size(),sizeof(RwPoint)));
    }
}

static std::string building_name(const std::string &edid) {
    static const std::map<std::string,std::string> names={
        {"RiverwoodRiverwoodTrader","Riverwood Trader"},
        {"RiverwoodSvensHouse","Sven's House"},
        {"RiverwoodSleepingGiantInn","Sleeping Giant Inn"},
        {"RiverwoodGerdursHouse","Gerdur's House"},
        {"RiverwoodAlvorsHouse","Alvor's House"},
        {"RiverwoodFaendalsHouse","Faendal's House"},
    };
    auto it=names.find(edid);
    return it==names.end() ? edid : it->second;
}
static void append_bytes(std::vector<u8> &out,const void *p,size_t n) {
    const u8 *b=(const u8 *)p;
    out.insert(out.end(),b,b+n);
}
static void encode_mesh(std::vector<u8> &out,Mesh &m,RwRange &range) {
    if (m.indices.empty()) return;
    if (m.points.size()>65535) throw std::runtime_error("vertex overflow");
    while (out.size()%16) out.push_back(0);
    if (!range.draws++) range.offset=u32(out.size());
    RwDraw draw{0,u32(m.points.size()),u32(m.indices.size()),m.tex,{},0,m.cut};
    for (auto &v:m.points) for (int k=0;k<3;++k) draw.center[k]+=v.v.xyz[k]/draw.vertices;
    for (auto &v:m.points) {
        float d=0;
        for (int k=0;k<3;++k) d+=std::pow(v.v.xyz[k]-draw.center[k],2);
        draw.radius=std::max(draw.radius,std::sqrt(d));
    }
    draw.length=(sizeof(draw)+draw.vertices*sizeof(RwPoint)+2*draw.indices+15)&~15u;
    size_t before=out.size();
    append_bytes(out,&draw,sizeof(draw));
    for (auto &v:m.points) append_bytes(out,&v.v,sizeof(v.v));
    for (auto &v:m.points) append_bytes(out,v.uv,2*sizeof(float));
    std::vector<u16> indices(m.indices.begin(),m.indices.end());
    append_bytes(out,indices.data(),indices.size()*sizeof(indices[0]));
    out.resize(before+draw.length,0);
    range.size=u32(out.size())-range.offset;
}

// A draw uses 16-bit indices, so rooms whose texture group exceeds 65535
// vertices are split into several compact draws along triangle order.
static void encode_mesh_chunks(std::vector<u8> &out, Mesh &m, RwRange &range) {
    if (m.indices.empty()) return;
    if (m.points.size()<=65535) { encode_mesh(out,m,range); return; }
    std::vector<s32> remap(m.points.size(),-1);
    std::vector<u32> used, ci;
    std::vector<RwPoint> cv;
    auto flush=[&]() {
        if (ci.empty()) return;
        Mesh chunk;
        chunk.tex=m.tex; chunk.cut=m.cut;
        chunk.points.swap(cv); chunk.indices.swap(ci);
        encode_mesh(out,chunk,range);
        for (u32 v:used) remap[v]=-1;
        used.clear(); cv.clear(); ci.clear();
    };
    for (size_t t=0;t+2<m.indices.size();t+=3) {
        u32 a=m.indices[t],b=m.indices[t+1],c=m.indices[t+2];
        u32 fresh=0;
        if (remap[a]<0) ++fresh;
        if (b!=a && remap[b]<0) ++fresh;
        if (c!=a && c!=b && remap[c]<0) ++fresh;
        if (cv.size()+fresh>65535) flush();
        u32 tri[3]={a,b,c};
        for (int k=0;k<3;++k) {
            u32 v=tri[k];
            if (remap[v]<0) {
                remap[v]=s32(cv.size());
                cv.push_back(m.points[v]);
                used.push_back(v);
            }
            ci.push_back(u32(remap[v]));
        }
    }
    flush();
}

// Static exterior horizon approximation. Share the occlusion field across
// LAND, full meshes and distant geometry, never with physics.
// A per-texel lightmap composited into the high resolution albedo on the PC.
// The fine layer is a repeating high-pass of a real landscape texture.
static void bake_ground(Tile &tile,int page,const Texture &fine) {
    Texture &t=images[tile.ground.tex];
    if (t.w!=512) return;
    int shadows=0;
    for (unsigned y=0;y<t.h;++y) for (unsigned x=0;x<t.w;++x) {
        float gx=rw_col(page)*128+(x+.5f)*128/t.w, gy=rw_row(page)*128+(y+.5f)*128/t.h;
        float z=terrain[int(gy)][int(gx)];
        float occ=0;
        for (int r=-2;r<=2;++r) {
            for (float d=1.5f;d<100;d=d*1.14f+1) {
                int i=int(gx+d*(RW_SUN_X+.035f*r)), j=int(gy+d*(RW_SUN_Y+.045f*r));
                if (i<0 || i>=RW_W || j<0 || j>=RW_H) break;
                if (canopy[j][i]>z+20+d*RW_STEP*RW_SUN_Z) {
                    occ+=.2f; break;
                }
            }
        }
        float u=(x+.5f)/t.w,v=(y+.5f)/t.h;
        float fade=std::min(1.f,24*std::min({u,v,1-u,1-v}));
        float detail=sample(fine,u*6,v*6)[1]-sample(fine,u*6+.015625f,v*6+.015625f)[1];
        auto rgb=sample(t,u,v);
        float gain=1.f+fade*(std::clamp(detail*.62f,-.21f,.21f)+.10f-.34f*occ);
        t.pixels[swizzle(x,y,t.w)]=rgb565(rgb[0]*gain,rgb[1]*gain,rgb[2]*gain,x,y);
        shadows+=occ>.5f;
    }
    std::cout<<"LAND lightmap "<<page<<" 512x512 shadow texels "<<shadows<<'\n';
}
static void bake_visuals() {
    size_t vertices=0, shaded=0, contacts=0, lights=0;
    auto shade=[&](Mesh &m) {
        for (auto &point:m.points) {
            auto &v=point.v;
            float x=(v.xyz[0]-rw_origin_x)/RW_STEP, y=(v.xyz[1]-rw_origin_y)/RW_STEP;
            float z=v.xyz[2];
            auto height=[&](float i,float j) {
                if (i<0 || j<0 || i>=RW_W || j>=RW_H) return z;
                return canopy[int(j)][int(i)];
            };
            // Three offset sun rays. Smooth the angular edge at each blocker.
            float shadow=0;
            for (int ray=-1;ray<=1;++ray) {
                float occ=0;
                for (float d=3;d<100 && occ<1;d*=1.33f) {
                    float h=height(x+d*(RW_SUN_X+ray*.045f),y+d*(RW_SUN_Y+ray*.055f));
                    float above=h-z-16.f-d*RW_STEP*RW_SUN_Z;
                    occ=std::max(occ,std::min(1.f,above/(16.f+d*1.5f)));
                }
                shadow+=occ/3.f;
            }
            float ao=0;
            for (int dy=-1;dy<=1;++dy) for (int dx=-1;dx<=1;++dx) {
                if (!dx && !dy) continue;
                float near_h=height(x+2*dx,y+2*dy)-z-12;
                float far_h=height(x+6*dx,y+6*dy)-z-20;
                ao+=std::clamp(std::max(near_h/72.f,far_h/192.f),0.f,1.f)/8;
            }
            // Ease out where no neighbour data is available.
            float edge=std::clamp(std::min({x,y,RW_W-x,RW_H-y})/16.f,0.f,1.f);
            shadow*=edge; ao*=edge;
            ++vertices; shaded+=shadow>.25f; contacts+=ao>.25f;
            const float tint[]={1.06f,1.035f,1.f}, shade_strength[]={.25f,.19f,.105f};
            for (int k=0;k<3;++k)
                v.rgba[k]=std::min(1.f,v.rgba[k]*tint[k]*(1-shade_strength[k]*shadow)*(1-.19f*ao));
        }
    };
    if (hd && !layers.empty()) {
        // Select a non-flat layer so the detail signal survives downsampling.
        auto best=layers.begin();
        float contrast=0;
        for (auto it=layers.begin();it!=layers.end();++it) {
            float c=0;
            for (int i=0;i<256;++i) {
                float u=(i%16)/16.f,v=(i/16)/16.f;
                c+=std::abs(sample(it->second,u,v)[1]-sample(it->second,u+.015625f,v)[1]);
            }
            if (c>contrast) { contrast=c; best=it; }
        }
        for (int i=0;i<RW_PAGES;++i) bake_ground(tiles[i],i,best->second);
    }
    for (auto &t:tiles) {
        shade(t.ground); shade(t.distant);
        for (auto &g:t.groups) shade(g.second);
    }
    for (auto &room:rooms) {
        lights+=room.lights.size();
        if (room.lights.empty()) continue;
        for (auto &g:room.tile.groups) for (auto &p:g.second.points) {
            float light[3]={};
            for (const auto &l:room.lights) {
                float d2=0;
                for (int k=0;k<3;++k) {
                    float d=l.pos[k]-p.v.xyz[k]; d2+=d*d;
                }
                float w=1-std::sqrt(d2)/l.radius;
                if (w>0) for (int k=0;k<3;++k) light[k]+=w*w*l.rgb[k]/255.f;
            }
            for (int k=0;k<3;++k)
                p.v.rgba[k]=std::min(1.f,p.v.rgba[k]*(.94f+.52f*light[k]));
        }
    }
    auto opaque=std::count_if(images.begin(),images.end(),[](auto &t){return t.format==RW_FMT_RGB565;});
    std::cout<<"Visual bake: vertices "<<vertices<<" shadow "<<shaded<<" AO "<<contacts
             <<" room lights "<<lights<<" RGB565 "<<opaque<<" RGBA4 "<<images.size()-opaque<<'\n';
}

static int build_region(const LoadOrder &db,const BsaArchive &meshes,const BsaArchive &tex,
                        const std::string &outroot,int ridx,int cx,int cy,bool river,
                        const std::string &data_root) {
    std::filesystem::path outdir(outroot);
    header=RwHeader{};
    hd=visual && (river || exterior_world!=0x3c) && std::getenv("RW_HD");
    header.origin_cx=cx; header.origin_cy=cy;
    rw_origin_x=cx*RW_CELL_SIZE; rw_origin_y=cy*RW_CELL_SIZE;
    for (auto &t:tiles) t=Tile{};
    rooms.clear();
    images.resize(1);
    ids.clear();
    layers.clear();
    memset(terrain,0,sizeof(terrain)); memset(floor_z,0,sizeof(floor_z));
    for (int y=0;y<RW_H;++y) for (int x=0;x<RW_W;++x) wall[y][x]=-32768.f;
    memset(walk,0,sizeof(walk));
    std::string rtag="r"+std::to_string(ridx);
    std::cout<<"=== region "<<ridx<<" ("<<rtag<<") cells x "<<cx<<".."<<cx+RW_CELLS_X-1
             <<", y "<<cy<<".."<<cy+RW_CELLS_Y-1<<" ===\n";
    auto room_file=[&](int n) {
        char fn[24];
        if (river) snprintf(fn,sizeof(fn),"room%02d.bin",n);
        else snprintf(fn,sizeof(fn),"r%droom%02d.bin",ridx,n);
        return std::string(fn);
    };
    std::map<u32,int> cells;
    std::string error;
    std::map<u32,int> city_cells;
    for (auto &r:db.records()) {
        if ((r.parent_world!=0x3c && r.parent_world!=exterior_world) ||
            r.type!=tag("CELL") || (r.flags&REC_PERSISTENT)) continue;
        RecordData d;
        s32 xy[2];
        if (!db.read(r,d) || !d.get(tag("XCLC"),xy)) continue;
        int x=xy[0]-cx, y=xy[1]-cy;
        if (x<0 || x>=RW_CELLS_X || y<0 || y>=RW_CELLS_Y) continue;
        int p=2*(x+y*RW_COLS);
        if (r.parent_world!=0x3c) { city_cells[r.form_id]=p; continue; }
        cells[r.form_id]=p;
        float water=-30000;
        if (!d.get(tag("XCLW"),water) || !std::isfinite(water) || std::abs(water)>30000) water=-30000;
        header.pages[p].water=water;
        std::cout<<xy[0]<<","<<xy[1]<<" "<<d.zstring(tag("EDID"))<<" water "<<water<<'\n';
    }
    // SolitudeWorld inherits Tamriel's LAND where it has no local quadrant.
    std::set<int> overrides;
    if (!city_cells.empty()) for (auto &r:db.records())
        if (r.type==tag("LAND") && city_cells.count(r.parent_cell)) overrides.insert(city_cells.at(r.parent_cell));
    for (auto &r:db.records()) {
        if (r.type!=tag("LAND")) continue;
        bool local=city_cells.count(r.parent_cell);
        if (!local && (!cells.count(r.parent_cell) || overrides.count(cells.at(r.parent_cell)))) continue;
        int first=local?city_cells.at(r.parent_cell):cells.at(r.parent_cell);
        LandData data;
        RecordData d;
        if (!db.read(r,d) || !parse_land(db,r,d,data,&error) || !data.has_heights) return 1;
        for (int q=0;q<4;++q) land(db,tex,data,first+q%2+q/2*RW_COLS,q,header.pages[first].water);
    }
    for (auto &t:tiles) if (t.ground.points.empty()) {
        std::cerr<<"Missing LAND quadrant\n";
        return 1;
    }

    // Collect every exterior door whose partner lies in an interior cell.
    // Each distinct cell becomes one lazily-loaded room file. Pre-register the
    // six Riverwood interiors so their room00..room05 file names stay stable
    // when the grid grows to include the Whiterun Valley cells.
    std::map<u32,int> room_by_cell;
    if (river) {
        static const char *river_rooms[]={
            "RiverwoodRiverwoodTrader","RiverwoodSvensHouse","RiverwoodSleepingGiantInn",
            "RiverwoodGerdursHouse","RiverwoodAlvorsHouse","RiverwoodFaendalsHouse"};
        for (const char *redid : river_rooms) {
            const Record *cr=db.find_by_editor_id(tag("CELL"),redid);
            if (!cr || room_by_cell.count(cr->form_id)) continue;
            RoomBuild rb;
            rb.edid=redid;
            rb.file=room_file(int(rooms.size()));
            room_by_cell[cr->form_id]=int(rooms.size());
            rooms.push_back(std::move(rb));
        }
    }
    for (auto &r:db.records()) {
        if (r.type!=tag("REFR") || r.parent_world!=exterior_world ||
            (r.flags&(REC_DELETED|REC_IGNORED|REC_INITIALLY_DISABLED)) ||
            (exterior_world==0x3c && !cells.count(r.parent_cell) && !(r.flags&REC_PERSISTENT))) continue;
        RecordData ref;
        u32 id;
        float pose[6];
        if (!db.read(r,ref) || !ref.get(tag("NAME"),id) || !ref.get(tag("DATA"),pose)) continue;
        if (pose[0]<rw_origin_x-1024 || pose[0]>rw_origin_x+RW_SIDE*RW_COLS+1024 ||
            pose[1]<rw_origin_y-1024 || pose[1]>rw_origin_y+RW_SIDE*RW_ROWS+1024) continue;
        auto base=db.winner(id);
        if (!base || base->type!=tag("DOOR")) continue;
        auto tel=ref.find(tag("XTEL"));
        if (!tel || tel->size<28) continue;
        u32 inside_id;
        memcpy(&inside_id,tel->data,4);
        auto partner=db.winner(inside_id);
        if (!partner || partner->parent_world || !partner->parent_cell) continue;
        RecordData pd;
        float inside_pose[6];
        if (!db.read(*partner,pd) || !pd.get(tag("DATA"),inside_pose)) continue;
        auto back=pd.find(tag("XTEL"));
        if (!back || back->size<28) continue;
        u32 cell_id=partner->parent_cell;
        auto cellrec=db.winner(cell_id);
        if (!cellrec || cellrec->type!=tag("CELL") || cellrec->parent_world) continue;
        RecordData cd;
        if (!db.read(*cellrec,cd)) continue;
        std::string edid=cd.zstring(tag("EDID"));
        auto rit=room_by_cell.find(cell_id);
        int ri;
        if (rit==room_by_cell.end()) {
            RoomBuild rb;
            rb.edid=edid;
            rb.file=room_file(int(rooms.size()));
            ri=int(rooms.size());
            rooms.push_back(std::move(rb));
            room_by_cell[cell_id]=ri;
        } else ri=rit->second;
        if (header.doors>=RW_DOORS) { std::cerr<<"Too many doors\n"; return 1; }
        RwDoor &d=header.door[header.doors++];
        memset(&d,0,sizeof d);
        snprintf(d.file,sizeof(d.file),"%s",rooms[ri].file.c_str());
        snprintf(d.name,sizeof(d.name),"%s",building_name(edid).c_str());
        memcpy(d.outside_door,pose,12);
        memcpy(d.inside_spawn,tel->data+4,24);
        memcpy(d.inside_door,inside_pose,12);
        memcpy(d.outside_spawn,back->data+4,24);
        std::cout<<"door "<<edid<<" -> "<<rooms[ri].file<<" '"<<d.name<<"'\n";
    }
    if (!header.doors && river) { std::cerr<<"No Riverwood doors found\n"; return 1; }
    std::cout<<header.doors<<" doors, "<<rooms.size()<<" rooms\n";

    std::map<std::string,u32> ext_shapes;
    std::vector<u8> ext_blob;
    std::vector<RwInstance> ext_instances;
    std::map<std::string,unsigned> placements;
    std::map<std::string,NifFile> cache;
    std::map<std::string,std::vector<u8>> col_cache;
    unsigned models=0, trees=0;
    // In a fresh game the siege debris and intact streets are mutually
    // exclusive. XESP may point through several enable markers.
    auto enabled=[&](const RecordData &ref) {
        RecordData parent;
        auto link=ref.find(tag("XESP"));
        bool invert=false;
        for (int depth=0;link && link->size>=8 && depth<16;++depth) {
            u32 id;
            memcpy(&id,link->data,4);
            invert^=(link->data[4]&1)!=0;
            auto r=db.winner(id);
            if (!r || !db.read(*r,parent)) return true;
            link=parent.find(tag("XESP"));
            if (!link) return ((r->flags&REC_INITIALLY_DISABLED)==0)!=invert;
        }
        return true;
    };
    for (auto &r:db.records()) {
        if (r.type!=tag("REFR") || (r.flags&(REC_DELETED|REC_IGNORED|REC_INITIALLY_DISABLED))) continue;
        bool exterior=false;
        int ri=-1;
        if (r.parent_world==exterior_world && (exterior_world!=0x3c || cells.count(r.parent_cell) || (r.flags&REC_PERSISTENT))) exterior=true;
        else if (r.parent_cell && room_by_cell.count(r.parent_cell)) ri=room_by_cell.at(r.parent_cell);
        else continue;
        RecordData ref,obj;
        float pose[6], scale=1, m[12];
        u32 id;
        if (!db.read(r,ref) || !ref.get(tag("NAME"),id) || !ref.get(tag("DATA"),pose)) continue;
        if (exterior && (pose[0]<rw_origin_x-1024 || pose[0]>rw_origin_x+RW_SIDE*RW_COLS+1024 ||
            pose[1]<rw_origin_y-1024 || pose[1]>rw_origin_y+RW_SIDE*RW_ROWS+1024)) continue;
        if (exterior && exterior_world!=0x3c && !enabled(ref)) continue;
        auto base=db.winner(id);
        if (!base || !db.read(*base,obj)) continue;
        u32 type=base->type;
        if (visual && !exterior && type==tag("LIGH")) {
            auto d=obj.find(tag("DATA"));
            if (d && d->size>=12) {
                RoomLight l{};
                std::copy_n(pose,3,l.pos);
                memcpy(&l.radius,d->data+4,4);
                std::copy_n(d->data+8,3,l.rgb);
                if (l.radius) rooms[ri].lights.push_back(l);
            }
            continue;
        }
        if (type==tag("STAT") && (base->flags&REC_STAT_MARKER)) continue;
        if (type!=tag("STAT") && type!=tag("TREE") && type!=tag("MSTT") &&
            type!=tag("DOOR") && type!=tag("FLOR") && type!=tag("ACTI") &&
            type!=tag("FURN") && type!=tag("CONT")) continue;
        auto path=norm_path(obj.zstring(tag("MODL")));
        if (path.rfind("meshes/",0)==0) path.erase(0,7);
        if (path.empty() || path.find("marker")!=std::string::npos ||
            path.find("effects/")!=std::string::npos) continue;
        auto [it, fresh]=cache.try_emplace(path);
        if (fresh) {
            auto file=meshes.find("meshes/"+path);
            std::vector<u8> bytes;
            if (!file || !meshes.extract(*file,bytes)) continue;
            std::vector<u8> payload;
            ColStats stats{};
            if (convert_collision(bytes.data(),bytes.size(),ColOptions{},payload,stats,error) && !payload.empty())
                col_cache[path]=std::move(payload);
            NifParseOptions options;
            options.skinned=true; // Pine trees have wind bones. Keep their static bind pose.
            options.ref_root=true;
            if (!nif_parse(bytes.data(),bytes.size(),options,it->second,error)) {
                options.skinned=false;
                it->second=NifFile{};
                if (!nif_parse(bytes.data(),bytes.size(),options,it->second,error)) it->second=NifFile{};
            }
            for (auto &g:it->second.geoms) if (g.skinned && g.tris.empty()) {
                for (auto &part:g.skin.parts) for (size_t j=0;j+2<part.tris.size();j+=3) {
                    u32 a=part.tris[j],b=part.tris[j+1],c=part.tris[j+2];
                    if (std::max({a,b,c})>=part.vmap.size()) continue;
                    a=part.vmap[a]; b=part.vmap[b]; c=part.vmap[c];
                    if (a!=b && b!=c && a!=c) g.tris.insert(g.tris.end(),{a,b,c});
                }
            }
        }
        ++placements[path];
        if (path.find("landscape/trees/")!=std::string::npos) ++trees;
        ref.get(tag("XSCL"),scale);
        skyrim_ref_matrix(pose,pose+3,scale,m);
        auto col=col_cache.find(path);
        if (col!=col_cache.end() && !col->second.empty() && type!=tag("FLOR")) {
            if (exterior) {
                auto sit=ext_shapes.find(path);
                if (sit==ext_shapes.end()) {
                    ext_blob.resize((ext_blob.size()+15)&~size_t(15));
                    u32 off=u32(ext_blob.size());
                    ext_blob.insert(ext_blob.end(),col->second.begin(),col->second.end());
                    sit=ext_shapes.emplace(path,off).first;
                }
                RwInstance inst{sit->second,0,{}};
                memcpy(inst.matrix,m,sizeof(m));
                ext_instances.push_back(inst);
            } else {
                RoomBuild &rb=rooms[ri];
                auto sit=rb.shapes.find(path);
                if (sit==rb.shapes.end()) {
                    rb.blob.resize((rb.blob.size()+15)&~size_t(15));
                    u32 off=u32(rb.blob.size());
                    rb.blob.insert(rb.blob.end(),col->second.begin(),col->second.end());
                    sit=rb.shapes.emplace(path,off).first;
                }
                RwInstance inst{sit->second,1,{}};
                memcpy(inst.matrix,m,sizeof(m));
                rb.instances.push_back(inst);
            }
        }
        if (it->second.geoms.empty()) continue;
        model(tex,it->second,m,scale,path,type!=tag("FLOR"),exterior ? nullptr : &rooms[ri].tile);
        ++models;
    }
    for (int y=0;y<RW_H;++y) for (int x=0;x<RW_W;++x)
        walk[y][x]=wall[y][x]>floor_z[y][x]+36 ? RW_BLOCKED : int(std::round(floor_z[y][x]));
    std::vector<u8> npc_file, dialogue_file, journal_file;
    if (river) {
        if (!build_npcs(meshes,tex,data_root,npc_file)) { std::cerr<<"NPC build failed\n"; return 1; }
        std::cout<<"npcs.bin "<<npc_file.size()<<" bytes\n";
        if (!build_dialogue(db,data_root,dialogue_file)) { std::cerr<<"Dialogue build failed\n"; return 1; }
        if (!build_journal(db,data_root,journal_file)) { std::cerr<<"Journal build failed\n"; return 1; }
    }
    if (visual) {
        bake_visuals();
        header.reserved[0]=RW_VISUAL_TAG;
    }
    header.magic=RW_MAGIC;
    header.instances=u32(ext_instances.size());
    header.bytes=u32(ext_blob.size());
    std::cout<<"collision "<<header.instances<<" exterior instances "<<header.bytes<<" bytes\n";
    std::string outpath=(outdir/"regions"/(rtag+".bin")).string();
    if (std::getenv("RW_REPORT")) {
        std::ofstream report(outpath+".txt");
        for (auto &[path,count]:placements) {
            report<<count<<" "<<path<<'\n';
            for (auto &g:cache.at(path).geoms)
                report<<"    "<<g.tris.size()/3<<" tris  "<<g.mat.textures[0]<<" alpha "<<g.mat.alpha_flags
                      <<" cutoff "<<int(g.mat.alpha_threshold)<<" kind "<<g.mat.kind<<'\n';
        }
    }
    header.textures=images.size();
    std::cout<<models<<" models, "<<trees<<" tree meshes, "<<images.size()<<" textures\n";
    if (images.size()>RW_TEXTURES) return 1;
    std::ofstream out(outpath,std::ios::binary);
    auto write=[&](const auto *p,size_t n=1){out.write((const char*)p,n*sizeof(*p));};
    write(&header);
    write(walk,RW_H);
    write(ext_blob.data(),ext_blob.size());
    write(ext_instances.data(),ext_instances.size());
    for (auto &t:images) {
        u32 width=t.w|(t.format<<16);
        write(&width);write(&t.h);write(t.pixels.data(),t.pixels.size());
    }
    auto align=[&]() { while (u32(out.tellp())%16 && out) out.put(0); };
    auto emit=[&](Mesh &m,RwRange &range) {
        if (m.indices.empty()) return;
        if (m.points.size()>65535) throw std::runtime_error("vertex overflow");
        align();
        u32 begin=out.tellp();
        if (!range.draws++) range.offset=begin;
        RwDraw draw{0,u32(m.points.size()),u32(m.indices.size()),m.tex,{},0,m.cut};
        for (auto &v:m.points) for (int k=0;k<3;++k) draw.center[k]+=v.v.xyz[k]/draw.vertices;
        for (auto &v:m.points) {
            float d=0;
            for (int k=0;k<3;++k) d+=std::pow(v.v.xyz[k]-draw.center[k],2);
            draw.radius=std::max(draw.radius,std::sqrt(d));
        }
        draw.length=(sizeof(draw)+draw.vertices*sizeof(RwPoint)+2*draw.indices+15)&~15u;
        write(&draw);
        for (auto &v:m.points) write(&v.v);
        for (auto &v:m.points) write(v.uv,2);
        std::vector<u16> indices(m.indices.begin(),m.indices.end());
        write(indices.data(),indices.size());
        align();
        range.size=u32(out.tellp())-range.offset;
    };
    auto emit_vec=[&](std::vector<u8> &buf,Mesh &m,RwRange &range) {
        if (m.indices.empty()) return;
        if (m.points.size()>65535) throw std::runtime_error("vertex overflow");
        while (buf.size()%16) buf.push_back(0);
        u32 begin=u32(buf.size());
        if (!range.draws++) range.offset=begin;
        RwDraw draw{0,u32(m.points.size()),u32(m.indices.size()),m.tex,{},0,m.cut};
        for (auto &v:m.points) for (int k=0;k<3;++k) draw.center[k]+=v.v.xyz[k]/draw.vertices;
        for (auto &v:m.points) {
            float d=0;
            for (int k=0;k<3;++k) d+=std::pow(v.v.xyz[k]-draw.center[k],2);
            draw.radius=std::max(draw.radius,std::sqrt(d));
        }
        draw.length=(sizeof(draw)+draw.vertices*sizeof(RwPoint)+2*draw.indices+15)&~15u;
        const u8 *dp=(const u8*)&draw; buf.insert(buf.end(),dp,dp+sizeof(draw));
        for (auto &v:m.points) { const u8 *vp=(const u8*)&v.v; buf.insert(buf.end(),vp,vp+sizeof(v.v)); }
        for (auto &v:m.points) { const u8 *up=(const u8*)v.uv; buf.insert(buf.end(),up,up+2*sizeof(float)); }
        std::vector<u16> indices(m.indices.begin(),m.indices.end());
        const u8 *ip=(const u8*)indices.data(); buf.insert(buf.end(),ip,ip+indices.size()*sizeof(u16));
        while (buf.size()%16) buf.push_back(0);
        range.size=u32(buf.size())-range.offset;
    };
    unsigned resident=0, skipped_detail=0;
    std::vector<u8> dbuf;
    for (int p=0;p<RW_PAGES;++p) {
        auto &page=header.pages[p];
        auto &t=tiles[p];
        emit(t.ground,page.land);
        reduce(t.distant,1150);
        emit(t.distant,page.distant);
        resident+=page.land.size+page.distant.size;
        size_t total=0;
        for (auto &pair:t.groups) total+=pair.second.indices.size()/3;
        RwRange dr{}, best{};
        std::vector<u8> best_buf;
        for (int attempt=0;attempt<5;++attempt) {
            size_t budget_total=33000u>>attempt;
            dbuf.clear(); dr=RwRange{};
            for (auto &pair:t.groups) {
                auto &m=pair.second;
                size_t budget=std::max<size_t>(8,(m.indices.size()/3)*budget_total/std::max<size_t>(budget_total,total));
                reduce(m,budget);
                emit_vec(dbuf,m,dr);
            }
            if (dbuf.size()<=RW_SLOT_SIZE && dr.draws<=RW_DRAWS) { best_buf.swap(dbuf); best=dr; break; }
        }
        if (best.draws) {
            while (u32(out.tellp())%16) out.put(0);
            page.detail.offset=u32(out.tellp());
            page.detail.size=u32(best_buf.size());
            page.detail.draws=best.draws;
            out.write((const char*)best_buf.data(),best_buf.size());
        } else if (total>0) {
            skipped_detail++;
            std::cout<<"page "<<p<<" detail skipped (too large, source tris "<<total<<")\n";
        }
        std::cout<<p<<" wet "<<page.wet<<" low "<<page.distant.size<<" full "<<page.detail.size
                 <<" draws "<<page.detail.draws<<" source "<<total<<'\n';
    }
    header.length=out.tellp();
    out.seekp(0);
    write(&header);
    out.close();
    if (!out) return 1;
    std::cout<<header.length<<" bytes, resident geometry "<<resident<<'\n';

    // Write each interior as a self-contained room file. Room meshes use the
    // global texture table stored in scene.bin.
    std::filesystem::path roomdir=outdir/"rooms";
    std::filesystem::create_directories(roomdir);
    for (auto &rb:rooms) {
        std::vector<u8> mesh;
        RwRange range{};
        size_t triangles=0;
        for (auto &pair:rb.tile.groups) {
            auto &m=pair.second;
            meshopt_optimizeVertexCache(m.indices.data(),m.indices.data(),m.indices.size(),m.points.size());
            m.points.resize(meshopt_optimizeVertexFetch(m.points.data(),m.indices.data(),m.indices.size(),
                                                       m.points.data(),m.points.size(),sizeof(RwPoint)));
            triangles+=m.indices.size()/3;
            encode_mesh_chunks(mesh,m,range);
        }
        RwRoomHeader rh{};
        rh.magic=RW_ROOM_MAGIC;
        rh.draws=range.draws;
        rh.mesh_size=u32(mesh.size());
        rh.bytes=u32(rb.blob.size());
        rh.instances=u32(rb.instances.size());
        if (rh.mesh_size>RW_ROOM_SIZE || rh.draws>RW_DRAWS || rh.bytes>RW_ROOM_BLOB || rh.instances>8192) {
            std::cerr<<"room skipped (too large): "<<rb.file<<" ("<<rb.edid<<") tris "<<triangles
                     <<" mesh "<<rh.mesh_size<<" draws "<<rh.draws<<" col "<<rh.bytes<<" inst "<<rh.instances<<'\n';
            rb.file.clear();
            continue;
        }
        std::string path=(roomdir/rb.file).string();
        std::ofstream rout(path,std::ios::binary);
        rout.write((const char *)&rh,sizeof(rh));
        rout.write((const char *)rb.blob.data(),rb.blob.size());
        rout.write((const char *)rb.instances.data(),rb.instances.size()*sizeof(RwInstance));
        rout.write((const char *)mesh.data(),mesh.size());
        if (!rout) { std::cerr<<"Room write failed: "<<path<<'\n'; return 1; }
        std::cout<<rb.file<<" ("<<rb.edid<<") tris "<<triangles<<" bytes "<<rh.mesh_size
                 <<" draws "<<rh.draws<<" collision "<<rh.instances<<" instances "<<rh.bytes<<" bytes\n";
    }
    {
        // Drop doors whose room was skipped (too large for the 3DS room limits).
        u32 kept=0;
        for (u32 i=0;i<header.doors;++i) {
            bool ok=false;
            for (auto &rb:rooms) if (!rb.file.empty() && rb.file==header.door[i].file) { ok=true; break; }
            if (ok) { if (kept!=i) header.door[kept]=header.door[i]; ++kept; }
            else std::cout<<"door dropped (room skipped): '"<<header.door[i].name<<"'\n";
        }
        if (kept!=header.doors) std::cout<<"doors kept "<<kept<<" of "<<header.doors<<'\n';
        header.doors=kept;
        // The scene header was written before rooms were encoded; rewrite it
        // now that skipped rooms may have removed doors from the table.
        std::fstream hfix(outpath,std::ios::in|std::ios::out|std::ios::binary);
        if (hfix) { hfix.seekp(0); hfix.write((const char *)&header,sizeof(header)); }
    }
    if (river) {
        std::string path=(outdir/"npcs.bin").string();
        std::ofstream nout(path,std::ios::binary);
        nout.write((const char *)npc_file.data(),npc_file.size());
        if (!nout) { std::cerr<<"NPC write failed: "<<path<<'\n'; return 1; }
        path=(outdir/"dialogue.bin").string();
        std::ofstream dout(path,std::ios::binary);
        dout.write((const char *)dialogue_file.data(),dialogue_file.size());
        if (!dout) { std::cerr<<"Dialogue write failed: "<<path<<'\n'; return 1; }
        path=(outdir/"journal.bin").string();
        std::ofstream jout(path,std::ios::binary);
        jout.write((const char *)journal_file.data(),journal_file.size());
        if (!jout) { std::cerr<<"Journal write failed: "<<path<<'\n'; return 1; }
    }
    return 0;
}

// Region layout: blocks of 3x4 Tamriel cells (cw x ch). Every region with all
// 12 cells present in Skyrim.esm is packed into regions/rN.bin; regions.bin v2
// is a compact registry (header + fixed entries + flat door array) so it scales
// from a 2x3 test grid to the whole 40x24 Tamriel grid (960 regions).
// RW_BOUNDS="x0,y0,x1,y1" (inclusive cell bounds) selects a sub-grid;
// RW_WORLD=1 selects the whole Tamriel worldspace bounds (-57,-43)-(61,50).
static int build_world(const LoadOrder &db,const BsaArchive &meshes,const BsaArchive &tex,
                       const std::filesystem::path &outroot,int x0,int y0,int x1,int y1,
                       const std::string &data_root) {
    const int cw=3, ch=4;
    std::filesystem::create_directories(outroot/"rooms");
    std::filesystem::create_directories(outroot/"regions");
    for (auto &de : std::filesystem::directory_iterator(outroot/"rooms"))
        if (de.is_regular_file()) std::filesystem::remove(de.path());
    for (auto &de : std::filesystem::directory_iterator(outroot/"regions"))
        if (de.is_regular_file()) std::filesystem::remove(de.path());
    int cols=(x1-x0+1+cw-1)/cw, rows=(y1-y0+1+ch-1)/ch;
    std::vector<int> present(size_t(cols)*rows,0);
    for (auto &r:db.records()) {
        if (r.parent_world!=0x3c || r.type!=tag("CELL") || (r.flags&REC_PERSISTENT)) continue;
        RecordData d; s32 xy[2];
        if (!db.read(r,d) || !d.get(tag("XCLC"),xy)) continue;
        if (xy[0]<x0 || xy[0]>x1 || xy[1]<y0 || xy[1]>y1) continue;
        int cc=(xy[0]-x0)/cw, rr=(xy[1]-y0)/ch;
        present[size_t(rr)*cols+cc]++;
    }
    RwRegionsHeader rh2{};
    rh2.magic=RW_REGION_MAGIC; rh2.cols=cols; rh2.rows=rows; rh2.cell_w=cw; rh2.cell_h=ch;
    rh2.origin_x0=x0; rh2.origin_y0=y0;
    std::vector<RwRegionEntry> entries;
    std::vector<RwDoor> doors;
    int skipped=0;
    for (int rr=0;rr<rows;++rr) for (int cc=0;cc<cols;++cc) {
        int have=present[size_t(rr)*cols+cc];
        if (have!=cw*ch) {
            if (have) { std::cout<<"region skipped (partial "<<have<<"/"<<cw*ch<<" cells) at ("
                                 <<x0+cc*cw<<","<<y0+rr*ch<<")\n"; ++skipped; }
            continue;
        }
        int ridx=int(entries.size()), gx=x0+cc*cw, gy=y0+rr*ch;
        bool river=(gx==4 && gy==-13);
        if (build_region(db,meshes,tex,outroot.string(),ridx,gx,gy,river,data_root)!=0) {
            std::cerr<<"Region "<<ridx<<" ("<<gx<<","<<gy<<") build failed\n"; return 1;
        }
        RwRegionEntry e{};
        std::string fn="r"+std::to_string(ridx)+".bin";
        snprintf(e.file,sizeof(e.file),"%s",fn.c_str());
        e.cell_x=gx; e.cell_y=gy;
        e.door_off=u32(doors.size()); e.door_count=header.doors;
        doors.insert(doors.end(),header.door,header.door+header.doors);
        entries.push_back(e);
        std::cout<<"region entry "<<ridx<<" "<<fn<<" cells ("<<gx<<","<<gy<<") doors "<<header.doors
                 <<" textures "<<header.textures<<" bytes "<<header.length
                 <<" (built "<<entries.size()<<" of <= "<<cols*rows<<")\n";
    }
    if (entries.empty()) { std::cerr<<"No regions built\n"; return 1; }
    rh2.count=u32(entries.size());
    rh2.entries_off=sizeof(RwRegionsHeader);
    rh2.doors_off=u32(rh2.entries_off+entries.size()*sizeof(RwRegionEntry));
    rh2.door_total=u32(doors.size());
    std::string regpath=(outroot/"regions.bin").string();
    std::ofstream regout(regpath,std::ios::binary);
    regout.write((const char *)&rh2,sizeof(rh2));
    regout.write((const char *)entries.data(),entries.size()*sizeof(RwRegionEntry));
    if (!doors.empty()) regout.write((const char *)doors.data(),doors.size()*sizeof(RwDoor));
    if (!regout) { std::cerr<<"regions.bin write failed: "<<regpath<<'\n'; return 1; }
    std::cout<<"regions.bin "<<rh2.count<<" regions ("<<cols<<"x"<<rows<<" grid of "<<cw<<"x"<<ch
             <<" cells), "<<doors.size()<<" doors, skipped partial "<<skipped<<", "<<regout.tellp()
             <<" bytes -> "<<regpath<<'\n';
    return 0;
}

static int build(const LoadOrder &db,const BsaArchive &meshes,const BsaArchive &tex,const char *output,
                 const std::string &data_root) {
    std::filesystem::path outarg(output);
    std::filesystem::path outroot=outarg.filename()=="regions.bin" ? outarg.parent_path() : outarg;
    int x0=4,y0=-13,x1=9,y1=-2;
    if (std::getenv("RW_SOLITUDE")) {
        const auto *city=db.find_by_editor_id(tag("WRLD"),"SolitudeWorld");
        if (!city) return 1;
        exterior_world=city->form_id;
        return build_world(db,meshes,tex,outroot,-16,24,-11,27,data_root);
    }
    if (const char *w=std::getenv("RW_WORLD"); w && w[0] && w[0]!='0') {
        // The world grid origin is aligned to the Riverwood 3x4 block at
        // cells (4,-13) so that block stays region 0 of its grid cell
        // (index 40*7+20 = 300) and NPCs/dialogue/journal build for it.
        x0=-56; y0=-41; x1=61; y1=50;
    }
    if (const char *b=std::getenv("RW_BOUNDS"); b && sscanf(b,"%d,%d,%d,%d",&x0,&y0,&x1,&y1)==4) {
        // explicit bounds override both defaults and RW_WORLD
    }
    std::cout<<"region grid bounds cells x "<<x0<<".."<<x1<<" y "<<y0<<".."<<y1<<"\n";
    return build_world(db,meshes,tex,outroot,x0,y0,x1,y1,data_root);
}
} // namespace river
