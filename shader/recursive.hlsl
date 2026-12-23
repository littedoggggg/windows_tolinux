#pragma once
#include "common.hlsl"

int ConvertIdx(int tile)
{
    return int4(0, 1, 3, 2)[tile % 4];
}

float recParam(int x, int depth)
{   
#if 0
    if(x == 0) return 0.0;
    
    int hi = firstbithigh(x);
    
    uint mantissa = (x << (23 - hi)) & 0x7FFFFF;
    uint exponent = hi - depth + 127;
    
    return asfloat((exponent << 23) | mantissa);
#else
    return x / float(1l << depth);
#endif
}

// Subdivides a Bezier patch (control points b00 .. b33) defined over the parameter domain [0..1]x[0..1]
// to [u0..u1]x[v0..v1] (0 <= u0 < u1 <= 1, 0 <= v0 < v1 <= 1, make sure u1 != 0 and v1 != 0).
void SubdividePatch(inout float3 C[4][4], int x, int y, int depth)
{    
    #if 1 // (2*2*3*3 + 2*2*2*2 + 2*2*2*2) = 68 blerps = ca. 272 fmas
    
    float2 U = {recParam(x, depth), recParam(x + 1, depth)}, 
           V = {recParam(y, depth), recParam(y + 1, depth)};
        
    float3 D[2][2][3][3], E[2][2][2][2];
    
    for(int l = 0; l < 2; ++l)
    for(int k = 0; k < 2; ++k)
    for(int j = 0; j < 3; ++j)
    for(int i = 0; i < 3; ++i){
        D[l][k][j][i] = blerp(C[j + 0][i + 0],
                              C[j + 0][i + 1],
                              C[j + 1][i + 0],
                              C[j + 1][i + 1], U[k], V[l]);
    }
    
    for(int l = 0; l < 2; ++l)
    for(int k = 0; k < 2; ++k)
    for(int j = 0; j < 2; ++j)
    for(int i = 0; i < 2; ++i){
        E[l][k][j][i] = blerp(D[l][k][j + 0][i + 0],
                              D[l][k][j + 0][i + 1],
                              D[l][k][j + 1][i + 0],
                              D[l][k][j + 1][i + 1], U[k], V[l]);
    }
    
    for(int l = 0; l < 2; ++l)
    for(int k = 0; k < 2; ++k)
    for(int j = 0; j < 2; ++j)
    for(int i = 0; i < 2; ++i){
        C[2 * l + k][2 * j + i] = blerp(E[l][j][0][0],
                                        E[l][j][0][1],
                                        E[l][j][1][0],
                                        E[l][j][1][1], U[i], V[k]);
    }    
    #elif 0 // ca. 4 * 14 * 2 = 112 lerps = ca. 224 fmas    
    float u, t;
    
    u = recParam(x, depth);
    t = recParam(x+1, depth);
        
    for(int i = 0; i < 4; ++i){    
        float3 U[3], T[3], V[2], S[2];        
        for(int j = 0; j < 3; ++j){
            U[j] = lerp(C[i][j], C[i][j+1], u);
            T[j] = lerp(C[i][j], C[i][j+1], t);
        }
        for(int j = 0; j < 2; ++j){
            V[j] = lerp(U[j], U[j+1], u);
            S[j] = lerp(T[j], T[j+1], t);
        }   
        C[i][0] = lerp(V[0], V[1], u);
        C[i][1] = lerp(V[0], V[1], t);
        C[i][2] = lerp(S[0], S[1], u);
        C[i][3] = lerp(S[0], S[1], t);
    }
    
    u = recParam(y, depth);
    t = recParam(y+1, depth);
        
    for(int i = 0; i < 4; ++i){
        float3 U[3], T[3], V[2], S[2];
        for(int j = 0; j < 3; ++j){
            U[j] = lerp(C[j][i], C[j+1][i], u);
            T[j] = lerp(C[j][i], C[j+1][i], t);
        }
        for(int j = 0; j < 2; ++j){
            V[j] = lerp(U[j], U[j+1], u);
            S[j] = lerp(T[j], T[j+1], t);
        }
        C[0][i] = lerp(V[0], V[1], u);
        C[1][i] = lerp(V[0], V[1], t);
        C[2][i] = lerp(S[0], S[1], u);
        C[3][i] = lerp(S[0], S[1], t);
    }
    #else // 12 * 4 * 2 = 96 lerps = ca. 192 fmas
    float u0 = recParam(x, depth);
    float u1 = recParam(x+1, depth);
    float v0 = recParam(y, depth);
    float v1 = recParam(y+1, depth);
    for (int i = 0; i < 4; ++i) {
        C[i][3] = lerp(C[i][2], C[i][3], u1);
        C[i][2] = lerp(C[i][1], C[i][2], u1);
        C[i][1] = lerp(C[i][0], C[i][1], u1);
        C[i][3] = lerp(C[i][2], C[i][3], u1);
        C[i][2] = lerp(C[i][1], C[i][2], u1);
        C[i][3] = lerp(C[i][2], C[i][3], u1);
        
        C[i][0] = lerp(C[i][0], C[i][1], u0 / u1);
        C[i][1] = lerp(C[i][1], C[i][2], u0 / u1);
        C[i][2] = lerp(C[i][2], C[i][3], u0 / u1);
        C[i][0] = lerp(C[i][0], C[i][1], u0 / u1);
        C[i][1] = lerp(C[i][1], C[i][2], u0 / u1);
        C[i][0] = lerp(C[i][0], C[i][1], u0 / u1);
    }
    for (int i = 0; i < 4; ++i) {
        C[3][i] = lerp(C[2][i], C[3][i], v1);
        C[2][i] = lerp(C[1][i], C[2][i], v1);
        C[1][i] = lerp(C[0][i], C[1][i], v1);
        C[3][i] = lerp(C[2][i], C[3][i], v1);
        C[2][i] = lerp(C[1][i], C[2][i], v1);
        C[3][i] = lerp(C[2][i], C[3][i], v1);
        
        C[0][i] = lerp(C[0][i], C[1][i], v0 / v1);
        C[1][i] = lerp(C[1][i], C[2][i], v0 / v1);
        C[2][i] = lerp(C[2][i], C[3][i], v0 / v1);
        C[0][i] = lerp(C[0][i], C[1][i], v0 / v1);
        C[1][i] = lerp(C[1][i], C[2][i], v0 / v1);
        C[0][i] = lerp(C[0][i], C[1][i], v0 / v1);
    }
    #endif
}

