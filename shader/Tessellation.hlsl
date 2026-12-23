#include "common.hlsl"

[Shader("vertex")]
Empty TessellationVertexShader()
{
    return (Empty) 0;
}

[Shader("hull")]
[Domain("quad")]
[Partitioning("fractional_even")]
[OutputTopology("triangle_ccw")]
[OutputControlPoints(16)]
[PatchConstantFunc("TessellationHullShaderConst")]
Empty TessellationHullShader(
    uint patchId : SV_PrimitiveID,
    InputPatch<Empty, 1> patch,
    uint i : SV_OutputControlPointID
){
    return (Empty) 0;
}

struct HSConstData
{
    float edges[4] : SV_TessFactor;
    float inside[2] : SV_InsideTessFactor;
};

int RoundUpTwo(float f)
{
    return (int)ceil(f / 2.0) * 2;
}

HSConstData TessellationHullShaderConst(InputPatch<Empty, 1> _, uint patchId : SV_PrimitiveID)
{
    HSConstData o = (HSConstData)0;

    const float3 c[4][4] = patches[patchId].positions;
    
    bool visible = PatchAABBInCullingFrustum(c);
    
    if(visible){
        float4 Mu, Mv;
        for(int i = 0; i < 4; ++i){
            precise float x = length((c[i][0] + c[i][2]) - (2 * c[i][1]));
            precise float y = length((c[i][1] + c[i][3]) - (2 * c[i][2]));
            precise float z = length((c[0][i] + c[2][i]) - (2 * c[1][i]));
            precise float w = length((c[1][i] + c[3][i]) - (2 * c[2][i]));
            Mu[i] = 6 * max(x, y);
            Mv[i] = 6 * max(z, w);
        }
        
        static const int FACTOR = 2;
        
        o.edges[0] = clamp(sqrt(Mv.x / (4 * FACTOR * WorldEpsilon(lerp(c[3][0], c[0][0], 0.5)))), 1, 64);
        o.edges[1] = clamp(sqrt(Mu.x / (4 * FACTOR * WorldEpsilon(lerp(c[0][0], c[0][3], 0.5)))), 1, 64);
        o.edges[2] = clamp(sqrt(Mv.w / (4 * FACTOR * WorldEpsilon(lerp(c[0][3], c[3][3], 0.5)))), 1, 64);
        o.edges[3] = clamp(sqrt(Mu.w / (4 * FACTOR * WorldEpsilon(lerp(c[3][3], c[3][0], 0.5)))), 1, 64); 
                
        float mMu = max(max(Mu.x, Mu.y), max(Mu.z, Mu.w));
        float mMv = max(max(Mv.x, Mv.y), max(Mv.z, Mv.w));
        
        float Muv = 0;
        for (int i = 0; i <= 2; ++i) {
            for (int j = 0; j <= 2; ++j) {
                float3 cuv = 9 * c[j + 0][i + 0] - 
                             9 * c[j + 0][i + 1] - 
                             9 * c[j + 1][i + 0] + 
                             9 * c[j + 1][i + 1];
                Muv = max(Muv, length(cuv));
            }
        }
        
        float centerEps = WorldEpsilon(c[1][1] * 0.25 + c[1][2] * 0.25 + c[2][1] * 0.25 + c[2][2] * 0.25);
        
        o.inside[0] = clamp(sqrt((mMu+Muv) / (4 * FACTOR * centerEps)), 1, 64);
        o.inside[1] = clamp(sqrt((mMv+Muv) / (4 * FACTOR * centerEps)), 1, 64);
       
        #if FORCE_RECURSE
        o.edges[0] = o.edges[1] = o.edges[2] = o.edges[3] = 64;
        o.inside[0] = o.inside[1] = 64;
        #endif
        
        #if PROFILING
        InterlockedAdd(profilerBuffer[0].numPatches, 1);        
        
        uint depth = ceil(max(log2(o.inside[0]), log2(o.inside[1])));
        InterlockedMin(profilerBuffer[0].minDepth, depth);
        InterlockedMax(profilerBuffer[0].maxDepth, depth);
        
        int2 grid = int2(RoundUpTwo(o.inside[0]), RoundUpTwo(o.inside[1]));        
        int2 inner = max(0, grid - 2);
        
        if(o.inside[0] <= 2) inner.x = 0;
        if(o.inside[1] <= 2) inner.y = 0;
            
        int numTriangles = 2 * inner[0] * inner[1];
        numTriangles += RoundUpTwo(o.edges[0]) + inner[1];
        numTriangles += RoundUpTwo(o.edges[1]) + inner[0];
        numTriangles += RoundUpTwo(o.edges[2]) + inner[1];
        numTriangles += RoundUpTwo(o.edges[3]) + inner[0];
        
        InterlockedAdd(profilerBuffer[0].numTriangles, numTriangles);
        
        int numTrianglesNative = 2 * grid.x * grid.y;
        
        if(numTrianglesNative < numTriangles){
            InterlockedAdd(profilerBuffer[0].numWedges, numTriangles - numTrianglesNative);
        }
        #endif
    }

    return o;
}

[Domain("quad")]
Vertex TessellationDomainShader(
    uint patchId : SV_PrimitiveID,
    HSConstData hs,
    float2 uv : SV_DomainLocation,
    const OutputPatch<Empty, 16> _)
{
    Vertex v;
    v.posWorld = bicubicBezier(patches[patchId].positions, uv);    
    //v.posWorld = blerp(patches[patchId].positions[0], patches[patchId].positions[3], patches[patchId].positions[12], patches[patchId].positions[15], uv.x, uv.y);
    v.posClip = mul(frameConst.world2clip, float4(v.posWorld, 1));
    v.uv = uv;
    v.patchId = patchId;
    return v;
}
