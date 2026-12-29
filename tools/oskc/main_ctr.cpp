// Bake one interior into GPU-ready batches for the New 3DS renderer.
#include "bsa.h"
#include "bc_codec.h"
#include "dds.h"
#include "esm_reader.h"
#include "nif.h"
#include "util.h"
#include "world_math.h"
#include <meshoptimizer.h>
#include "../../engine/gfx/ctr/scene.h"
#include "../../engine/gfx/ctr/river.h"
#include <cstdlib>
#include "gfx/gfx_actorshade.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <map>
#include <tuple>

using namespace oska;
using namespace osk::esm;
using Pixels = std::vector<u16>;
struct Texture {
    u32 w = 8, h = 8;
    Pixels pixels = Pixels(64, 0xffff);
    u32 format = RW_FMT_RGBA4;
};
static bool visual=false;
static bool hd=false;
// Sub-LSB ordered dither in source colour space. Keep alpha untouched.
static u16 rgb565(float r,float g,float b,u32 x,u32 y) {
    constexpr int bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
    float bias=.5f+(bayer[y%4][x%4]-7.5f)*.04f;
    auto q=[bias](float c,int m){return int(std::clamp(c,0.f,1.f)*m+bias);};
    return u16(q(r,31)<<11 | q(g,63)<<5 | q(b,31));
}

static Texture convert(const BsaArchive &archive, const std::string &name, u32 limit = 128) {
    auto file = archive.find(name);
    std::vector<u8> bytes;
    DdsImage image;
    std::string error;
    if (!file || !archive.extract(*file, bytes) || !dds_parse(bytes.data(), bytes.size(), image, error)
        || image.cube || image.format == DdsFormat::BC4 || image.format == DdsFormat::BC5) {
        std::cerr << "White fallback: " << name << '\n';
        return {};
    }
    const auto &levels = image.faces.front();
    size_t mip = 0;
    while (mip + 1 < levels.size() && std::max(levels[mip].width, levels[mip].height) > limit) ++mip;
    const auto &src = levels[mip];
    std::vector<u8> rgba(src.width * src.height * 4);
    if (image.format == DdsFormat::RGBA8) rgba = src.data;
    else bc_decode_image(int(image.format), src.data.data(), src.width, src.height, rgba.data());
    auto extent = [limit](u32 n) {
        u32 v = 8;
        while (v < n && v < limit) v *= 2;
        return v;
    };
    Texture t;
    t.w = extent(src.width);
    t.h = extent(src.height);
    t.pixels.resize(t.w * t.h);
    if (visual) {
        t.format=RW_FMT_RGB565;
        for (size_t i=3;i<rgba.size();i+=4)
            if (rgba[i]!=255) { t.format=RW_FMT_RGBA4; break; }
    }
    // PICA200: row-major 8x8 tiles, Morton order inside each tile.
    constexpr unsigned spread[] = {0, 1, 4, 5, 16, 17, 20, 21};
    for (u32 y = 0; y < t.h; ++y) for (u32 x = 0; x < t.w; ++x) {
        auto p = rgba.data() + 4 * ((y * src.height / t.h) * src.width + x * src.width / t.w);
        u32 tile = (y / 8 * (t.w / 8) + x / 8) * 64;
        auto &out=t.pixels[tile + spread[x % 8] + 2 * spread[y % 8]];
        if (t.format==RW_FMT_RGB565) {
            // Mild, bounded unsharp mask at the selected DDS mip.
            int sx=x*src.width/t.w, sy=y*src.height/t.h;
            auto channel=[&](int k) {
                int sum=p[k-(sx?4:0)] + p[k+(sx+1<int(src.width)?4:0)] +
                        p[k-(sy?4*int(src.width):0)] + p[k+(sy+1<int(src.height)?4*int(src.width):0)];
                return (p[k]+std::clamp(.24f*(p[k]-.25f*sum),-8.f,8.f))/255.f;
            };
            out=rgb565(channel(0),channel(1),channel(2),x,y);
        } else out=(p[0] >> 4) << 12 | (p[1] >> 4) << 8 | (p[2] >> 4) << 4 | (p[3] >> 4);
    }
    return t;
}

