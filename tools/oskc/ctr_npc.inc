// Convert a small set of Skyrim townsfolk meshes + the humanoid idle/walk clips
// into npcs.bin for the 3DS runtime. Included by ctr_river.inc inside namespace river.
using Mat34 = std::array<float, 12>;
static Mat34 npc_ident() { return {1,0,0,0, 0,1,0,0, 0,0,1,0}; }
static Mat34 npc_mul(const Mat34 &a, const Mat34 &b) {
    Mat34 o{};
    for (int r=0;r<3;++r) for (int c=0;c<4;++c) {
        o[r*4+c] = a[r*4]*b[c] + a[r*4+1]*b[4+c] + a[r*4+2]*b[8+c] + (c==3 ? a[r*4+3] : 0.f);
    }
    return o;
}
static bool npc_inverse(const Mat34 &m, Mat34 &o) {
    double a=m[0], b=m[1], c=m[2], d=m[4], e=m[5], f=m[6], g=m[8], h=m[9], i=m[10];
    double det=a*(e*i-f*h)-b*(d*i-f*g)+c*(d*h-e*g);
    if (std::fabs(det)<1e-12) return false;
    double inv=1.0/det;
    Mat34 r{};
    r[0]=(float)((e*i-f*h)*inv); r[1]=(float)((c*h-b*i)*inv); r[2]=(float)((b*f-c*e)*inv);
    r[4]=(float)((f*g-d*i)*inv); r[5]=(float)((a*i-c*g)*inv); r[6]=(float)((c*d-a*f)*inv);
    r[8]=(float)((d*h-e*g)*inv); r[9]=(float)((b*g-a*h)*inv); r[10]=(float)((a*e-b*d)*inv);
    r[3]=-(r[0]*m[3]+r[1]*m[7]+r[2]*m[11]);
    r[7]=-(r[4]*m[3]+r[5]*m[7]+r[6]*m[11]);
    r[11]=-(r[8]*m[3]+r[9]*m[7]+r[10]*m[11]);
    o=r; return true;
}
static void npc_xform(const Mat34 &m, float x, float y, float z, float out[3]) {
    out[0]=m[0]*x+m[1]*y+m[2]*z+m[3];
    out[1]=m[4]*x+m[5]*y+m[6]*z+m[7];
    out[2]=m[8]*x+m[9]*y+m[10]*z+m[11];
}

struct NpcTempBatch {
    std::vector<NpcVert> verts;
    std::vector<float> uvs;
    std::vector<uint16_t> indices;
};
static void npc_append_unit(NpcTempBatch &dst, std::vector<NpcVert> &verts, std::vector<float> &uvs,
                            const std::vector<uint32_t> &idx,float quality=.22f,float error=.025f) {
    if (verts.empty() || idx.empty()) return;
    // Border-locked simplification keeps clothing/body seams together.
    std::vector<uint32_t> inds=idx;
    if (inds.size()>60) {
        size_t target=std::max<size_t>(18,inds.size()*quality);
        std::vector<uint32_t> tmp(inds.size());
        size_t n=meshopt_simplify(tmp.data(),inds.data(),inds.size(),(const float *)verts.data(),
                                  verts.size(),sizeof(NpcVert),target,error,meshopt_SimplifyLockBorder);
        if (n>=3) { tmp.resize(n); inds.swap(tmp); }
    }
    std::vector<int> remap(verts.size(),-1);
    for (uint32_t &i:inds) {
        if (i>=verts.size()) continue;
        if (remap[i]<0) {
            remap[i]=(int)dst.verts.size();
            dst.verts.push_back(verts[i]);
            dst.uvs.push_back(uvs[i*2]); dst.uvs.push_back(uvs[i*2+1]);
        }
        uint32_t ni=(uint32_t)remap[i];
        if (ni>65535) continue;
        dst.indices.push_back((uint16_t)ni);
    }
}

