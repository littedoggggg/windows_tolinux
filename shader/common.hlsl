#pragma once
#include "XPUshared.h"

static const float uv_weight = LAMBDA;
static const float pixelThreshold = EPSILON;

//#define SLITHER_TRIANGLES 1
//#define WATERTIGHT 1
//#define PATCH_FRUSTUM_CULLING 1
//#undef BACK_QUAD_CULLING
//#define BACK_QUAD_CULLING 0
//#define DYNAMIC_GRID 1
//#define PROFILING 1

//#define FORCE_RECURSE 1 DANGER

// #define CHECK_WATERTIGHTNESS

StructuredBuffer<Patch> patches : register(t0);
cbuffer PerFrameConstants : register(b0)
{
    PerFrameConstants frameConst;
}

RWStructuredBuffer<ProfilerStats> profilerBuffer : register(u0, space1);

struct Empty {};

struct Vertex
{
    float4 posClip : SV_POSITION;
    #if CHECK_WATERTIGHTNESS
    nointerpolation
    #endif
    float3 posWorld : POSITION0;
    float2 uv : POSITION1;
    nointerpolation int patchId : BLENDINDEX0;
};

float WorldEpsilon(float3 p){    
    float z = dot(frameConst.cullingWorld2cam[2], float4(p, 1));
    return abs(pixelThreshold * -z / frameConst.pixelsPerWorldAtUnitDepth);
}

float3 quadraticBezierBasis(float t)
{
    float s = 1. - t;
    return float3(
        s * s,
        2. * s * t,
        t * t);
}

precise float4 cubicBezierBasis(float t)
{    
    precise float s = 1. - t;
    return float4(
        s * s * s,
        3. * s * t * s,
        3. * t * s * t,
        t * t * t);
}

float4 cubicBezierBasisD(float t)
{
    float s = 1. - t;
    return /*3 * */ float4(
         -s * s,
         +s * s - 2.0 * t * s,
         -t * t + 2.0 * s * t,
         +t * t
    );
}

float3 blerp(float3 a, float3 b, float3 c, float3 d, float u, float v){
#if WATERTIGHT
    float u_ = 1 - u;
    float v_ = 1 - v;
    
    precise float3 ret = (a * (u_ * v_) + d * (u * v)) + (b * (u * v_) + c * (u_ * v));    
    return ret;
#else
    return lerp(lerp(a,b,u), lerp(c,d,u), v);
#endif
}

float3 Mul(const float4 U, const float3 a, const float3 b, const float3 c, const float3 d) {
    return mul(U, float4x3(a, b, c, d));
}

float3 wMul(const float4 U, const float3 a, const float3 b, const float3 c, const float3 d) {
    #if WATERTIGHT
    precise float3 ret = ((U.x * a) + (U.y * b)) + ((U.z * c) + (U.w * d));    
    return ret;
    #else
    return Mul(U, a, b, c, d);
    #endif
}