static bool portraits=false;
#include "ctr_river.inc"
#include "ctr_horizon.inc"

struct Batch {
    std::vector<CtrVertex> vertices;
    std::vector<u16> indices;
};

struct Light {
    float position[3];
    u32 radius;
    u8 rgb[3];
};

static void bake(CtrVertex &v, const std::vector<Light> &lights) {
    float color[] = {.36f, .34f, .33f};
    for (const auto &l : lights) {
        float d2 = 0, facing = 0;
        for (int k = 0; k < 3; ++k) {
            float dx = l.position[k] - v.xyz[k];
            d2 += dx * dx;
            facing += v.normal[k] * dx;
        }
        float distance = std::sqrt(d2);
        if (distance >= l.radius) continue;
        float weight = 1 - distance / l.radius;
        weight *= weight * (.24f + std::max(0.f, facing / std::max(1.f, distance)));
        for (int k = 0; k < 3; ++k) color[k] += weight * l.rgb[k] / 255.f;
    }
    for (int k = 0; k < 3; ++k) v.light[k] = u8(std::min(255.f, color[k] * 255));
    v.light[3] = 255;
}

int main(int argc, char **argv) {
    if (argc != 4) {
        std::cerr << "Usage: osk-ctr DATA CELL_EDID OUTPUT\n";
        return 2;
    }
    std::string root = std::string(argv[1]) + "/", error;
    LoadOrder db;
    BsaArchive meshes, textures;
    if (!db.add_file(root + "Skyrim.esm", &error) || !db.build(&error)
        || !meshes.open(root + "Skyrim - Meshes.bsa") || !textures.open(root + "Skyrim - Textures.bsa")) {
        std::cerr << error << meshes.error() << textures.error() << '\n';
        return 1;
    }
    if (std::string(argv[2])=="Residents") {
        visual=hd=portraits=true;
        std::vector<u8> actors;
        if (!river::build_npcs(meshes,textures,root,actors) || river::images.size()>RW_NPC_MAPS) return 1;
        std::ofstream out(argv[3],std::ios::binary);
        u32 hdr[]={RW_NPC_FACE,u32(actors.size()),u32(river::images.size())};
        out.write((char*)hdr,sizeof(hdr));
        out.write((char*)actors.data(),actors.size());
        for (auto &t:river::images) {
            u32 desc[]={t.w,t.h,t.format};
            out.write((char*)desc,sizeof(desc));
            out.write((char*)t.pixels.data(),t.pixels.size()*2);
        }
        std::cout<<"Residents "<<actors.size()<<" mesh bytes, "<<river::images.size()<<" textures, "<<out.tellp()<<" bytes total\n";
        return out ? 0:1;
    }
    if (std::string(argv[2])=="Sky184") {
        std::ofstream out(argv[3],std::ios::binary);
        out.write("SKY4",4);
        for (auto suffix:{"lower01","lower02","lower03","upper01","upper02","upper04","01","horizon01","lower04"}) {
            std::string name=std::string("textures/sky/skyrimclouds")+suffix+".dds";
            unsigned w=std::string(suffix)=="horizon01"?128:256;
            unsigned h=std::string(suffix)=="lower04"?64:w;
            auto t=convert(textures,name,w);
            if (t.w!=w || t.h!=h) {
                std::cerr<<name<<" unexpected size "<<t.w<<"x"<<t.h<<"\n";
                return 1;
            }
            out.write((char*)t.pixels.data(),w*h*2);
        }
        return out?0:1;
    }
    if (std::string(argv[2])=="RidgeMaterials") {
        visual=true;
        std::ofstream out(argv[3],std::ios::binary);
        for (auto name:{"rocks01.dds","pineforest02.dds","snow01.dds"}) {
            std::string path="textures/landscape/"+std::string(name);
            if (!textures.find(path)) {
                for (auto &entry:textures.files())
                    if (entry.path.rfind("textures/landscape/",0)==0 &&
                        entry.path.substr(entry.path.find_last_of('/')+1)==name) {
                        path=entry.path; break;
                    }
            }
            auto t=convert(textures,path,256);
            if (t.w<32 || t.h<32) return 1;
            std::cout<<path<<" "<<t.w<<"x"<<t.h<<" format "<<t.format<<'\n';
            u32 desc[]={t.w,t.h,t.format};
            out.write((char*)desc,sizeof(desc));
            out.write((char*)t.pixels.data(),t.pixels.size()*2);
        }
        return out ? 0:1;
    }
    if (std::string(argv[2])=="Horizon")
        return horizon::build(db,meshes,textures,argv[3]);
    visual=std::string(argv[2])=="Riverwood" && std::getenv("RW_VISUAL");
    if (std::string(argv[2]) == "Riverwood")
        return river::build(db, meshes, textures, argv[3], root);
    auto cell = db.find_by_editor_id(tag("CELL"), argv[2]);
    if (!cell || cell->parent_world) {
        std::cerr << "Unknown interior: " << argv[2] << '\n';
        return 1;
    }
    CtrScene scene{CTR_MAGIC, 0, 0, {}, 0};
    std::vector<Texture> images(1);
    std::map<std::string, u32> ids;
    using Key = std::tuple<u32, u32, u32, u32>;
    std::map<Key, std::vector<Batch>> groups;
    std::vector<Light> lights;
    u32 count = 0, skipped = 0, markers = 0;
    for (const Record &r : db.records()) {
        if (r.parent_cell != cell->form_id || r.type != tag("REFR") ||
            (r.flags & (REC_DELETED | REC_IGNORED | REC_INITIALLY_DISABLED))) continue;
        RecordData ref, obj;
        u32 id;
        float pose[6], scale = 1, m[12];
        if (!db.read(r, ref) || !ref.get(tag("NAME"), id) || !ref.get(tag("DATA"), pose)) continue;
        auto base = db.winner(id);
        if (!base || !db.read(*base, obj)) continue;
        if (base->type == tag("LIGH")) {
            auto data = obj.find(tag("DATA"));
            if (data && data->size >= 12) {
                Light light{};
                std::copy_n(pose, 3, light.position);
                std::memcpy(&light.radius, data->data + 4, 4);
                std::copy_n(data->data + 8, 3, light.rgb);
                lights.push_back(light);
            }
        }
        if (base->type == tag("DOOR") && ref.find(tag("XTEL")) && !markers++) {
            std::copy_n(pose, 3, scene.eye);
            scene.eye[2] += 108;
            scene.yaw = pose[5];
        }
        std::string path = obj.zstring(tag("MODL"));
        if (path.empty() || (base->type == tag("STAT") && (base->flags & REC_STAT_MARKER))) continue;
        auto file = meshes.find("meshes/" + path);
        std::vector<u8> bytes;
        NifFile nif;
        if (!file || !meshes.extract(*file, bytes) || !nif_parse(bytes.data(), bytes.size(), nif, error)) {
            ++skipped;
            continue;
        }
        ref.get(tag("XSCL"), scale);
        osk::world::skyrim_ref_matrix(pose, pose + 3, scale, m);
        ++count;
        for (const auto &g : nif.geoms) {
            size_t n = g.pos.size() / 3;
            if (g.editor_marker || g.tris.empty() || n > 65535 ||
                *std::max_element(g.tris.begin(), g.tris.end()) >= n) continue;
            const auto &mat = g.mat;
            auto name = norm_texture_path(mat.textures[0]);
            // Effect shaders can store a distortion/normal map in the first slot.
            if (name.empty() || mat.kind == NifMaterial::EFFECT ||
                (name.size() >= 6 && name.compare(name.size() - 6, 6, "_n.dds") == 0)) continue;
            u32 &tex = ids[name];
            if (!tex) {
                tex = images.size();
                images.push_back(convert(textures, name));
            }
            u32 cut = (mat.alpha_flags & 512) ? mat.alpha_threshold : 0;
            auto &list = groups[{mat.alpha_flags & 1u, tex, cut, mat.clamp_mode}];
            if (list.empty() || list.back().vertices.size() + n > 65535 || (mat.alpha_flags & 1))
                list.emplace_back();
            auto &batch = list.back();
            auto indices = g.tris;
            if (indices.size() >= 192) {
                indices.resize(meshopt_simplify(indices.data(), g.tris.data(), g.tris.size(),
                    g.pos.data(), n, 3 * sizeof(float), g.tris.size() / 3, 0.012f));
            }
            if (indices.empty()) indices = g.tris;
            for (auto i : indices) batch.indices.push_back(batch.vertices.size() + i);
            for (size_t i = 0; i < n; ++i) {
                CtrVertex v{{}, {}, {0, 0, 1}, {}};
                osk::world::xform_point(m, &g.pos[i * 3], v.xyz);
                if (g.uv.size() == n * 2)
                    for (int k = 0; k < 2; ++k)
                        v.uv[k] = g.uv[i * 2 + k] * mat.uv_scale[k] + mat.uv_offset[k];
                if (g.nrm.size() == n * 3 && scale)
                    for (int k = 0; k < 3; ++k) {
                        v.normal[k] = 0;
                        for (int j = 0; j < 3; ++j)
                            v.normal[k] += m[k * 4 + j] * g.nrm[i * 3 + j] / scale;
                    }
                batch.vertices.push_back(v);
            }
        }
    }
    scene.textures = images.size();
    for (auto &entry : groups) scene.batches += entry.second.size();
    if (!scene.batches || scene.batches > CTR_MAX_BATCHES || images.size() > CTR_MAX_TEXTURES) {
        std::cerr << scene.batches << " batches, " << images.size() << " textures outside limits\n";
        return 1;
    }
    std::ofstream out(argv[3], std::ios::binary);
    auto write = [&](const auto *p, size_t n = 1) { out.write((const char *)p, n * sizeof(*p)); };
    write(&scene);
    for (auto &t : images) {
        write(&t.w);
        write(&t.h);
        write(t.pixels.data(), t.pixels.size());
    }
    size_t triangles = 0;
    for (auto &[key, list] : groups) for (auto &b : list) {
        auto [blend, tex, cut, clamp] = key;
        meshopt_optimizeVertexCache(b.indices.data(), b.indices.data(), b.indices.size(), b.vertices.size());
        b.vertices.resize(meshopt_optimizeVertexFetch(b.vertices.data(), b.indices.data(), b.indices.size(),
            b.vertices.data(), b.vertices.size(), sizeof(CtrVertex)));
        CtrBatch h{u32(b.vertices.size()), u32(b.indices.size()), tex, cut, blend, clamp, {}, 0};
        for (auto &v : b.vertices)
            for (int k = 0; k < 3; ++k) h.center[k] += v.xyz[k] / h.vertices;
        for (auto &v : b.vertices) {
            bake(v, lights);
            float d = 0;
            for (int k = 0; k < 3; ++k) d += std::pow(v.xyz[k] - h.center[k], 2);
            h.radius = std::max(h.radius, std::sqrt(d));
        }
        write(&h);
        write(b.vertices.data(), h.vertices);
        write(b.indices.data(), h.indices);
        triangles += h.indices / 3;
    }
    std::cout << count << " models (" << skipped << " skipped), " << triangles << " triangles, "
              << scene.textures << " textures, " << scene.batches << " batches, " << out.tellp()
              << " bytes; lights " << lights.size() << ", doors " << markers << ", eye " << scene.eye[0] << " " << scene.eye[1]
              << " " << scene.eye[2] << ", yaw " << scene.yaw << '\n';
    out.close();
    return !out;
}
