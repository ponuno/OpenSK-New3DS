// Host integration check. Use the same pak mount, synthetic keys and synchronous
// reads as the port, including last-mounted-wins for the Tamriel batch overlay.
#include "asset/pak.h"
#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/world.h>
#include <osk/cell_ext.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    std::string dir = std::string(argv[1]) + "/";
    std::set<u64> maps, absent, missing_mesh, embedded;
    FILE *index = std::fopen((dir+"maps58.idx").c_str(),"rb");
    FILE *pixels = std::fopen((dir+"maps58.bin").c_str(),"rb");
    u32 count;
    CHECK(index && pixels && std::fread(&count,4,1,index)==1 && count && count<=9215);
    for (u32 i=0; i<count; ++i) {
        u64 key;
        u32 offset, rgb;
        u16 w,h;
        CHECK(std::fread(&key,8,1,index) && std::fread(&offset,4,1,index) &&
              std::fread(&w,2,1,index) && std::fread(&h,2,1,index) && std::fread(&rgb,4,1,index));
        CHECK(key && maps.insert(key).second && w>=8 && h>=8 && w<=128 && h<=128 &&
              !(w&(w-1)) && !(h&(h-1)) && rgb<=1 && offset>=20);
        u64 stored;
        u32 desc[3];
        CHECK(!std::fseek(pixels,offset-20,SEEK_SET) && std::fread(&stored,8,1,pixels) &&
              std::fread(desc,4,3,pixels)==3 && stored==key && desc[0]==w && desc[1]==h && desc[2]==rgb);
        CHECK(!std::fseek(pixels,w*h*2-1,SEEK_CUR) && std::fgetc(pixels)!=EOF);
    }
    CHECK(std::fgetc(index)==EOF && std::fgetc(pixels)==EOF);
    std::fclose(index);
    std::fclose(pixels);
    for (auto name : {"world_tamriel","world_tamriel_batched","worlds","interiors","meshes","meshes_lodblk",
                      "textures","landhide","lights","cellwater","collision","physics","doors","scripts",
                      "worldmap","navmesh","navroute"}) {
        auto *pak = osk_pak_mount((dir+name+".osk").c_str());
        CHECK(pak && osk_pak_entry_count(pak));
    }
    u32 worlds=0, exterior=0, interior=0, refs=0, land=0, missing_layers=0, doors=0, unresolved=0;
    u32 meshes=0, batches=0, collision=0, toc=0, indexed=0;
    std::vector<u8> data;
    for (u32 i=0; i<osk_pak_mount_count(); ++i) {
        auto *pak = osk_pak_mounted(i);
        u32 n = osk_pak_entry_count(pak);
        toc += n*sizeof(OskPakEntry);
        for (u32 j=0; j<n; ++j) {
            const auto *e = osk_pak_entries(pak)+j;
            CHECK(osk_pak_find(pak,e->key)==e);
            data.resize(e->size);
            CHECK(osk_pak_read_sync(pak,e,0,data.data(),e->size)==e->size);
            if (osk_assets_find(e->key,nullptr)!=e) continue;
            if (e->type==OSK_ASSET_WORLD && data.size()>=4 && !std::memcmp(data.data(),"OSKW",4)) {
                auto *h = (const OskWorldHeader *)data.data();
                CHECK(e->size>=sizeof(*h) && h->version==OSK_WORLD_VERSION &&
                      e->key==osk_synth_key(OSK_ASSET_WORLD,h->world_form_id,0,0));
                CHECK(h->cell_offset+16ull*h->cell_count<=e->size && h->lod_offset+16ull*h->lod_count<=e->size);
                auto *cells = (const OskWorldCellEntry *)(data.data()+h->cell_offset);
                for (u32 k=0;k<h->cell_count;k++) {
                    CHECK(osk_assets_find(osk_synth_key(OSK_ASSET_CELL,h->world_form_id,cells[k].grid_x,cells[k].grid_y),nullptr));
                }
                indexed += h->cell_count;
                worlds++;
            } else if (e->type==OSK_ASSET_CELL) {
                auto *h = (const OskCellHeader *)data.data();
                CHECK(e->size>=sizeof(*h) && h->magic==OSK_CELL_MAGIC && h->version==OSK_WORLD_VERSION);
                CHECK(h->ref_offset+sizeof(OskCellRef)*(u64)h->ref_count<=e->size && h->mesh_offset+8ull*h->mesh_count<=e->size);
                if (h->world_form_id) exterior++;
                else {
                    CHECK(e->key==osk_synth_key(OSK_ASSET_CELL,0,h->form_id,0));
                    interior++;
                }
                refs+=h->ref_count;
                if (h->terrain_key) CHECK(osk_assets_find(h->terrain_key,nullptr));
                const auto *keys = (const u64 *)(data.data()+h->mesh_offset);
                for (u32 k=0;k<h->mesh_count;k++)
                    if (keys[k] && !osk_assets_find(keys[k],nullptr)) missing_mesh.insert(keys[k]);
                u32 off=osk_cell_batch_table_offset(h);
                if (off) {
                    auto *t=(const OskCellBatchTable *)(data.data()+off);
                    CHECK(off+sizeof(*t)<=e->size && t->magic==OSK_CELL_BATCH_MAGIC);
                    batches+=t->batch_count;
                }
            } else if (e->type==OSK_ASSET_TERRAIN) {
                auto *h = (const OskTerrainHeader *)data.data();
                CHECK(e->size>=sizeof(*h) && h->magic==OSK_TERRAIN_MAGIC && h->vertex_format==OSK_VF_TERRAIN &&
                      h->index_count==1536 && osk_terrain_sound(h,e->size));
                for (const auto &q:h->quad)
                    for (auto key:q.layer_keys) if (key && !maps.count(key)) missing_layers++;
                land++;
            } else if (e->type==OSK_ASSET_MESH) {
                auto *h = (const OskMeshHeader *)data.data();
                CHECK(e->size>=sizeof(*h) && h->magic==OSK_MESH_MAGIC && h->version==OSK_MESH_VERSION);
                CHECK(h->material_offset+sizeof(OskMaterial)*(u64)h->material_count<=e->size);
                auto *mat = (const OskMaterial *)(data.data()+h->material_offset);
                for (u32 k=0;k<h->material_count;k++)
                    if (mat[k].diffuse_key && !maps.count(mat[k].diffuse_key)) {
                        auto *texture=osk_assets_find(mat[k].diffuse_key,nullptr);
                        if (texture && texture->type==OSK_ASSET_TEXTURE) embedded.insert(mat[k].diffuse_key);
                        else absent.insert(mat[k].diffuse_key);
                    }
                meshes++;
            } else if (e->type==OSK_ASSET_COLLISION) {
                CHECK(e->size>=4 && !std::memcmp(data.data(),"OSKH",4));
                collision++;
            } else if (e->type==OSK_ASSET_RECORDS && e->size>=sizeof(OskCellExtHeader) && !std::memcmp(data.data(),"OSKX",4)) {
                auto *x = (const OskCellExtHeader *)data.data();
                CHECK(x->door_offset+sizeof(OskDoorLink)*(u64)x->door_count<=e->size);
                auto *d = (const OskDoorLink *)(data.data()+x->door_offset);
                for (u32 k=0;k<x->door_count;k++) if (!osk_assets_find(d[k].dest_cell_key,nullptr)) unresolved++;
                doors+=x->door_count;
            }
        }
    }
    std::printf("worlds %u indexed %u exterior %u interior %u refs %u LAND %u missing layer uses %u\n"
                "meshes %u missing cell mesh keys %zu batches %u collision %u links %u unresolved %u\n"
                "maps %u OSKT-only diffuse keys %zu missing diffuse keys %zu TOC bytes %u\n",worlds,indexed,exterior,interior,refs,land,missing_layers,
                meshes,missing_mesh.size(),batches,collision,doors,unresolved,count,embedded.size(),absent.size(),toc);
    CHECK(worlds==37 && indexed==exterior && exterior==16942 && interior==590 && land==15522 && batches && collision && doors);
    CHECK(!missing_layers && !unresolved && missing_mesh.size()<=5 && absent.size()<=3);
    osk_pak_unmount_all();
}