float3 bicubicBezier(float3 c[4][4], float2 uv)
{
#if WATERTIGHT
#if 0
    float3 D[3][3], E[4];
    
    for(int j = 0; j < 3; ++j)
    for(int i = 0; i < 3; ++i){
        D[j][i] = blerp(c[j][i], c[j][i + 1], c[j+1][i], c[j + 1][i + 1], uv.x, uv.y);
    }
    
    for(int j = 0; j < 2; ++j)
    for(int i = 0; i < 2; ++i){
        E[2 * j + i] = blerp(D[j][i], D[j][i + 1], D[j + 1][i], D[j + 1][i + 1], uv.x, uv.y);
    }

    return blerp(E[0], E[1], E[2], E[3], uv.x, uv.y);
#else
    // 1000 and 1 ways to get things watertight...
    //precise float4 U = (uv.x < 0.5) ? cubicBezierBasis(uv.x) : cubicBezierBasis(1 - uv.x).wzyx;
    //precise float4 V = (uv.y < 0.5) ? cubicBezierBasis(uv.y) : cubicBezierBasis(1 - uv.y).wzyx;

    precise float4 U = cubicBezierBasis(uv.x);
    precise float4 V = cubicBezierBasis(uv.y);
    
    precise float3 U0 = wMul(U, c[0][0], c[0][1], c[0][2], c[0][3]);
    precise float3 U1 = wMul(U, c[1][0], c[1][1], c[1][2], c[1][3]);
    precise float3 U2 = wMul(U, c[2][0], c[2][1], c[2][2], c[2][3]);
    precise float3 U3 = wMul(U, c[3][0], c[3][1], c[3][2], c[3][3]);
    
    precise float3 ret = wMul(V, U0, U1, U2, U3);
    return ret;
#endif
#else
    float4 U = cubicBezierBasis(uv.x);
    float4 V = cubicBezierBasis(uv.y);
    float3 U0 = mul(U, float4x3(c[0][0], c[0][1], c[0][2], c[0][3]));
    float3 U1 = mul(U, float4x3(c[1][0], c[1][1], c[1][2], c[1][3]));
    float3 U2 = mul(U, float4x3(c[2][0], c[2][1], c[2][2], c[2][3]));
    float3 U3 = mul(U, float4x3(c[3][0], c[3][1], c[3][2], c[3][3]));    
    return mul(V, float4x3(U0, U1, U2, U3));
#endif
}
#if 1
float3 bicubicBezierDu(in const float3 c[4][4], float2 uv)
{
    float4 U = cubicBezierBasisD(uv.x);
    float4 V = cubicBezierBasis(uv.y);
    
    float3 V0 = Mul(V, c[0][0], c[1][0], c[2][0], c[3][0]);
    float3 V1 = Mul(V, c[0][1], c[1][1], c[2][1], c[3][1]);
    float3 V2 = Mul(V, c[0][2], c[1][2], c[2][2], c[3][2]);
    float3 V3 = Mul(V, c[0][3], c[1][3], c[2][3], c[3][3]);
    return Mul(U, V0, V1, V2, V3);
}
float3 bicubicBezierDv(float3 c[4][4], float2 uv)
{
    float4 U = cubicBezierBasis(uv.x);
    float4 V = cubicBezierBasisD(uv.y);
    
    float3 U0 = Mul(U, c[0][0], c[0][1], c[0][2], c[0][3]);
    float3 U1 = Mul(U, c[1][0], c[1][1], c[1][2], c[1][3]);
    float3 U2 = Mul(U, c[2][0], c[2][1], c[2][2], c[2][3]);
    float3 U3 = Mul(U, c[3][0], c[3][1], c[3][2], c[3][3]);
    return Mul(V, U0, U1, U2, U3);
}
#else
float3 bicubicBezierDu(in const float3 c[4][4], float2 uv)
{
    float3 U = quadraticBezierBasis(uv.x);
    float4 V = cubicBezierBasis(uv.y);
    float3 U0 = mul(U, float3x3(c[0][1] - c[0][0], c[0][2] - c[0][1], c[0][3] - c[0][2]));
    float3 U1 = mul(U, float3x3(c[1][1] - c[1][0], c[1][2] - c[1][1], c[1][3] - c[1][2]));
    float3 U2 = mul(U, float3x3(c[2][1] - c[2][0], c[2][2] - c[2][1], c[2][3] - c[2][2]));
    float3 U3 = mul(U, float3x3(c[3][1] - c[3][0], c[3][2] - c[3][1], c[3][3] - c[3][2]));
    return Mul(V, U0, U1, U2, U3);
}

float3 bicubicBezierDv(in const float3 c[4][4], float2 uv)
{
    float4 U = cubicBezierBasis(uv.x);
    float3 V = quadraticBezierBasis(uv.y);
    float3 V0 = mul(V, float3x3(c[1][0] - c[0][0], c[2][0] - c[1][0], c[3][0] - c[2][0]));
    float3 V1 = mul(V, float3x3(c[1][1] - c[0][1], c[2][1] - c[1][1], c[3][1] - c[2][1]));
    float3 V2 = mul(V, float3x3(c[1][2] - c[0][2], c[2][2] - c[1][2], c[3][2] - c[2][2]));
    float3 V3 = mul(V, float3x3(c[1][3] - c[0][3], c[2][3] - c[1][3], c[3][3] - c[2][3]));
    return Mul(U, V0, V1, V2, V3);
}
#endif

