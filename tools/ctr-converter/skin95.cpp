// Native post-pass for uncompressed osk-skin packs. See skin95.md.
#include "skin95.h"
#include <osk/pak.h>
#include <meshoptimizer.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
using Bytes = std::vector<u8>;
struct Profile {
    const char *name;
    u16 mid, far_dist;
    float ratio[2];
    unsigned rigid[2]; // dominant weight at which the second influence is dropped
};
static const Profile profiles[] = {
    {"Performance", 140, 540, {.32f,.11f}, {206,128}},
    {"Balanced",    215, 760, {.48f,.18f}, {235,182}},
    {"Quality",     340,1100, {.68f,.32f}, {249,224}},
};
struct Stats { u64 vertices=0, indices=0, weights=0, bones=0; };
static Stats stats[3];

static void check(bool valid, const char *reason) {
    if (!valid) throw std::runtime_error(reason);
}
template<class T> static T *at(Bytes &b, u32 offset, u32 count=1) {
    check(offset%alignof(T)==0 && offset+u64(count)*sizeof(T)<=b.size(), "invalid mesh section");
    return reinterpret_cast<T *>(b.data()+offset);
}
template<class T> static void append(Bytes &b, const std::vector<T> &values) {
    size_t off=b.size();
    b.resize(off+sizeof(T)*values.size());
    std::memcpy(b.data()+off,values.data(),b.size()-off);
}
struct Vertex {
    s16 pos[4];
    s8 normal[4];
    u16 uv[2];
    u8 color[4], tangent[4], bone[4], weight[4];
};
static_assert(sizeof(Vertex)==32);
struct Point {
    float p[3], attr[12]; // UV, normal, alpha, six bit planes of the palette ID
};

static Skin95Range simplify(Bytes &data, u32 base, const Vertex *v, const std::vector<Point> &points,
                            const std::vector<u32> &indices, unsigned pal, const Profile &p, int level,
                            const Stats &full) {
    const float weights[]={.08f,.08f,.02f,.02f,.02f,.05f,.04f,.04f,.04f,.04f,.04f,.04f};
    std::vector<u32> out(indices.size());
    size_t target=std::max<size_t>(24, size_t(indices.size()/3*p.ratio[level])*3);
    if (target<indices.size()) {
        out.resize(meshopt_simplifyWithAttributes(out.data(),indices.data(),indices.size(),
            points[0].p,points.size(),sizeof(Point),points[0].attr,sizeof(Point),weights,12,nullptr,
            target,level ? .08f : .03f,0,nullptr));
    } else out=indices;

    std::vector<int> remap(points.size(),-1), bone_map(pal,-1);
    std::vector<Skin95Ref> refs;
    std::vector<u16> local;
    Bytes palette;
    unsigned influences=0;
    for (u32 i:out) {
        if (remap[i]<0) {
            const Vertex &src=v[i];
            unsigned a=0,b=1;
            if (src.weight[b]>src.weight[a]) std::swap(a,b);
            for (unsigned k=2;k<4;k++) {
                if (src.weight[k]>src.weight[a]) { b=a; a=k; }
                else if (src.weight[k]>src.weight[b]) b=k;
            }
            unsigned sum=src.weight[a]+src.weight[b];
            u8 second=src.weight[a]>=p.rigid[level] ? 0 : (255*src.weight[b]+sum/2)/sum;
            Skin95Ref r{u16(i),{}, {u8(255-second),second}};
            for (unsigned k=0;k<2 && r.weight[k];k++) {
                u8 bone=src.bone[k?b:a];
                if (bone_map[bone]<0) {
                    bone_map[bone]=int(palette.size());
                    palette.push_back(bone);
                }
                r.bone[k]=u8(bone_map[bone]);
                influences++;
            }
            remap[i]=int(refs.size());
            refs.push_back(r);
        }
        local.push_back(u16(remap[i]));
    }
    Stats &st=stats[level+1];
    if (refs.empty() || (refs.size()==full.vertices && influences==full.weights && palette.size()==pal)) {
        st.vertices+=full.vertices; st.indices+=full.indices;
        st.weights+=full.weights; st.bones+=full.bones;
        return {};
    }
    st.vertices+=refs.size(); st.indices+=local.size(); st.weights+=influences; st.bones+=palette.size();
    Skin95Range r{base+u32(data.size()),u32(refs.size()),u32(local.size()),u32(palette.size())};
    append(data,palette);
    if (data.size()%2) data.push_back(0);
    append(data,refs);
    append(data,local);
    return r;
}

