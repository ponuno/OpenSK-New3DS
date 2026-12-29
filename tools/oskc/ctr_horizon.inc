#include "../../engine/gfx/ctr/horizon.h"

namespace horizon {
using namespace osk::world;
struct Placement { float pose[6],scale; };
enum Kind { Architecture, Tree, Shrub, Stump, Log, Rock, Camp, Shelter };
static const char *names[]={"architecture","tree","shrub","stump","log","rock","camp","shelter"};
struct Candidate {
    Kind kind=Architecture;
    std::vector<Placement> refs;
};

// Only static silhouettes. Some mushroom-bearing logs and stumps are FLOR
// rather than STAT; the harvestable part alone isn't a useful impostor.
static bool classify(const std::string &path,u32 type,Kind &kind) {
    auto starts=[&](const char *s){return path.rfind(s,0)==0;};
    auto has=[&](const char *s){return path.find(s)!=std::string::npos;};
    bool plants=starts("landscape/plants/");
    if (type==tag("FLOR")) {
        if (!plants || !has("tree") || !(has("stump") || has("log") || has("hollow"))) return false;
    }
    if (has("landscape/trees/") || plants) {
        if (has("stump")) kind=Stump;
        else if (has("log") || has("hollow") || has("uprooted") || has("driftwood")) kind=Log;
        else if (!plants) kind=Tree;
        else if (has("shrub") || has("scrub") || has("bush") || has("thicket") || has("vinemaple")) kind=Shrub;
        else return false;
    } else if (starts("landscape/rocks/")) kind=Rock;
    else if (starts("architecture/tents/") || starts("clutter/stockade/stockadeleanto") ||
             starts("clutter/stockade/stockadetower") || starts("clutter/stockade/stockadebuilding") ||
             starts("clutter/giant/giantobelisk") || starts("clutter/giant/giantsmokestack")) kind=Camp;
    else if (starts("architecture/")) {
        kind=has("marketstall") || has("stables") || has("awning") || has("largehut") ||
             has("houseshack") ? Shelter:Architecture;
    } else return false;
    return true;
}
struct Vertex { float x,y,z,u,v,light; };
enum { VIEWS=HZ_VIEWS*HZ_VIEWS, SOURCE=48, SS=4 };
// Sums of sixteen RGBA4 samples. Keep fractional coverage until the final
// tile size is known. Only one 192x192 view is live at a time.
struct Samples { u8 r,g,b,n; };
struct ModelViews {
    Pixels layout=Pixels(VIEWS*SOURCE*SOURCE);
    std::vector<Samples> samples=std::vector<Samples>(VIEWS*SOURCE*SOURCE);
};

// Inverse of the runtime's rotated L1 diamond. Positive Z covers the
// upper hemisphere; the perimeter stores the horizontal views.
static void render(const NifFile &nif,const std::map<std::string,Texture> &maps,
                   const float center[3],float radius,u16 *image,int ix,int iy,int scale) {
    float u=2.f*ix/(HZ_VIEWS-1)-1, v=2.f*iy/(HZ_VIEWS-1)-1;
    float x=(u-v)*.5f,y=(u+v)*.5f,z=1-std::abs(x)-std::abs(y);
    float len=std::sqrt(x*x+y*y+z*z);
    x/=len; y/=len; z/=len;
    float h=std::sqrt(x*x+y*y),rx=h ? -y/h:1,ry=h ? x/h:0;
    int tile=SOURCE*scale;
    std::vector<float> depth(tile*tile,-1e10f);
    for (auto &g:nif.geoms) {
        auto it=maps.find(norm_texture_path(g.mat.textures[0]));
        if (it==maps.end() || g.editor_marker || g.mat.kind==NifMaterial::EFFECT) continue;
        const auto &t=it->second;
        std::vector<Vertex> points(g.pos.size()/3);
        for (size_t j=0;j<points.size();++j) {
            float a=g.pos[3*j]-center[0], b=g.pos[3*j+1]-center[1], c=g.pos[3*j+2]-center[2];
            float s=(tile*.5f-scale)/radius;
            Vertex &p=points[j];
            p.x=tile*.5f+s*(rx*a+ry*b);
            p.y=tile*.5f-s*(z*(rx*b-ry*a)+h*c);
            p.z=x*a+y*b+z*c;
            p.light=g.nrm.size()==g.pos.size() ? .65f+.35f*std::max(0.f,g.nrm[3*j+2]):.8f;
            if (g.uv.size()>=2*j+2) {
                p.u=g.uv[2*j]*g.mat.uv_scale[0]+g.mat.uv_offset[0];
                p.v=g.uv[2*j+1]*g.mat.uv_scale[1]+g.mat.uv_offset[1];
            }
        }
        for (size_t k=0;k+2<g.tris.size();k+=3) {
            unsigned ia=g.tris[k],ib=g.tris[k+1],ic=g.tris[k+2];
            if (std::max({ia,ib,ic})>=points.size()) continue;
            auto a=points[ia],b=points[ib],c=points[ic];
            float det=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
            if (std::abs(det)<1e-6f) continue;
            int l=std::max(1,int(std::min({a.x,b.x,c.x}))),r=std::min(tile-2,int(std::max({a.x,b.x,c.x})));
            int bottom=std::min(tile-2,int(std::max({a.y,b.y,c.y})));
            for (int j=std::max(1,int(std::min({a.y,b.y,c.y})));j<=bottom;++j)
            for (int i=l;i<=r;++i) {
                float dx=i+.5f-a.x,dy=j+.5f-a.y;
                float f=(dx*(c.y-a.y)-dy*(c.x-a.x))/det;
                float q=(dy*(b.x-a.x)-dx*(b.y-a.y))/det, w=1-f-q;
                if (f<0 || q<0 || w<0) continue;
                float d=w*a.z+f*b.z+q*c.z;
                auto &prev=depth[j*tile+i];
                if (d<=prev) continue;
                float tu=w*a.u+f*b.u+q*c.u,tv=w*a.v+f*b.v+q*c.v;
                auto texel=t.pixels[river::swizzle(unsigned((tu-floor(tu))*t.w)%t.w,
                                                    unsigned((tv-floor(tv))*t.h)%t.h,t.w)];
                if ((g.mat.alpha_flags&513) && (texel&15)<6) continue;
                float light=w*a.light+f*b.light+q*c.light;
                u16 colour=15;
                for (int shift:{4,8,12}) colour|=int(((texel>>shift)&15)*light+.5f)<<shift;
                image[j*tile+i]=colour;
                prev=d;
            }
        }
    }
}

static void resolve_view(const Pixels &hi,Samples *out) {
    static_assert(SS*SS*15<=255);
    for (int y=0;y<SOURCE*SS;y++) for (int x=0;x<SOURCE*SS;x++) {
        u16 p=hi[y*SOURCE*SS+x];
        if (!p) continue;
        auto &s=out[(y/SS)*SOURCE+x/SS];
        s.r+=p>>12; s.g+=(p>>8)&15; s.b+=(p>>4)&15; ++s.n;
    }
}

// Keep the legacy packing and screen-space bounds. Only replace pixels
// inside each crop, preserving the original page I/O and GPU work.
static void refine_view(Pixels &dst,const Samples *src,int tile,HzCrop c) {
    Pixels work(tile*tile);
    bool visible=false;
    const int side=SOURCE-2, span=tile-2;
    for (int y=c.top+1;y<c.top+c.h-1;y++) for (int x=c.left+1;x<c.left+c.w-1;x++) {
        int x0=(x-1)*side,y0=(y-1)*side,r=0,g=0,b=0,n=0;
        for (int j=y0/span;j*span<y0+side;j++) for (int i=x0/span;i*span<x0+side;i++) {
            int w=std::min((i+1)*span,x0+side)-std::max(i*span,x0);
            int h=std::min((j+1)*span,y0+side)-std::max(j*span,y0);
            auto s=src[(j+1)*SOURCE+i+1];
            r+=w*h*s.r; g+=w*h*s.g; b+=w*h*s.b; n+=w*h*s.n;
        }
        if (!n) continue;
        int total=SS*SS*side*side;
        int alpha=std::min(15,(22*n+total/2)/total);
        // Retain narrow branches that already passed the PICA cutout.
        if ((dst[y*tile+x]&15)>=6 && alpha<6) alpha=6;
        visible|=alpha>=6;
        work[y*tile+x]=((r+n/2)/n<<12)|((g+n/2)/n<<8)|((b+n/2)/n<<4)|alpha;
    }
    if (!visible) return;
    // Extend edge colour into transparent pixels for bilinear filtering.
    // Limit local contrast correction to one RGBA4 step per channel.
    for (int y=c.top;y<c.top+c.h;y++) for (int x=c.left;x<c.left+c.w;x++) {
        int k=y*tile+x;
        u16 p=work[k];
        int sum[3]={},weight=0;
        for (int j=std::max(0,y-1);j<=std::min(tile-1,y+1);j++)
        for (int i=std::max(0,x-1);i<=std::min(tile-1,x+1);i++) {
            u16 q=work[j*tile+i];
            int a=q&15;
            weight+=a;
            for (int t=0;t<3;t++) sum[t]+=a*((q>>(4+4*t))&15);
        }
        u16 result=p&15;
        if (weight) for (int t=0;t<3;t++) {
            int shift=4+4*t, value=(p>>shift)&15;
            int mean=(sum[t]+weight/2)/weight;
            int v=(p&15)?value+std::clamp((value-mean)/2,-1,1):mean;
            result|=std::clamp(v,0,15)<<shift;
        }
        dst[k]=result;
    }
}

// Resample within the transparent border. Keep cutout coverage and avoid
// averaging the background into the colour of the canopy.
static Pixels scale_view(const u16 *src,int tile) {
    Pixels dst(tile*tile);
    for (int y=1;y<tile-1;++y) for (int x=1;x<tile-1;++x) {
        auto edge=[tile](int i){return 1+((i-1)*(SOURCE-2)+(tile-2)/2)/(tile-2);};
        int r=0,g=0,b=0,n=0,total=0;
        for (int j=edge(y);j<edge(y+1);++j) for (int i=edge(x);i<edge(x+1);++i) {
            ++total;
            u16 p=src[j*SOURCE+i];
            if (!p) continue;
            r+=p>>12; g+=(p>>8)&15; b+=(p>>4)&15; ++n;
        }
        if (n) dst[y*tile+x]=((r+n/2)/n<<12)|((g+n/2)/n<<8)|((b+n/2)/n<<4)|
                              std::min(15,(22*n+total/2)/total);
    }
    return dst;
}

// A thin silhouette can disappear under the PICA alpha test after scaling.
// Alias only those crops to the closest surviving direction on the same
// model, never to the next model or an already substituted view.
static bool fill_gaps(std::vector<HzCrop> &crops,const std::vector<Pixels> &views) {
    for (size_t base=0;base<crops.size();base+=VIEWS) {
        bool valid[VIEWS];
        for (int i=0;i<VIEWS;++i) {
            const auto &v=views[base+i];
            valid[i]=std::any_of(v.begin(),v.end(),[](u16 p){return (p&15)>=6;});
        }
        for (int i=0;i<VIEWS;++i) if (!valid[i]) {
            int best=-1,distance=2*VIEWS;
            for (int j=0;j<VIEWS;++j) if (valid[j]) {
                int dx=i%HZ_VIEWS-j%HZ_VIEWS,dy=i/HZ_VIEWS-j/HZ_VIEWS;
                if (dx*dx+dy*dy<distance) { best=j; distance=dx*dx+dy*dy; }
            }
            if (best<0) return false;
            crops[base+i]=crops[base+best];
        }
    }
    return true;
}

static bool pack_page(const std::vector<ModelViews> &images,const std::vector<u32> &ids,
                      HzPage &page,std::ofstream &out) {
    std::vector<HzCrop> crops(ids.size()*VIEWS);
    std::vector<Pixels> views(crops.size());
    std::vector<int> order;
    for (int tile:{48,40,32,28,24,20,16,12,8}) {
        order.clear();
        for (size_t k=0;k<crops.size();++k) {
            auto src=images[ids[k/VIEWS]].layout.data()+k%VIEWS*SOURCE*SOURCE;
            auto &v=views[k];
            v=scale_view(src,tile);
            int l=tile,t=tile,r=0,b=0;
            for (int y=1;y<tile-1;++y) for (int x=1;x<tile-1;++x) if (v[y*tile+x]) {
                l=std::min(l,x); t=std::min(t,y); r=std::max(r,x); b=std::max(b,y);
            }
            crops[k]=r ? HzCrop{0,0,u8(l-1),u8(t-1),u8(r-l+3),u8(b-t+3)} : HzCrop{0,0,0,0,2,2};
            order.push_back(int(k));
        }
        std::stable_sort(order.begin(),order.end(),[&](int a,int b){return crops[a].h>crops[b].h;});
        int x=0,y=0,line=0;
        for (int k:order) {
            auto &c=crops[k];
            if (x+c.w>HZ_ATLAS) { x=0; y+=line; line=0; }
            c.x=x; c.y=y; x+=c.w; line=std::max(line,int(c.h));
        }
        if (y+line>HZ_ATLAS) continue;
        page.rows=(y+line+7)&~7;
        page.tile=tile;
        Pixels atlas(HZ_ATLAS*page.rows);
        for (int k:order) {
            auto c=crops[k];
            if (c.w>2 && c.h>2)
                refine_view(views[k],images[ids[k/VIEWS]].samples.data()+k%VIEWS*SOURCE*SOURCE,tile,c);
            for (int j=0;j<c.h;++j) for (int i=0;i<c.w;++i)
                atlas[river::swizzle(c.x+i,c.y+j,HZ_ATLAS)]=views[k][(c.top+j)*tile+c.left+i];
        }
        if (!fill_gaps(crops,views)) return false;
        out.write((char*)crops.data(),crops.size()*sizeof(HzCrop));
        out.write((char*)atlas.data(),atlas.size()*2);
        return bool(out);
    }
    return false;
}

// Preserve the root's offset from LAND when switching from 128 to 1024
// unit triangles. Architecture often spans cliffs: keep its authored Z.
static std::vector<float> anchors(const LoadOrder &db,const std::vector<HzRef> &refs) {
    using Cell=std::pair<int,int>;
    std::map<Cell,std::vector<size_t>> by_cell;
    std::vector<float> result;
    for (auto &r:refs) {
        if (r.tree) by_cell[{int(floor(r.x/4096)),int(floor(r.y/4096))}].push_back(result.size());
        result.push_back(r.z);
    }
    std::map<u32,Cell> cells;
    RecordData d;
    for (auto &r:db.records()) if (r.parent_world==0x3c && r.type==tag("CELL")) {
        s32 xy[2];
        if (db.read(r,d) && d.get(tag("XCLC"),xy)) cells[r.form_id]={xy[0],xy[1]};
    }
    for (auto &r:db.records()) if (r.type==tag("LAND") && cells.count(r.parent_cell)) {
        auto [x,y]=cells.at(r.parent_cell);
        auto it=by_cell.find({x,y});
        if (it==by_cell.end()) continue;
        LandData land;
        if (!db.read(r,d) || !parse_land(db,r,d,land) || !land.has_heights) continue;
        for (auto i:it->second) {
            auto height=[&](int step){
                float u=(refs[i].x-x*4096)/(128*step),v=(refs[i].y-y*4096)/(128*step);
                int a=std::clamp(int(u),0,32/step-1),b=std::clamp(int(v),0,32/step-1);
                auto p=land.heights+(a+b*33)*step;
                u-=a; v-=b;
                return u+v<=1 ? (1-u-v)*p[0]+u*p[step]+v*p[33*step] :
                    (u+v-1)*p[34*step]+(1-u)*p[33*step]+(1-v)*p[step];
            };
            result[i]+=std::clamp(height(8)-height(1)-100.f,-512.f,512.f);
        }
    }
    return result;
}

static int build(const LoadOrder &db,const BsaArchive &meshes,const BsaArchive &textures,
                 const std::string &out) {
    std::map<std::string,Candidate> models;
    std::map<u32,std::string> paths;
    for (auto &r:db.records()) {
        if (r.parent_world!=0x3c || r.type!=tag("REFR") ||
            (r.flags&(REC_DELETED|REC_IGNORED|REC_INITIALLY_DISABLED))) continue;
        RecordData ref,obj;
        Placement p{{},1};
        u32 id;
        if (!db.read(r,ref) || !ref.get(tag("NAME"),id) || !ref.get(tag("DATA"),p.pose)) continue;
        auto [it,fresh]=paths.try_emplace(id);
        if (fresh) {
            auto base=db.winner(id);
            if (!base || (base->type!=tag("TREE") && base->type!=tag("STAT") &&
                          base->type!=tag("FLOR")) || !db.read(*base,obj)) continue;
            auto path=norm_path(obj.zstring(tag("MODL")));
            if (path.rfind("meshes/",0)==0) path.erase(0,7);
            Kind kind;
            if (!classify(path,base->type,kind)) continue;
            it->second=path; models[path].kind=kind;
        }
        if (it->second.empty()) continue;
        ref.get(tag("XSCL"),p.scale);
        if (p.scale<=0 || std::abs(p.pose[3])>.45f || std::abs(p.pose[4])>.45f) continue;
        auto &m=models[it->second];
        m.refs.push_back(p);
    }
    std::vector<ModelViews> images;
    Pixels supersampled(SOURCE*SS*SOURCE*SS);
    int count=0,trees=0;
    std::vector<HzRef> refs;
    for (auto &[path,m]:models) {
        if (m.refs.empty()) continue;
        auto f=meshes.find("meshes/"+path);
        std::vector<u8> data;
        NifFile nif;
        NifParseOptions opts;
        opts.ref_root=true; opts.skinned=true;
        std::string err;
        if (!f || !meshes.extract(*f,data) || !nif_parse(data.data(),data.size(),opts,nif,err)) continue;
        float lo[3]={1e8f,1e8f,1e8f},hi[3]={-1e8f,-1e8f,-1e8f};
        std::map<std::string,Texture> maps;
        for (auto &g:nif.geoms) {
            if (g.editor_marker || g.mat.kind==NifMaterial::EFFECT) continue;
            if (g.skinned && g.tris.empty()) for (auto &part:g.skin.parts)
                for (auto i:part.tris) if (i<part.vmap.size()) g.tris.push_back(part.vmap[i]);
            auto name=norm_texture_path(g.mat.textures[0]);
            if (name.empty() || g.tris.empty()) continue;
            for (size_t i=0;i<g.pos.size();++i) {
                lo[i%3]=std::min(lo[i%3],g.pos[i]); hi[i%3]=std::max(hi[i%3],g.pos[i]);
            }
            maps.try_emplace(name);
        }
        bool tree=m.kind==Tree || m.kind==Shrub || m.kind==Stump || m.kind==Log;
        float height=hi[2]-lo[2],width=std::min(hi[0]-lo[0],hi[1]-lo[1]);
        if (height<=0 || width<=0) continue;
        float center[3],radius=0;
        for (int i=0;i<3;++i) center[i]=(lo[i]+hi[i])*.5f;
        for (auto &g:nif.geoms) if (!g.editor_marker && !g.tris.empty())
            for (size_t i=0;i+2<g.pos.size();i+=3) {
                float d=0;
                for (int j=0;j<3;++j) d+=std::pow(g.pos[i+j]-center[j],2);
                radius=std::max(radius,std::sqrt(d));
            }
        if (radius>3800) continue;
        switch (m.kind) {
        case Architecture: if (height<450 || width<350 || radius<250) continue; break;
        case Tree: if (height<400 || radius<250) continue; break;
        case Rock: if (height<120 || width<150 || radius<180) continue; break;
        case Camp:
        case Shelter: if (height<140 || width<120 || radius<120) continue; break;
        default: if (height<40 || radius<55) continue; break;
        }
        for (auto &[name,t]:maps) t=convert(textures,name,128);
        ModelViews image;
        for (int j=0;j<HZ_VIEWS;++j) for (int i=0;i<HZ_VIEWS;++i) {
            int start=(j*HZ_VIEWS+i)*SOURCE*SOURCE;
            render(nif,maps,center,radius,image.layout.data()+start,i,j,1);
            std::fill(supersampled.begin(),supersampled.end(),0);
            render(nif,maps,center,radius,supersampled.data(),i,j,SS);
            resolve_view(supersampled,image.samples.data()+start);
        }
        if (std::none_of(image.layout.begin(),image.layout.end(),[](u16 p){return p!=0;})) continue;
        images.push_back(std::move(image));
        for (auto &p:m.refs) {
            float matrix[12],o[3];
            skyrim_ref_matrix(p.pose,p.pose+3,p.scale,matrix);
            xform_point(matrix,center,o);
            refs.push_back({o[0],o[1],o[2],radius*p.scale,
                            std::cos(p.pose[5]),std::sin(p.pose[5]),u32(count),u32(tree)});
        }
        std::cout<<count<<" "<<path<<" refs "<<m.refs.size()<<" "<<names[m.kind]<<" radius "<<radius<<'\n';
        ++count;
        if (tree) ++trees;
    }
    if (!trees || trees==count) return 1;
    auto heights=anchors(db,refs);
    std::ofstream file(out,std::ios::binary);
    HzDirectory hdr{HZ94_MAGIC,u32(count),u32(refs.size()),{}};
    file.write((char*)&hdr,sizeof(hdr));
    std::vector<bool> covered(refs.size());
    for (int i=0;i<HZ94_PAGES;++i) {
        int x=(i%HZ94_COLS+HZ94_X)*HZ94_SIDE,y=(i/HZ94_COLS+HZ94_Y)*HZ94_SIDE;
        std::vector<HzRef> local;
        std::vector<float> far_z;
        std::vector<u32> ids;
        for (size_t j=0;j<refs.size();++j) {
            auto r=refs[j];
            float dx=r.x-std::clamp(r.x,float(x),float(x+HZ94_SIDE));
            float dy=r.y-std::clamp(r.y,float(y),float(y+HZ94_SIDE));
            if (dx*dx+dy*dy>float(HZ94_RANGE+HZ94_PAD)*(HZ94_RANGE+HZ94_PAD)) continue;
            covered[j]=true;
            // refs are grouped by model.
            if (ids.empty() || ids.back()!=r.model) ids.push_back(r.model);
            r.model=ids.size()-1;
            local.push_back(r);
            far_z.push_back(heights[j]);
        }
        if (local.empty()) continue;
        auto &page=hdr.pages[i];
        page={u32(file.tellp()),u32(ids.size()),u32(local.size()),0,0};
        if (page.models>HZ94_MAX_MODELS || page.refs>HZ94_MAX_REFS ||
            !pack_page(images,ids,page,file)) {
            std::cerr<<"Cannot pack page "<<i<<" models "<<ids.size()<<" refs "<<local.size()<<'\n';
            return 1;
        }
        file.write((char*)local.data(),local.size()*sizeof(HzRef));
        file.write((char*)far_z.data(),far_z.size()*sizeof(float));
        std::cout<<"Page "<<i<<" models "<<page.models<<" refs "<<page.refs<<" tile "<<page.tile<<" rows "<<page.rows<<'\n';
    }
    if (std::find(covered.begin(),covered.end(),false)!=covered.end()) {
        std::cerr<<"References outside horizon directory\n";
        return 1;
    }
    file.seekp(0);
    file.write((char*)&hdr,sizeof(hdr));
    file.close();
    std::cout<<"Octahedral models "<<count<<" views "<<count*HZ_VIEWS*HZ_VIEWS
             <<" refs "<<refs.size()<<'\n';
    return file ? 0:1;
}
}
