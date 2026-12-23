// Do NOT hot-reload this file!
#pragma once
#ifdef __cplusplus
#include <hlm.h>
//namespace{
#define ASSERT_SIZE(TYPE, EXPECTED) static_assert(sizeof(TYPE) == EXPECTED, "sizeof(" #TYPE ") != " #EXPECTED);
#else
#define ASSERT_SIZE(TYPE, EXPECTED) _Static_assert(sizeof(TYPE) == EXPECTED, "sizeof(" #TYPE ") != " #EXPECTED);
#endif

#define MAX_EI_DEPTH  6
#define MAX_SUPPORTED_DEPTH 10
#define DEPTH_BITS 4

struct PerFrameConstants {
    float4x4 world2clip;
    float4x4 world2cam;
    float4x4 cullingWorld2cam;
    float4x4 cullingWorld2clip;
    float4x4 cullingWorld2pixel;

    float4 camWorld;

    struct {
        uint2 renderSize;
        float pixelsPerWorldAtUnitDepth;
        uint  showWireFrame : 2;
        uint  showBorders : 1;
        uint  texture : 1;
    };
    uint maxQuads;
};
ASSERT_SIZE(PerFrameConstants, 5 * (4 * 4 * 4) + 4 * 4 + 4 * 4 + 4)

struct Patch {
    float3 positions[16];
    float3 color;
};
ASSERT_SIZE(Patch, 17 * 3 * 4)

struct Quad {
    uint patchId;
    uint x: MAX_SUPPORTED_DEPTH;
    uint y: MAX_SUPPORTED_DEPTH;
    uint depth: DEPTH_BITS;
    uint adepth: DEPTH_BITS;
    uint bdepth: DEPTH_BITS;
};
ASSERT_SIZE(Quad, 2 * 4)

struct DispatchArguments {
    uint ThreadGroupCountX;
    uint ThreadGroupCountY;
    uint ThreadGroupCountZ;
};
ASSERT_SIZE(DispatchArguments, 3 * 4)

struct ProfilerStats {
    uint numPatches;
    uint numVertices;
    uint numTriangles;
    uint numWedges;
    uint numPixels;
    uint minDepth;
    uint maxDepth;
};
ASSERT_SIZE(ProfilerStats, 7 * 4)