static void convert(Bytes &b, unsigned profile) {
    OskMeshHeader &h=*at<OskMeshHeader>(b,0);
    check(h.magic==OSK_MESH_MAGIC && h.version==OSK_MESH_VERSION,"bad OSKM");
    if (h.vertex_format!=OSK_VF_SKINNED) return;
    check(!(h.flags&SKIN95_FLAG),"already converted; use original packs");
    check(h.vertex_stride==32 && (h.flags&OSK_MESH_F_SKINNED) &&
          !(h.flags&~(OSK_MESH_F_SKINNED|OSK_MESH_F_MATANIM)), "unsupported skin layout");
    u32 base=h.reserved[0];
    OskSkinHeader &sh=*at<OskSkinHeader>(b,base);
    check(sh.magic==OSK_SKIN_MAGIC && sh.version==OSK_SKIN_VERSION && sh.submesh_count==h.submesh_count &&
          !(base&15) && h.index_offset+2ull*h.index_count<=base && h.vertex_offset+32ull*h.vertex_count<=base &&
          h.material_offset+112ull*h.material_count<=base && h.submesh_offset+36ull*h.submesh_count<=base,
          "invalid skin tail");
    auto subs=at<OskSubmesh>(b,h.submesh_offset,h.submesh_count);
    auto parts=at<OskSkinSubmesh>(b,sh.palette_offset,h.submesh_count);
    auto mats=at<OskMaterial>(b,h.material_offset,h.material_count);
    auto vertices=at<Vertex>(b,h.vertex_offset,h.vertex_count);
    auto idx=at<u16>(b,h.index_offset,h.index_count);
    const Profile &p=profiles[profile];
    Skin95Footer footer{SKIN95_MAGIC,base,p.mid,p.far_dist,h.submesh_count,u16(profile)};
    std::vector<Skin95Range> ranges;
    Bytes data;
    for (unsigned j=0;j<h.submesh_count;j++) {
        const auto &s=subs[j];
        unsigned pal=parts[j].palette_count;
        check(s.material<h.material_count && s.vertex_count<=65536 && s.index_count%3==0 &&
              u64(s.vertex_first)+s.vertex_count<=h.vertex_count && u64(s.index_first)+s.index_count<=h.index_count &&
              pal && pal<=OSK_SKIN_MAX_PALETTE,"invalid submesh");
        if (mats[s.material].shader_class==OSK_SHADER_FACEGEN || parts[j].body_part==30 ||
            parts[j].body_part==230) footer.mid=std::max<u16>(footer.mid,420);
        const Vertex *v=vertices+s.vertex_first;
        std::vector<Point> points(s.vertex_count);
        Stats full{s.vertex_count,s.index_count,0,pal};
        for (unsigned i=0;i<s.vertex_count;i++) {
            Point &q=points[i];
            for (unsigned k=0;k<3;k++) {
                q.p[k]=v[i].pos[k]*h.pos_scale[k];
                q.attr[2+k]=v[i].normal[k]/127.f;
            }
            for (unsigned k=0;k<2;k++) q.attr[k]=meshopt_dequantizeHalf(v[i].uv[k]);
            q.attr[5]=v[i].color[3]/255.f;
            unsigned sum=0;
            for (unsigned k=0;k<4;k++) if (v[i].weight[k]) {
                check(v[i].bone[k]<pal,"bad palette index");
                sum+=v[i].weight[k];
                full.weights++;
                for (unsigned bit=0;bit<6;bit++)
                    if (v[i].bone[k]&(1u<<bit)) q.attr[6+bit]+=v[i].weight[k]/255.f;
            }
            check(sum==255,"bad skin weights");
        }
        stats[0].vertices+=full.vertices; stats[0].indices+=full.indices;
        stats[0].weights+=full.weights; stats[0].bones+=full.bones;
        const auto first=idx+s.index_first;
        std::vector<u32> indices(first,first+s.index_count);
        for (u32 i:indices) check(i<s.vertex_count,"bad triangle");
        for (int l=0;l<2;l++) ranges.push_back(simplify(data,base,v,points,indices,pal,p,l,full));
    }
    if (data.empty()) return;
    data.resize(OSK_ALIGN_UP(data.size(),16u));
    append(data,ranges);
    append(data,std::vector<Skin95Footer>{footer});
    check(b.size()+data.size()<=UINT32_MAX,"mesh too large");
    // Both actor.c and player_body.c read only [reserved[0], EOF) for binding.
    // Keep that tail contiguous, including OSKJAW bytes after NUL names.
    auto shift=[&](u32 &off) {
        check(off>=base && off<b.size(),"invalid OSKW offset");
        off+=u32(data.size());
    };
    auto names=at<u32>(b,sh.bone_name_offset,sh.bone_count);
    for (unsigned i=0;i<sh.bone_count;i++) shift(names[i]);
    shift(sh.bone_hash_offset); shift(sh.inv_bind_offset); shift(sh.bone_name_offset);
    shift(sh.palette_offset); shift(sh.palette_index_offset);
    if (sh.skel_bone_offset) shift(sh.skel_bone_offset);
    if (h.reserved[1]>=base) shift(h.reserved[1]);
    shift(h.reserved[0]);
    h.flags|=SKIN95_FLAG;
    b.insert(b.begin()+base,data.begin(),data.end());
}