static bool build_npcs(const BsaArchive &meshes,const BsaArchive &tex,const std::string &data_root,
                       std::vector<u8> &outfile) {
    std::string error;
    const std::string anim_path=data_root+"Skyrim - Animations.bsa";
    oskanim::HkxBsa anim_bsa;
    if (!anim_bsa.open(anim_path,&error)) {
        std::cerr<<"NPC animations BSA missing: "<<anim_path<<" ("<<error<<")\n";
        return false;
    }
    auto load_hkx=[&](const std::string &path,oskanim::HkxPack &pk) {
        const auto *f=anim_bsa.find(path); std::vector<u8> d;
        if (!f || !anim_bsa.extract(*f,d,&error) || !pk.parse(d,&error)) {
            std::cerr<<"NPC hkx failed: "<<path<<" ("<<error<<")\n"; return false;
        }
        return true;
    };
    struct RigBuild {
        std::vector<u8> osks,idle,walk;
        OskAnimSkeleton host{};
        OskAnimMat34 bind[OSK_ANIM_MAX_BONES]{};
    };
    oskanim::AnimBuildOptions aopt;
    auto load_rig=[&](const char *skel_path,const char *idle_path,const char *walk_path,RigBuild &rb)->bool {
        oskanim::HkxPack sp; std::vector<oskanim::HkxSkeleton> sks;
        if (!load_hkx(skel_path,sp) || !oskanim::hkx_read_skeletons(sp,sks,&error)) {
            std::cerr<<"NPC skeleton failed: "<<skel_path<<" ("<<error<<")\n"; return false;
        }
        const oskanim::HkxSkeleton *sk=oskanim::anim_pick_skeleton(sks);
        rb.osks=oskanim::anim_build_osks(*sk,aopt);
        if (rb.osks.empty() || osk_anim_skeleton_bind(&rb.host,rb.osks.data(),rb.osks.size(),0)!=OSK_OK) {
            std::cerr<<"NPC OSKS bind failed: "<<skel_path<<'\n'; return false;
        }
        auto clip=[&](const char *path,std::vector<u8> &pl)->bool {
            oskanim::HkxPack ap; oskanim::HkxSplineAnim an; oskanim::HkxBinding bd;
            if (!load_hkx(path,ap) || !oskanim::hkx_read_animation(ap,an,bd,&error)) {
                std::cerr<<"NPC clip failed: "<<path<<" ("<<error<<")\n"; return false;
            }
            oskanim::AnimStats st;
            pl=oskanim::anim_build_oska(*sk,0,an,bd,aopt,&st,&error);
            std::cout<<"npc clip "<<path<<" "<<pl.size()<<" bytes, "<<st.frames<<" keys, "<<an.duration<<" s\n";
            return !pl.empty();
        };
        if (!clip(idle_path,rb.idle) || !clip(walk_path,rb.walk)) return false;
        OskAnimPose bp; osk_anim_pose_bind(&rb.host,&bp);
        osk_anim_model_matrices(&rb.host,&bp,rb.bind);
        std::cout<<"npc rig '"<<skel_path<<"' bones "<<rb.host.bone_count<<" osks "<<rb.osks.size()<<'\n';
        return true;
    };
    std::vector<RigBuild> rigs(RW_NPC_RIGS);
    if (!load_rig("meshes/actors/character/character assets/skeleton.hkx",
                  "meshes/actors/character/animations/male/mt_idle.hkx",
                  "meshes/actors/character/animations/male/mt_walkforward.hkx",rigs[0]) ||
        !load_rig("meshes/actors/character/character assets female/skeleton_female.hkx",
                  "meshes/actors/character/animations/female/mt_idle.hkx",
                  "meshes/actors/character/animations/female/mt_walkforward.hkx",rigs[1])) return false;

    struct ModelSpec { const char *name; int rig; std::vector<std::string> parts; };
    std::vector<ModelSpec> specs={
        {"villager",0,{
            "actors/character/character assets/malebody_0.nif",
            "actors/character/character assets/malehead.nif",
            "actors/character/character assets/malehands_0.nif",
            "actors/character/character assets/malefeet_0.nif",
            "clothes/farmclothes01/torsom_0.nif",
            "clothes/farmclothes01/bootsm_0.nif",
        }},
        {"guard",0,{
            "actors/character/character assets/malebody_0.nif",
            "actors/character/character assets/malehead.nif",
            "actors/character/character assets/malehands_0.nif",
            "actors/character/character assets/malefeet_0.nif",
            "armor/iron/male/cuirassheavy_0.nif",
            "armor/iron/male/boots_0.nif",
            "armor/iron/male/gauntlets_0.nif",
            "armor/iron/male/helmet.nif",
        }},
        {"woman",1,{
            "actors/character/character assets/femalebody_0.nif",
            "actors/character/character assets/femalehead.nif",
            "actors/character/character assets/femalehands_0.nif",
            "actors/character/character assets/femalefeet_0.nif",
            "clothes/farmclothes01/torsof_0.nif",
            "clothes/farmclothes01/shoesf_0.nif",
        }},
    };
    if (portraits) {
        // Same order as the dialogue roster. Clothing meshes already contain
        // exposed skin: adding the full body underneath causes intersections.
        specs.clear();
        auto resident=[&](const char *name,int id,int rig,std::string outfit,std::string boots) {
            char face[128];
            snprintf(face,sizeof(face),"actors/character/facegendata/facegeom/skyrim.esm/%08x.nif",id);
            specs.push_back({name,rig,{face,outfit+"_0.nif",boots+"_0.nif",
                rig?"actors/character/character assets/femalehands_0.nif":"actors/character/character assets/malehands_0.nif"}});
        };
        resident("Alvor",0x13475,0,"clothes/blacksmith/m/torso","clothes/blacksmith/m/shoes");
        resident("Ralof",0x2bf9d,0,"armor/iron/male/cuirassheavy","armor/iron/male/boots");
        specs.back().parts.back()="armor/iron/male/gauntlets_0.nif";
        resident("Sven",0x1347f,0,"clothes/farmclothes01/torsom","clothes/farmclothes01/bootsm");
        resident("Faendal",0x13480,0,"clothes/farmclothes04/robem","clothes/farmclothes04/bootsm");
        resident("Camilla",0x1347b,1,"clothes/farmclothes01/torsof","clothes/farmclothes01/shoesf");
        resident("Gerdur",0x1347c,1,"clothes/farmclothes04/robef","clothes/farmclothes04/bootsf");
        resident("Orgnar",0x13479,0,"clothes/barkeeper/m/torso","clothes/barkeeper/m/shoe");
        resident("Delphine",0x13478,1,"clothes/barkeeper/f/torso","clothes/barkeeper/f/shoes");
        resident("Lucan",0x1347a,0,"clothes/farmclothes02/m/torso","clothes/farmclothes02/m/shoes");
        auto distant=specs;
        specs.insert(specs.end(),distant.begin(),distant.end());
    }
    struct BuildModel {
        std::vector<NpcPalette> palette;
        std::map<std::pair<u32,u32>,NpcTempBatch> groups;
        NpcModel desc{};
        std::vector<NpcPalette> palette_flat;
        std::vector<NpcBatch> batches_flat;
        std::vector<NpcVert> verts_flat;
        std::vector<float> uvs_flat;
        std::vector<uint16_t> idx_flat;
    };
    std::vector<BuildModel> models;
    for (auto &spec:specs) {
        bool far=portraits && models.size()>=specs.size()/2;
        RGB neck{0,0,0},bodyGain{1,1,1};
        unsigned neckSamples=0;
        BuildModel bm;
        const RigBuild &rig=rigs[spec.rig];
        const OskAnimSkeleton &host_skel=rig.host;
        const OskAnimMat34 *bind_mats=rig.bind;
        auto find_palette=[&](uint32_t bone,const Mat34 &ib)->int {
            for (size_t i=0;i<bm.palette.size();++i) {
                if (bm.palette[i].bone!=bone) continue;
                bool same=true;
                for (int k=0;k<12;++k) if (std::fabs(bm.palette[i].inv_bind[k]-ib[k])>1e-3f) { same=false; break; }
                if (same) return (int)i;
            }
            if (bm.palette.size()>=255) return -1;
            NpcPalette p{}; p.bone=bone; for (int k=0;k<12;++k) p.inv_bind[k]=ib[k];
            bm.palette.push_back(p);
            return (int)bm.palette.size()-1;
        };
        for (auto &rel:spec.parts) {
            std::string path=norm_path(rel);
            bool face=portraits && path.find("/facegeom/")!=std::string::npos;
            auto file=meshes.find("meshes/"+path);
            std::vector<u8> bytes;
            if (!file || !meshes.extract(*file,bytes)) { std::cerr<<"NPC missing mesh: "<<rel<<'\n'; if (portraits) return false; continue; }
            NifFile nif; NifParseOptions po; po.skinned=true; po.ref_root=false;
            if (!nif_parse(bytes.data(),bytes.size(),po,nif,error)) {
                std::cerr<<"NPC parse failed: "<<rel<<" ("<<error<<")\n"; if (portraits) return false; continue;
            }
            for (auto &g:nif.geoms) {
                if (!g.skinned || g.editor_marker || g.tris.empty() || g.mat.kind==NifMaterial::EFFECT) continue;
                size_t n=g.pos.size()/3;
                if (!n) continue;
                auto tname=norm_texture_path(g.mat.textures[0]);
                bool head=face && g.mat.shader_type==4;
                bool hair=face && g.mat.shader_type==6;
                bool eyes=face && g.mat.shader_type==16;
                bool skinPart=portraits && g.mat.shader_type==5;
                if (far && face && !head && !hair && !eyes) continue;
                if (far && hair && (g.name.find("Brows")!=std::string::npos || g.name.find("HairLine")!=std::string::npos)) continue;
                bool precise=head || eyes || (hair && g.name.find("Brows")!=std::string::npos);
                float quality=!portraits?.22f:far?.13f:precise?1.f:hair?.48f:.40f;
                float tolerance=!portraits?.025f:far?.04f:precise?0.f:.009f;
                if (tname.empty() || tname.find("_n.dds")!=std::string::npos) continue;
                std::array<float,12> W{}; for (int k=0;k<12;++k) W[k]=g.skin.shape_world[k];
                Mat34 Winv;
                if (!npc_inverse(W,Winv)) continue;
                const NifSkin &skin=g.skin;
                std::vector<int> geom_bone(skin.bone_names.size(),-1);
                Mat34 local=npc_ident(),undo=npc_ident();
                bool placed=false;
                for (size_t i=0;i<skin.bone_names.size();++i) {
                    if (i>=skin.skin_to_bone.size()) continue;
                    Mat34 sb{}; for (int k=0;k<12;++k) sb[k]=skin.skin_to_bone[i][k];
                    Mat34 ib=npc_mul(sb,Winv);
                    int sbi=osk_anim_skeleton_find(&host_skel,osk_anim_name_hash(skin.bone_names[i].c_str()));
                    if (sbi<0) {
                        static std::set<std::string> warned;
                        if (warned.insert(skin.bone_names[i]).second)
                            std::cerr<<"NPC bone not in skeleton: '"<<skin.bone_names[i]<<"' ("<<rel<<")\n";
                        continue;
                    }
                    // FaceGen eyes, hair and mouth can be in head-local space.
                    // Move them into the body's bind space for bounds and LOD;
                    // compensate in every inverse bind so the animation is exact.
                    if (face && !placed) {
                        Mat34 bone{};
                        std::copy_n(bind_mats[sbi],12,bone.begin());
                        local=npc_mul(bone,ib);
                        if (!npc_inverse(local,undo)) return false;
                        placed=true;
                    }
                    geom_bone[i]=find_palette((uint32_t)sbi,face?npc_mul(ib,undo):ib);
                }
                if (face && !placed) return false;
                int fallback=0; for (int v:geom_bone) if (v>=0) { fallback=v; break; }
                std::string key=head?path:skinPart?std::string(spec.name)+":"+tname:tname;
                u32 &tid=ids[key];
                if (!tid) {
                    if (images.size()>=RW_TEXTURES) { std::cerr<<"NPC texture limit\n"; return false; }
                    tid=(u32)images.size();
                    Texture diffuse=convert(tex,tname,portraits && (skinPart || eyes || (face && !head && !hair))?128:hd?256:128);
                    if (head) {
                        auto tintpath=norm_path(g.mat.textures[6]);
                        if (tintpath.rfind("data/",0)==0) tintpath.erase(0,5);
                        if (!tex.find(tintpath)) { std::cerr<<"FaceTint missing "<<tintpath<<'\n'; return false; }
                        Texture tint=convert(tex,tintpath,256);
                        Pixels baked(diffuse.w*diffuse.h);
                        for (u32 y=0;y<diffuse.h;++y) for (u32 x=0;x<diffuse.w;++x) {
                            float u=(x+.5f)/diffuse.w,v=(y+.5f)/diffuse.h;
                            auto c=sample(diffuse,u,v), t=sample(tint,u,v);
                            for (int k=0;k<3;++k) c[k]=osk_actorshade_ref_rgb_tint(c[k],t[k]);
                            baked[swizzle(x,y,diffuse.w)]=rgb565(c[0],c[1],c[2],x,y);
                        }
                        diffuse.pixels.swap(baked); diffuse.format=RW_FMT_RGB565;
                    }
                    // Match exposed skin to the actual tinted lower neck.
                    // Use the same correction for the hands; never recolour fabric.
                    if ((head || skinPart) && g.uv.size()==2*n) {
                        RGB avg{};
                        unsigned samples=0;
                        for (size_t j=0;j<n;++j) {
                            float z=g.pos[j*3+2];
                            if (z<109 || z>114.3f) continue;
                            auto c=sample(diffuse,g.uv[2*j],g.uv[2*j+1]);
                            if (c[0]+c[1]+c[2]<.15f) continue;
                            for (int k=0;k<3;++k) avg[k]+=c[k];
                            ++samples;
                        }
                        if (head) { neck=avg; neckSamples=samples; }
                        if (skinPart && neckSamples && samples)
                            for (int k=0;k<3;++k) bodyGain[k]=std::clamp(
                                neck[k]*samples/(neckSamples*std::max(.01f,avg[k])),.65f,2.f);
                        if (skinPart) {
                            Pixels baked(diffuse.w*diffuse.h);
                            for (u32 y=0;y<diffuse.h;++y) for (u32 x=0;x<diffuse.w;++x) {
                                auto c=sample(diffuse,(x+.5f)/diffuse.w,(y+.5f)/diffuse.h);
                                baked[swizzle(x,y,diffuse.w)]=rgb565(c[0]*bodyGain[0],c[1]*bodyGain[1],c[2]*bodyGain[2],x,y);
                            }
                            diffuse.pixels.swap(baked); diffuse.format=RW_FMT_RGB565;
                        }
                    }
                    images.push_back(std::move(diffuse));
                }
                u32 cut=(g.mat.alpha_flags&512) ? std::max(1,int(g.mat.alpha_threshold)) : (g.mat.alpha_flags&1 ? 80:0);
                auto &dst=bm.groups[{tid,cut}];
                auto make_vert=[&](uint32_t gv,const std::vector<std::pair<int,float>> &inf,
                                   std::vector<NpcVert> &verts,std::vector<float> &uvs,int &out_vi) {
                    NpcVert v{}; v.xyz[0]=g.pos[gv*3]; v.xyz[1]=g.pos[gv*3+1]; v.xyz[2]=g.pos[gv*3+2];
                    if (face) npc_xform(local,v.xyz[0],v.xyz[1],v.xyz[2],v.xyz);
                    float shade=.78f;
                    if (g.nrm.size()==3*n) {
                        float nx=g.nrm[gv*3],ny=g.nrm[gv*3+1],nz=g.nrm[gv*3+2];
                        float sun=.45f*nx-.35f*ny+.82f*nz;
                        shade=std::max(.42f,std::min(1.f,.60f+.40f*std::max(0.f,sun)));
                    }
                    u8 c=(u8)std::round(shade*255.f); v.rgba[0]=v.rgba[1]=v.rgba[2]=c; v.rgba[3]=255;
                    if (portraits) for (int k=0;k<3;++k) {
                        float light=(face || skinPart)?.48f+.60f*shade:.22f+.81f*shade;
                        if (hair && g.mat.has_tint) light*=osk_actorshade_ref_hair(g.mat.tint_color[k],
                            g.col.size()==4*n?g.col[4*gv+1]:1.f);
                        v.rgba[k]=(u8)std::round(255*std::clamp(light,0.f,1.f));
                    }
                    std::vector<std::pair<int,float>> top;
                    for (auto &bw:inf) if (bw.first>=0 && bw.second>0) top.push_back(bw);
                    std::sort(top.begin(),top.end(),[](auto &a,auto &b){ return a.second>b.second; });
                    if (top.size()>4) top.resize(4);
                    float sum=0; for (auto &bw:top) sum+=bw.second;
                    if (sum<=1e-6f || fallback<0) { v.bone[0]=(u8)std::max(0,fallback); v.weight[0]=255; }
                    else {
                        int wsum=0;
                        for (size_t k=0;k<top.size();++k) {
                            v.bone[k]=(u8)std::min(255,top[k].first);
                            int w=(int)std::round(top[k].second/sum*255.f);
                            v.weight[k]=(u8)std::min(255,w); wsum+=v.weight[k];
                        }
                        if (!wsum) { v.weight[0]=255; } else if (wsum!=255) v.weight[0]=(u8)std::min(255,v.weight[0]+255-wsum);
                    }
                    if (g.uv.size()==2*n) { uvs.push_back(g.uv[gv*2]); uvs.push_back(g.uv[gv*2+1]); }
                    else { uvs.push_back(0); uvs.push_back(0); }
                    out_vi=(int)verts.size(); verts.push_back(v);
                };
                if (!skin.parts.empty()) {
                    for (auto &p:skin.parts) {
                        if (p.vmap.empty() || p.tris.empty()) continue;
                        bool pvalid=true;
                        for (uint32_t gv:p.vmap) if (gv>=n) { pvalid=false; break; }
                        if (!pvalid) continue;
                        std::vector<NpcVert> verts; std::vector<float> uvs; std::vector<uint32_t> inds;
                        for (size_t pv=0;pv<p.vmap.size();++pv) {
                            uint32_t gv=p.vmap[pv];
                            std::vector<std::pair<int,float>> inf;
                            u32 nw=p.weights_per_vertex;
                            for (u32 k=0;k<nw && !p.weights.empty() && !p.bone_idx.empty();++k) {
                                float w=p.weights[pv*nw+k]; u8 bi=p.bone_idx[pv*nw+k];
                                if (bi<p.bones.size() && w>0 && p.bones[bi]<geom_bone.size()) {
                                    int pi=geom_bone[p.bones[bi]]; if (pi>=0) inf.push_back({pi,w});
                                }
                            }
                            if (inf.empty() && !skin.vertex_weights.empty() && gv<skin.vertex_weights.size()) {
                                for (auto &bw:skin.vertex_weights[gv]) if (bw.first<geom_bone.size()) {
                                    int pi=geom_bone[bw.first]; if (pi>=0) inf.push_back({pi,bw.second});
                                }
                            }
                            int vi=0; make_vert(gv,inf,verts,uvs,vi);
                        }
                        for (size_t j=0;j+2<p.tris.size();j+=3) {
                            uint32_t a=p.tris[j],b=p.tris[j+1],c=p.tris[j+2];
                            if (a<p.vmap.size() && b<p.vmap.size() && c<p.vmap.size() && a!=b && b!=c && a!=c)
                                inds.insert(inds.end(),{a,b,c});
                        }
                        npc_append_unit(dst,verts,uvs,inds,quality,tolerance);
                    }
                } else {
                    std::vector<NpcVert> verts; std::vector<float> uvs;
                    for (size_t gv=0;gv<n;++gv) {
                        std::vector<std::pair<int,float>> inf;
                        if (gv<skin.vertex_weights.size())
                            for (auto &bw:skin.vertex_weights[gv]) if (bw.first<geom_bone.size()) {
                                int pi=geom_bone[bw.first]; if (pi>=0) inf.push_back({pi,bw.second});
                            }
                        int vi=0; make_vert((uint32_t)gv,inf,verts,uvs,vi);
                    }
                    std::vector<uint32_t> inds=g.tris;
                    npc_append_unit(dst,verts,uvs,inds,quality,tolerance);
                }
            }
        }
        // Flatten grouped units into one model.
        uint32_t vtotal=0,itotal=0;
        float mn[3]={1e9f,1e9f,1e9f}, mx[3]={-1e9f,-1e9f,-1e9f};
        for (auto &kv:bm.groups) { vtotal+=(uint32_t)kv.second.verts.size(); itotal+=(uint32_t)kv.second.indices.size(); }
        bm.desc.batch_count=(uint32_t)bm.groups.size(); bm.desc.palette_count=(uint32_t)bm.palette.size();
        bm.desc.vertex_count=vtotal; bm.desc.index_count=itotal;
        std::vector<NpcVert> allv; std::vector<float> alluv; std::vector<uint16_t> allidx;
        std::vector<NpcBatch> batches;
        allv.reserve(vtotal); alluv.reserve(vtotal*2); allidx.reserve(itotal);
        for (auto &kv:bm.groups) {
            auto &g=kv.second;
            if (g.indices.empty()) continue;
            NpcBatch b{}; b.vstart=(uint32_t)allv.size(); b.vcount=(uint32_t)g.verts.size();
            b.istart=(uint32_t)allidx.size(); b.icount=(uint32_t)g.indices.size();
            b.texture=(uint16_t)kv.first.first; b.cutoff=(uint16_t)kv.first.second;
            batches.push_back(b);
            for (auto &v:g.verts) {
                allv.push_back(v);
                for (int k=0;k<3;++k) { mn[k]=std::min(mn[k],v.xyz[k]); mx[k]=std::max(mx[k],v.xyz[k]); }
            }
            alluv.insert(alluv.end(),g.uvs.begin(),g.uvs.end());
            allidx.insert(allidx.end(),g.indices.begin(),g.indices.end());
        }
        bm.desc.batch_count=(uint32_t)batches.size();
        bm.desc.vertex_count=(uint32_t)allv.size(); bm.desc.index_count=(uint32_t)allidx.size();
        bm.desc.rig=(uint32_t)spec.rig;
        for (int k=0;k<3;++k) bm.desc.center[k]=(mn[k]+mx[k])*.5f;
        float rad=0; for (auto &v:allv) {
            float dx=v.xyz[0]-bm.desc.center[0],dy=v.xyz[1]-bm.desc.center[1],dz=v.xyz[2]-bm.desc.center[2];
            rad=std::max(rad,std::sqrt(dx*dx+dy*dy+dz*dz));
        }
        bm.desc.radius=rad;
        // Bind-pose validation against the compiled skeleton.
        double maxerr=0,sumerr=0; size_t nerr=0;
        std::vector<Mat34> pmat(bm.palette.size());
        for (size_t i=0;i<bm.palette.size();++i) {
            Mat34 mod{}; for (int k=0;k<12;++k) mod[k]=bind_mats[bm.palette[i].bone][k];
            Mat34 ib{}; for (int k=0;k<12;++k) ib[k]=bm.palette[i].inv_bind[k];
            pmat[i]=npc_mul(mod,ib);
        }
        for (auto &v:allv) {
            float x=0,y=0,z=0; int ws=0;
            for (int k=0;k<4;++k) if (v.weight[k] && v.bone[k]<bm.palette.size()) {
                float p[3]; npc_xform(pmat[v.bone[k]],v.xyz[0],v.xyz[1],v.xyz[2],p);
                float w=v.weight[k]/255.f; x+=p[0]*w; y+=p[1]*w; z+=p[2]*w; ws+=v.weight[k];
            }
            if (!ws) continue;
            double e=std::sqrt((x-v.xyz[0])*(x-v.xyz[0])+(y-v.xyz[1])*(y-v.xyz[1])+(z-v.xyz[2])*(z-v.xyz[2]));
            maxerr=std::max(maxerr,e); sumerr+=e; ++nerr;
        }
        std::cout<<"npc model "<<spec.name<<" (rig "<<spec.rig<<"): "<<allv.size()<<" verts "<<allidx.size()/3<<" tris "
                 <<batches.size()<<" batches "<<bm.palette.size()<<" palette, bind err max "<<maxerr
                 <<" mean "<<(nerr?sumerr/nerr:0)<<" radius "<<rad<<"\n";
        // serialize on the fly: store per-model plain vectors in extra fields via parallel arrays
        bm.palette_flat=std::move(bm.palette);
        bm.batches_flat=std::move(batches);
        bm.verts_flat=std::move(allv);
        bm.uvs_flat=std::move(alluv);
        bm.idx_flat=std::move(allidx);
        models.push_back(std::move(bm));
    }
    // Build final byte stream.
    outfile.assign(sizeof(NpcHeader),0);
    auto align16=[&](){ while (outfile.size()%16) outfile.push_back(0); };
    auto put=[&](const void *p,size_t n){ const u8 *b=(const u8*)p; outfile.insert(outfile.end(),b,b+n); };
    NpcHeader nh{}; nh.magic=RW_NPC_MAGIC; nh.rig_count=(uint32_t)rigs.size();
    nh.model_count=(uint32_t)models.size();
    for (size_t i=0;i<rigs.size() && i<RW_NPC_RIGS;++i) {
        auto &rb=rigs[i]; auto &rh=nh.rig[i];
        rh.skel_off=(uint32_t)outfile.size(); rh.skel_size=(uint32_t)rb.osks.size();
        put(rb.osks.data(),rb.osks.size()); align16();
        rh.idle_off=(uint32_t)outfile.size(); rh.idle_size=(uint32_t)rb.idle.size();
        put(rb.idle.data(),rb.idle.size()); align16();
        rh.walk_off=(uint32_t)outfile.size(); rh.walk_size=(uint32_t)rb.walk.size();
        put(rb.walk.data(),rb.walk.size()); align16();
    }
    nh.models_off=(uint32_t)outfile.size();
    for (auto &m:models) {
        put(&m.desc,sizeof(m.desc));
        put(m.palette_flat.data(),m.palette_flat.size()*sizeof(NpcPalette));
        put(m.batches_flat.data(),m.batches_flat.size()*sizeof(NpcBatch));
        put(m.verts_flat.data(),m.verts_flat.size()*sizeof(NpcVert));
        put(m.uvs_flat.data(),m.uvs_flat.size()*sizeof(float));
        put(m.idx_flat.data(),m.idx_flat.size()*sizeof(uint16_t));
        if (portraits) align16();
    }
    memcpy(outfile.data(),&nh,sizeof(nh));
    return true;
}