bool IsPatchSubdivisionWatertight(in const float3 c[16], int x, int y, int depth)
{
    const int2 UV = int2(x, y);
    float3 c0[16] = c;
    
    SubdividePatch(c0, UV.x, UV.y, depth);

    int n = sizeof(rots) / sizeof(int2x2);
    
    //bool isBorder0 = x == 0;
    //bool isBorder1 = y == (1l << depth) - 1;
    //bool isBorder2 = x == (1l << depth) - 1;
    //bool isBorder3 = y == 0;

    //if(!isBorder0 && !isBorder1 && !isBorder2 && !isBorder3) return true;
    
    for(int r = 0; r < n; ++r){
        const int2x2 rot = rots[r];
        int2 UV_ = mul(rot, UV);
        if(any(rot[0] < 0)) UV_.x += (1l << depth) - 1;
        if(any(rot[1] < 0)) UV_.y += (1l << depth) - 1;
        
        float3 c_rot[16];
        for(int j = 0; j < 4; ++j){
            for(int i = 0; i < 4; ++i){
                int2 p  = int2(i, j);
                float2 p_ = mul(rot, p);
                if(any(rot[0] < 0)) p_.x += 3;
                if(any(rot[1] < 0)) p_.y += 3;
                c_rot[p_.x + 4 * p_.y] = c[p.x + 4 * p.y];
            }
        }
        SubdividePatch(c_rot, UV_.x, UV_.y, depth);
        
        for(int j = 0; j < 4; ++j){
            for(int i = 0; i < 4; ++i){
                int2 p  = int2(i, j);
                int2 p_ = mul(rot, p);
                if(any(rot[0] < 0)) p_.x += 3;
                if(any(rot[1] < 0)) p_.y += 3;                        
                
                if(any(c0[p.x + 4 * p.y] != c_rot[p_.x + 4 * p_.y])) return false;
            }
        }        
        /*
        if(isBorder0){
            for(int i = 0; i < 4; ++i){
                int2 p  = int2(i, 0);
                int2 p_ = mul(rot, p);
                if(any(rot[0] < 0)) p_.x += 3;
                if(any(rot[1] < 0)) p_.y += 3;
                
                if(any(c0[p.x + 4 * p.y] != c_rot[p_.x + 4 * p_.y])) return false;
            }
        }
        if(isBorder1){
            for(int j = 0; j < 4; ++j){
                int2 p  = int2(3, j);
                int2 p_ = mul(rot, p);
                if(any(rot[0] < 0)) p_.x += 3;
                if(any(rot[1] < 0)) p_.y += 3;
                
                if(any(c0[p.x + 4 * p.y] != c_rot[p_.x + 4 * p_.y])) return false;
            }
        }
        if(isBorder2){
            for(int i = 0; i < 4; ++i){
                int2 p  = int2(i, 3);
                int2 p_ = mul(rot, p);
                if(any(rot[0] < 0)) p_.x += 3;
                if(any(rot[1] < 0)) p_.y += 3;
                
                if(any(c0[p.x + 4 * p.y] != c_rot[p_.x + 4 * p_.y])) return false;
            }
        }
        if(isBorder3){
            for(int j = 0; j < 4; ++j){
                int2 p  = int2(0, j);
                int2 p_ = mul(rot, p);
                if(any(rot[0] < 0)) p_.x += 3;
                if(any(rot[1] < 0)) p_.y += 3;
                
                if(any(c0[p.x + 4 * p.y] != c_rot[p_.x + 4 * p_.y])) return false;
            }
        }
        */
    }
    
    return true;
}

