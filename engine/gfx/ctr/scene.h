#pragma once
#include <stdint.h>

// Little-endian, generated offline. Each batch owns its local u16 indices.
enum { CTR_MAGIC = 0x32534b4f, CTR_MAX_BATCHES = 2048, CTR_MAX_TEXTURES = 512 };
typedef struct {
    uint32_t magic, textures, batches;
    float eye[3], yaw;
} CtrScene;
typedef struct {
    float xyz[3], uv[2], normal[3];
    uint8_t light[4];
} CtrVertex;
typedef struct {
    uint32_t vertices, indices, texture, cutoff, blend, clamp;
    float center[3], radius;
} CtrBatch;
