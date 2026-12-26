#pragma once
#include <stdint.h>

// Streamed exterior regions (Test 19). Each region file is a 3x4-cell block
// of Tamriel (12 cells = 48 LAND pages, 2048-unit pages). A small registry
// (regions.bin) maps world cells to region files and keeps every region's
// door list so named-door lookups work across regions.
enum {
    RW_VISUAL_TAG = 0x34325652, RW_FMT_RGBA4=0, RW_FMT_RGB565=1,
    RW_MAGIC = 0x30575243, RW_LZ4_MAGIC = 0x31575243, RW_ROOM_MAGIC = 0x4d4f4f52, RW_REGION_MAGIC = 0x534e4752,
    RW_COLS = 6, RW_ROWS = 8, RW_SIDE = 2048, RW_PAGES = RW_COLS*RW_ROWS,
    RW_CELLS_X = RW_COLS/2, RW_CELLS_Y = RW_ROWS/2, RW_CELL_SIZE = 4096,
    RW_STEP = 16, RW_W = RW_COLS*RW_SIDE/RW_STEP, RW_H = RW_ROWS*RW_SIDE/RW_STEP,
    RW_TEXTURES = 1536, RW_SLOTS = 6, RW_SLOT_SIZE = 2304*1024,
    RW_BLOCKED = -32768, RW_DRAWS = 256, RW_DOORS = 64,
    RW_ROOM_SIZE = 56*1024*1024, RW_ROOM_BLOB = 8*1024*1024,
    RW_MAX_REGIONS = 4096
};
#define RW_SUN_X .45f
#define RW_SUN_Y (-.35f)
#define RW_SUN_Z .82f
typedef struct { float xyz[3], rgba[4]; } RwVertex;
typedef struct { RwVertex v; float uv[2]; } RwPoint;
typedef struct {
    uint32_t length, vertices, indices, texture;
    float center[3], radius;
    uint32_t cutoff;
} RwDraw;
typedef struct { uint32_t offset, size, draws; } RwRange;
typedef struct { uint32_t offset, inside; float matrix[12]; } RwInstance;
typedef struct {
    RwRange land, distant, detail;
    float water;
    uint32_t wet;
} RwPage;
// One exterior door and the room it opens into. Several exterior doors may
// reference the same room file.
typedef struct {
    char file[16], name[24];
    float outside_door[3], outside_spawn[6];
    float inside_door[3], inside_spawn[6];
} RwDoor;
typedef struct {
    uint32_t magic, textures, length;
    RwPage pages[RW_PAGES];
    uint32_t bytes, instances, doors;
    RwDoor door[RW_DOORS];
    int32_t origin_cx, origin_cy, reserved[2];
} RwHeader;
// Self-contained interior mesh and static collision, stored in rooms/<file>.
typedef struct {
    uint32_t magic, draws, mesh_size, bytes, instances;
} RwRoomHeader;
// regions.bin: fixed header, then `count` entries (variable length by count),
// then a flat array of `door_total` doors. Region files live in regions/<file>.
typedef struct {
    uint32_t magic, count, cols, rows, cell_w, cell_h;
    int32_t origin_x0, origin_y0;
    uint32_t entries_off, doors_off, door_total;
} RwRegionsHeader;
typedef struct {
    char file[24];
    int32_t cell_x, cell_y;
    uint32_t door_off, door_count;
} RwRegionEntry;

// Origin of the currently loaded region in world units. Runtime and tools
// set this when a region is loaded; all page/floor/collision math uses it.
extern float rw_origin_x, rw_origin_y;
static inline int rw_col(int p) { return p % RW_COLS; }
static inline int rw_row(int p) { return p / RW_COLS; }
static inline float rw_x(int p) { return rw_origin_x + (rw_col(p)+.5f)*RW_SIDE; }
static inline float rw_y(int p) { return rw_origin_y + (rw_row(p)+.5f)*RW_SIDE; }