float DistancePointSegment3d(float3 p, float3 a, float3 b)
{
    if(all(a == b)) return distance(p, a);
    
    // this should make it watertight
    float3 ab = b - a;
    float3 ba = a - b;
            
    float t = dot(p - a, ab) / dot(ab, ab);
    float s = dot(p - b, ba) / dot(ba, ba);
    
    precise float3 closest = (a * saturate(s)) + (b * saturate(t));
    return length(p - closest);
}

float DistancePointToTriangle(float3 p, float3 a, float3 b, float3 c)
{
    float3 ab = b - a, ac = c - a, ap = p - a;
    float d1 = dot(ab, ap), d2 = dot(ac, ap);
    
    // Vertex region A
    if (d1 <= 0 && d2 <= 0) return length(ap);
    
    // Vertex region B
    float3 bp = p - b;
    float d3 = dot(ab, bp), d4 = dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) return length(bp);
    
    // Edge region AB
    if (d1 >= 0 && d3 <= 0 && d1*d4 <= d3*d2)
        return length(ap - (d1 / (d1 - d3)) * ab);
    
    // Vertex region C
    float3 cp = p - c;
    float d5 = dot(ab, cp), d6 = dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) return length(cp);
    
    // Edge region AC
    if (d2 >= 0 && d6 <= 0 && d5*d2 <= d1*d6)
        return length(ap - (d2 / (d2 - d6)) * ac);
    
    // Edge region BC
    if (d4 >= d3 && d5 >= d6 && d3*d6 <= d5*d4)
        return length(bp - ((d4 - d3) / ((d4 - d3) + (d5 - d6))) * (c - b));
    
    // Face region
    float3 n = cross(ab, ac);
    return abs(dot(ap, n)) / length(n);
}