float3 bicubicBezierNormal(in const float3 c[4][4], float2 uv)
{
#if 1
    float3 du = bicubicBezierDu(c, uv);
    float3 dv = bicubicBezierDv(c, uv);
    return normalize(cross(du, dv));
#else
    precise float3 D[3][3], E[2][2];
    
    for(int j = 0; j < 3; ++j)
    for(int i = 0; i < 3; ++i){
        D[j][i] = blerp(c[j][i], c[j][i + 1], c[j + 1][i], c[j + 1][i + 1], uv.x, uv.y);
    }
    
    for(int j = 0; j < 2; ++j)
    for(int i = 0; i < 2; ++i){
        E[j][i] = blerp(D[j][i], D[j][i + 1], D[j + 1][i], D[j + 1][i + 1], uv.x, uv.y);
    }
    
    float3 du = lerp(E[0][1] - E[0][0], E[1][1] - E[1][0], uv.y);
    float3 dv = lerp(E[1][0] - E[0][0], E[1][1] - E[0][1], uv.x);
    
    float3 ret = normalize(cross(du, dv));
    return ret;    
#endif
}

bool AABBInCullingFrustum(float3 min, float3 max)
{
    float4x4 mat = frameConst.cullingWorld2clip;

    float4 planes[6] = {
        mat[3] + mat[0], // left
        mat[3] - mat[0], // right
        mat[3] + mat[1], // bottom
        mat[3] - mat[1], // top
        mat[3] + mat[2], // near
        mat[3] - mat[2] // far
    };

    for (int i = 0; i < 6; i++)
    {
        // pick the corner most likely outside the plane
        float3 corner = float3((planes[i].x >= 0) ? max.x : min.x,
                               (planes[i].y >= 0) ? max.y : min.y,
                               (planes[i].z >= 0) ? max.z : min.z);

        if (dot(float4(corner, 1), planes[i]) < 0)
            return false; // outside this plane
    }
    return true; // inside all planes
}

float2x3 GetPatchAABB(in const float3 c[16])
{
    float3 minAABB = 1. / 0.;
    float3 maxAABB = -minAABB;
    for (int i = 0; i < 16; ++i)
    {
        minAABB = min(minAABB, c[i]);
        maxAABB = max(maxAABB, c[i]);
    }
    return float2x3(minAABB, maxAABB);
}

bool PatchAABBInCullingFrustum(in const float3 c[16])
{
    float2x3 aabb = GetPatchAABB(c);
    return AABBInCullingFrustum(aabb[0], aabb[1]);
}

static const int2x2 rots[] = {
    { 1, 0, 0, 1},
    { 0,-1, 1, 0},
    {-1, 0, 0,-1},
    { 0, 1,-1, 0},
/*
    { 1, 0, 0,-1},
    {-1, 0, 0, 1},
    { 0, 1, 1, 0},
    { 0,-1,-1, 0},*/
};
void RotateCage(in const float3 c[16], out float3 r[16], int idx){
    const int2x2 rot = rots[idx];
    for(int j = 0; j < 4; ++j){
        for(int i = 0; i < 4; ++i){
            int2 p  = int2(i, j);
            float2 p_ = mul(rot, p);
            if(any(rot[0] < 0)) p_.x += 3;
            if(any(rot[1] < 0)) p_.y += 3;
            r[p_.x + 4 * p_.y] = c[p.x + 4 * p.y];
        }
    }
}

float2 RotateUV(float2 uv, int idx){
    const int2x2 rot = rots[idx];
    float2 uv_ = mul(rot, uv);
    if(any(rot[0] < 0)) uv_.x += 1;
    if(any(rot[1] < 0)) uv_.y += 1;
    return uv_;
}