static void pack(const fs::path &src, const fs::path &dst, unsigned profile) {
    std::ifstream in(src,std::ios::binary);
    in.exceptions(std::ios::badbit|std::ios::failbit);
    OskPakHeader h;
    in.read((char *)&h,sizeof h);
    u64 size=fs::file_size(src);
    check(h.magic==OSK_PAK_MAGIC && h.version==1 && h.header_size==64 &&
          h.toc_offset<=size && 32ull*h.entry_count<=size-h.toc_offset &&
          h.names_offset<=size && h.names_size<=size-h.names_offset,"invalid OSKP");
    std::vector<OskPakEntry> toc(h.entry_count);
    in.seekg(h.toc_offset);
    in.read((char *)toc.data(),toc.size()*sizeof(OskPakEntry));
    std::ofstream out(dst,std::ios::binary);
    out.exceptions(std::ios::badbit|std::ios::failbit);
    auto align=[&]() {
        static const char zero[64]={};
        out.write(zero,(-u64(out.tellp()))&63);
        return u64(out.tellp());
    };
    out.write((char *)&h,sizeof h);
    for (auto &e:toc) {
        check(e.offset<=size && e.size<=size-e.offset,"invalid entry");
        Bytes b(e.size);
        in.seekg(e.offset);
        in.read((char *)b.data(),e.size);
        if (e.type==OSK_ASSET_MESH) {
            check(!e.flags && e.size==e.raw_size,"compressed mesh");
            convert(b,profile);
            e.size=e.raw_size=u32(b.size());
        }
        e.offset=align();
        out.write((char *)b.data(),b.size());
    }
    h.toc_offset=align();
    out.write((char *)toc.data(),toc.size()*sizeof(OskPakEntry));
    if (h.names_size) {
        Bytes names(h.names_size);
        in.seekg(h.names_offset);
        in.read((char *)names.data(),names.size());
        h.names_offset=u64(out.tellp());
        out.write((char *)names.data(),names.size());
    }
    out.seekp(0);
    out.write((char *)&h,sizeof h);
    out.close();
}

#ifdef _WIN32
int wmain(int argc, wchar_t **argv)
#else
int main(int argc, char **argv)
#endif
try {
    check(argc==4,"usage: osk-skin95 Performance|Balanced|Quality input.osk output.osk");
    unsigned profile=0;
    while (profile<3 && fs::path(argv[1])!=profiles[profile].name) profile++;
    check(profile<3,"unknown profile");
    fs::path dst(argv[3]), tmp=dst;
    tmp+=".tmp";
    check(!fs::exists(dst) && !fs::exists(tmp),"output or temporary file exists");
    try {
        pack(argv[2],tmp,profile);
        fs::rename(tmp,dst);
    } catch (...) {
        fs::remove(tmp);
        throw;
    }
    for (int i=0;i<3;i++) {
        auto &s=stats[i];
        std::cout<<"LOD"<<i<<" vertices "<<s.vertices<<" triangles "<<s.indices/3
                 <<" influences "<<s.weights<<" matrices "<<s.bones<<"\n";
    }
    return 0;
} catch (const std::exception &e) {
    std::cerr<<"skin95: "<<e.what()<<"\n";
    return 1;
}