static const float a = 1./3.;
static const float b = 2./3.;
bool4 EdgesUnflat(const float3 c[16])
{  
    static const int4 edges[4] = {{0,1,2,3},{3,7,11,15},{12,13,14,15},{0,4,8,12}};
    precise static const float4 W = cubicBezierBasis(a);
    
    bool4 unflat;
    for(int i = 0; i < 4; ++i){
        const int4 edge = edges[i];
        float worldEpsilon = WorldEpsilon(lerp(c[edge.x], c[edge.w], 0.5));
        
        float3 evalA = wMul(W, c[edge.x], c[edge.y], c[edge.z], c[edge.w]);
        
        float lineDistance = DistancePointSegment3d(evalA, c[edge.x], c[edge.w]);
        float pointDistance = distance(evalA, lerp(c[edge.x], c[edge.w], a));
        unflat[i] = lerp(lineDistance, pointDistance, uv_weight) > worldEpsilon;

        if(!unflat[i]){
            float3 evalB = wMul(W, c[edge.w], c[edge.z], c[edge.y], c[edge.x]);
            
            float lineDistance = DistancePointSegment3d(evalB, c[edge.x], c[edge.w]);
            float pointDistance = distance(evalB, lerp(c[edge.w], c[edge.x], a));
            unflat[i] = lerp(lineDistance, pointDistance, uv_weight) > worldEpsilon;
        }
    }
    return unflat;
}

bool CenterUnflat(in const float3 c[16])
{
    float worldEpsilon = WorldEpsilon(c[5] * 0.25 + c[6] * 0.25 + c[9] * 0.25 + c[10] * 0.25);
    
    static const int4 points = int4(5,6,9,10);
    static const float4 us = float4(a,b,a,b);
    static const float4 vs = float4(a,a,b,b);
    
    float distA, distB;
    for(int i = 0; i < 4; ++i){
        float3 eval = bicubicBezier(c, float2(us[i], vs[i]));
    
        float aTriangleDistance = DistancePointToTriangle(eval, c[ 0], c[ 3], c[12]);
        float bTriangleDistance = DistancePointToTriangle(eval, c[15], c[12], c[ 3]);
        float triangleDistance = min(aTriangleDistance, bTriangleDistance);
        
        float pointDistance = distance(blerp(c[ 0], c[ 3], c[12], c[15], us[i], vs[i]), eval);
        
        if(lerp(triangleDistance, pointDistance, uv_weight) > worldEpsilon) return true;
    }
    return false;
}

bool GEZero(float x){
    //return asint(x) > 0;
    return (x + 16.) >= 16.;
}

void ProcessSubPatch(in const float3 subPatch[16], inout bool subdivide, out bool draw, out bool4 areEdgesUnflat)
{   
    bool patchInFrustum = true;
    
    #if PATCH_FRUSTUM_CULLING
    patchInFrustum = PatchAABBInCullingFrustum(subPatch);
    #endif
    
    subdivide = subdivide && patchInFrustum;
    
    #if !FORCE_RECURSE
    if(subdivide){ //  it is possible to recurse, check if we need to
        areEdgesUnflat = EdgesUnflat(subPatch);
        subdivide = any(areEdgesUnflat);
        if(!subdivide){ // edges are all flat, check if inner still need recursion
           subdivide = CenterUnflat(subPatch);
        }
    }
    #endif
        
    draw = !subdivide && patchInFrustum;
    if(draw){
    #if BACK_QUAD_CULLING
        float4 A = mul(frameConst.cullingWorld2clip, float4(subPatch[ 0], 1));
        float4 B = mul(frameConst.cullingWorld2clip, float4(subPatch[ 3], 1));
        float4 C = mul(frameConst.cullingWorld2clip, float4(subPatch[12], 1));
        float4 D = mul(frameConst.cullingWorld2clip, float4(subPatch[15], 1));
        
        if(GEZero(A.z) && GEZero(B.z) && GEZero(C.z) && GEZero(D.z)){
            float2 a = A.xy / A.w;
            float2 b = B.xy / B.w;
            float2 c = C.xy / C.w;
            float2 d = D.xy / D.w;

            float Nz = determinant(float2x2(b - a, c - a));
            float Mz = determinant(float2x2(c - d, b - d));
            bool frontFacing = GEZero(Nz) || GEZero(Mz);
            draw = draw && frontFacing;
        }
    #endif
    }
}

