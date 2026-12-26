// Host round-trip check: original.osk converted.osk. Compile without NDEBUG.
#include "skin95.h"
#include <osk/pak.h>
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>

struct Pak {
    std::ifstream in;
    std::vector<OskPakEntry> toc;
    Pak(const char *file):in(file,std::ios::binary) {
        in.exceptions(std::ios::badbit|std::ios::failbit);
        OskPakHeader h;
        in.read((char *)&h,sizeof h);
        toc.resize(h.entry_count);
        in.seekg(h.toc_offset);
        in.read((char *)toc.data(),toc.size()*sizeof(OskPakEntry));
    }
    std::vector<u8> load(unsigned i) {
        std::vector<u8> b(toc[i].size);
        in.seekg(toc[i].offset);
        in.read((char *)b.data(),b.size());
        return b;
    }
};

int main(int argc,char **argv) {
    assert(argc==3);
    Pak a(argv[1]), b(argv[2]);
    assert(a.toc.size()==b.toc.size());
    unsigned ranges=0, changed=0;
    for (unsigned i=0;i<a.toc.size();i++) {
        assert(a.toc[i].key==b.toc[i].key && a.toc[i].type==b.toc[i].type);
        auto orig=a.load(i), copy=b.load(i);
        if (orig==copy) continue;
        changed++;
        auto *h=(OskMeshHeader *)copy.data();
        const auto *old=(const OskMeshHeader *)orig.data();
        const auto *footer=(const Skin95Footer *)(copy.data()+h->reserved[0])-1;
        const auto *sh=(const OskSkinHeader *)(footer+1);
        const auto *parts=(const OskSkinSubmesh *)(copy.data()+sh->palette_offset);
        const auto *subs=(const OskSubmesh *)(copy.data()+h->submesh_offset);
        assert(footer->first==old->reserved[0] && (h->flags&SKIN95_FLAG));
        float w[]={1,0,0,0,0,1,0,0,0,0,1,0};
        for (unsigned j=0;j<h->submesh_count;j++) {
            unsigned pal=parts[j].palette_count;
            float eye[]={0,0,85};
            assert(!skin95_select(h,j,pal,w,eye,0));
            for (int l=0;l<2;l++) {
                float scale=h->sphere[3]>120 ? h->sphere[3]/120.f : 1.f;
                eye[0]=scale*(l ? footer->far_dist+1 : footer->mid+1);
                assert(!skin95_select(h,j,pal,w,eye,1) && !skin95_select(old,j,pal,w,eye,0));
                const auto *r=skin95_select(h,j,pal,w,eye,0);
                const auto *expected=(const Skin95Range *)footer-2*h->submesh_count+2*j+l;
                if (!expected->vertices) { assert(!r); continue; }
                assert(r==expected && r->indices%3==0);
                ranges++;
                auto refs=skin95_refs(copy.data(),r);
                auto idx=(const u16 *)(refs+r->vertices);
                for (u32 n=0;n<r->indices;n++) assert(idx[n]<r->vertices);
                for (u32 n=0;n<r->vertices;n++) {
                    const auto &v=refs[n];
                    assert(v.source<subs[j].vertex_count && v.weight[0]+v.weight[1]==255);
                    auto bones=copy.data()+h->vertex_offset+32*(subs[j].vertex_first+v.source)+24;
                    for (int k=0;k<2 && v.weight[k];k++) {
                        assert(v.bone[k]<r->palette);
                        u8 id=copy[r->offset+v.bone[k]];
                        assert(id<pal);
                        bool found=false;
                        for (int x=0;x<4;x++) found|=bones[x]==id && bones[x+4];
                        assert(found);
                    }
                }
            }
        }
        // Undo relocation; all bytes (including materials, bones, jaw and animation) must match.
        u32 delta=u32(copy.size()-orig.size());
        copy.erase(copy.begin()+footer->first,copy.begin()+h->reserved[0]);
        h=(OskMeshHeader *)copy.data();
        h->flags&=~SKIN95_FLAG;
        h->reserved[0]-=delta;
        if (h->reserved[1]>=h->reserved[0]) h->reserved[1]-=delta;
        auto *tail=(OskSkinHeader *)(copy.data()+h->reserved[0]);
        tail->bone_hash_offset-=delta; tail->bone_name_offset-=delta; tail->inv_bind_offset-=delta;
        tail->palette_offset-=delta; tail->palette_index_offset-=delta;
        if (tail->skel_bone_offset) tail->skel_bone_offset-=delta;
        auto names=(u32 *)(copy.data()+tail->bone_name_offset);
        for (unsigned k=0;k<tail->bone_count;k++) names[k]-=delta;
        assert(copy==orig);
    }
    assert(changed && ranges);
    std::cout<<changed<<" changed meshes, "<<ranges<<" ranges OK\n";
}