void Subdivide(const in Quad q, in const bool4 areEdgesUnflat, out Quad output[4])
{
    int nextDepth = q.depth + 1;
    int tile = ((q.y & 1) << 1) | (q.x & 1);
    int edge = ConvertIdx(tile);
    int prevEdge = (edge + 3) % 4;
    int4 depthsAround = q.depth;
    depthsAround[prevEdge] = q.adepth;
    depthsAround[edge] = q.bdepth;
    
    for(int i = 0;i < 4; ++i){
        output[i].patchId = q.patchId;
        output[i].depth = nextDepth;
        output[i].x = (q.x << 1) + (i & 1);
        output[i].y = (q.y << 1) + (i >> 1);
    }
    output[0].adepth = output[2].bdepth = areEdgesUnflat.w ? nextDepth : depthsAround.w;
    output[1].adepth = output[0].bdepth = areEdgesUnflat.x ? nextDepth : depthsAround.x;
    output[2].adepth = output[3].bdepth = areEdgesUnflat.z ? nextDepth : depthsAround.z;
    output[3].adepth = output[1].bdepth = areEdgesUnflat.y ? nextDepth : depthsAround.y;
}

groupshared uint shared_NumVertices;
groupshared uint shared_NumTriangles;

void DrawQuadMeshShaderBody(
    const Quad q,
    const uint gtid,
    const bool exit,
    out Vertex verts[6 * 32],
    out uint3 tris[4 * 32])
{
    if (WaveGetLaneCount() < 32) {
        shared_NumVertices  = 0;
        shared_NumTriangles = 0;
        
        GroupMemoryBarrierWithGroupSync();
    }

    int numVerticesThread = 0;
    int numTrianglesThread = 0;
    
    int2 orig;
    int tile;
    int edge;
    
    int2 aWedgePos;    
    bool aWedge, bWedge;
        
    if (!exit){
        orig = int2(q.x, q.y);
        tile = ((q.y & 1) << 1) | (q.x & 1);
        edge = ConvertIdx(tile);
    
        aWedgePos = orig;
    
        aWedge = false;
        if ((q.adepth + 1) < q.depth)
        {
            int depthDelta = q.depth - q.adepth;
            aWedgePos[!(edge & 1)] >>= depthDelta;
            aWedgePos[!(edge & 1)] += tile & 1;
            aWedgePos[!(edge & 1)] <<= depthDelta;
            aWedge = aWedgePos[!(edge & 1)] != orig[!(edge & 1)];
        }
    
        bWedge = q.bdepth < q.depth;
        
        #if !(SLITHER_TRIANGLES)
        aWedge = bWedge = false;
        #endif
        
        numVerticesThread  = 4 + aWedge + bWedge;
        numTrianglesThread = 2 + aWedge + bWedge;
    }
    
    int groupNumVertices;
    int groupNumTriangles;
    int groupVertexIdx;
    int groupTriangleIdx;

    if (WaveGetLaneCount() < 32)
    {
        InterlockedAdd(shared_NumVertices, numVerticesThread, groupVertexIdx);
        InterlockedAdd(shared_NumTriangles, numTrianglesThread, groupTriangleIdx);

        GroupMemoryBarrierWithGroupSync();

        groupNumVertices = shared_NumVertices;
        groupNumTriangles = shared_NumTriangles;
    }
    else
    {
        groupNumVertices  = WaveActiveSum(numVerticesThread);
        groupNumTriangles = WaveActiveSum(numTrianglesThread);
        groupVertexIdx    = WavePrefixSum(numVerticesThread);
        groupTriangleIdx  = WavePrefixSum(numTrianglesThread);
    }
    
    SetMeshOutputCounts(groupNumVertices, groupNumTriangles);
    
    if(exit) return;
            
    
    #if PROFILING
    InterlockedAdd(profilerBuffer[0].numPatches, 1);
    InterlockedAdd(profilerBuffer[0].numVertices, numVerticesThread);
    InterlockedAdd(profilerBuffer[0].numTriangles, numTrianglesThread);    
    InterlockedAdd(profilerBuffer[0].numWedges, aWedge + bWedge);    
    InterlockedMin(profilerBuffer[0].minDepth, q.depth);
    InterlockedMax(profilerBuffer[0].maxDepth, q.depth);
    #endif
    
    const float3 c[4][4] = patches[q.patchId].positions;
            
    Vertex v;
    
    v.patchId = q.patchId;
    
    v.uv.x = recParam(q.x + 0, q.depth);
    v.uv.y = recParam(q.y + 0, q.depth);
    v.posWorld = bicubicBezier(c, v.uv);
    v.posClip = mul(frameConst.world2clip, float4(v.posWorld, 1));
    verts[groupVertexIdx + 0] = v;
    
    v.uv.x = recParam(q.x + 1, q.depth);
    v.uv.y = recParam(q.y + 0, q.depth);
    v.posWorld = bicubicBezier(c, v.uv);
    v.posClip = mul(frameConst.world2clip, float4(v.posWorld, 1));
    verts[groupVertexIdx + 1] = v;
    
    v.uv.x = recParam(q.x + 0, q.depth);
    v.uv.y = recParam(q.y + 1, q.depth);
    v.posWorld = bicubicBezier(c, v.uv);
    v.posClip = mul(frameConst.world2clip, float4(v.posWorld, 1));
    verts[groupVertexIdx + 2] = v;
    
    v.uv.x = recParam(q.x + 1, q.depth);
    v.uv.y = recParam(q.y + 1, q.depth);
    v.posWorld = bicubicBezier(c, v.uv);
    v.posClip = mul(frameConst.world2clip, float4(v.posWorld, 1));
    verts[groupVertexIdx + 3] = v;
    
    tris[groupTriangleIdx + 0] = groupVertexIdx + uint3(0, 1, 2);
    tris[groupTriangleIdx + 1] = groupVertexIdx + uint3(3, 2, 1);
    
    if (aWedge)
    {
        aWedgePos[(edge & 1)] += (tile >> 1);
        
        v.uv.x = recParam(aWedgePos.x, q.depth);
        v.uv.y = recParam(aWedgePos.y, q.depth);
        
        v.posWorld = bicubicBezier(c, v.uv);
        v.posClip = mul(frameConst.world2clip, float4(v.posWorld, 1));
        verts[groupVertexIdx + 4] = v;
       
        tris[groupTriangleIdx + 2] = groupVertexIdx + uint3(tile, ConvertIdx(edge + 3), 4);
    }
    if (bWedge)
    {
        int2 bWedgePos = orig;
        int depthDelta = q.depth - q.bdepth;
        
        bWedgePos[!(edge & 1)] += tile & 1;
        bWedgePos[ (edge & 1)] >>= depthDelta;
        bWedgePos[ (edge & 1)] += !(tile >> 1);
        bWedgePos[ (edge & 1)] <<= depthDelta;
    
        v.uv.x = recParam(bWedgePos.x, q.depth);
        v.uv.y = recParam(bWedgePos.y, q.depth);
        v.posWorld = bicubicBezier(c, v.uv);
        v.posClip = mul(frameConst.world2clip, float4(v.posWorld, 1));
        verts[groupVertexIdx + 4 + aWedge] = v;

        tris[groupTriangleIdx + 2 + aWedge] = groupVertexIdx + uint3(ConvertIdx(edge + 1), tile, 4 + aWedge);
    }
}
