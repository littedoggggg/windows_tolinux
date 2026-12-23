#include "recursive.hlsl"

StructuredBuffer<Quad> quadsFrom : register(t1);
StructuredBuffer<Quad> quadsDone : register(t2);
RWStructuredBuffer<Quad> quadsToRW : register(u0);
RWStructuredBuffer<Quad> quadsDoneRW : register(u1);

RWStructuredBuffer<DispatchArguments> dispatchArguments : register(u2);

cbuffer Arguments : register(b1)
{
    uint arguments;
}

[NumThreads(256, 1, 1)]
void FirstSubdivideCS(uint dtid : SV_DispatchThreadId){
    uint numPatches, _;
    patches.GetDimensions(numPatches, _);
    
    if (dtid >= numPatches) return;
    
    Quad q = (Quad)0;
    q.patchId = dtid;
    
    bool recurse = true;
    bool draw;
    bool4 areEdgesUnflat;
    ProcessSubPatch(patches[dtid].positions, recurse, draw, areEdgesUnflat);
    
    bool subdivide = true;
    if (recurse){
        int slot;
        InterlockedAdd(quadsToRW[0].patchId, 4, slot);
        if(slot >= frameConst.maxQuads){
            quadsToRW[0].patchId = frameConst.maxQuads-1;
            return;
        }
        
        ++slot; // very important not to forget that the global counter is at 0
                        
        Quad output[4];
        Subdivide(q, areEdgesUnflat, output);
        for(int i = 0;i < 4; ++i){
            quadsToRW[slot + i] = output[i];
        }
        
    } else if (draw){
        int slot;
        InterlockedAdd(quadsDoneRW[0].patchId, 1, slot);
        if(slot >= frameConst.maxQuads){
            quadsDoneRW[0].patchId = frameConst.maxQuads-1;
            return;
        }
        quadsDoneRW[slot + 1] = q;
    }
}

static const int pachesPerGroup = 32;
static const int meshYfactor = 64;

[NumThreads(1, 1, 1)]
void PrepareDispatchCS(){
    if ((arguments >> 0) & 1){
        quadsToRW[0].patchId = 0;
    }
    if ((arguments >> 1) & 1){
        dispatchArguments[0].ThreadGroupCountX = (quadsFrom[0].patchId + 255) / 256;
        dispatchArguments[0].ThreadGroupCountY = 1;
        dispatchArguments[0].ThreadGroupCountZ = 1;
    }
    if ((arguments >> 2) & 1){
        int denom = pachesPerGroup * meshYfactor;
        dispatchArguments[0].ThreadGroupCountX = (quadsDone[0].patchId + denom - 1) / denom;
        dispatchArguments[0].ThreadGroupCountY = meshYfactor;
        dispatchArguments[0].ThreadGroupCountZ = 1;
    }
}

[NumThreads(256, 1, 1)]
void SubdivideCS(uint dtid : SV_DispatchThreadId){ 
    const int numPatches = quadsFrom[0].patchId;
    if (dtid >= numPatches) return;
    
    Quad q = quadsFrom[1 + dtid];
    
    float3 subPatch[4][4] = patches[q.patchId].positions;
    SubdividePatch(subPatch, q.x, q.y, q.depth);
    
    bool recurse = true;
    bool draw;
    bool4 areEdgesUnflat;
    ProcessSubPatch(subPatch, recurse, draw, areEdgesUnflat);
        
    if (recurse){
        int slot;
        InterlockedAdd(quadsToRW[0].patchId, 4, slot);
        if(slot >= frameConst.maxQuads){
            quadsToRW[0].patchId = frameConst.maxQuads-1;
            return;
        }
        ++slot; // very important not to forget that the global counter is at 0
        
        
        Quad output[4];
        Subdivide(q, areEdgesUnflat, output);
        for(int i = 0;i < 4; ++i){
            quadsToRW[slot + i] = output[i];
        }                
    } else if (draw){
        int slot;
        InterlockedAdd(quadsDoneRW[0].patchId, 1, slot);
        if(slot >= frameConst.maxQuads){
            quadsDoneRW[0].patchId = frameConst.maxQuads-1;
            return;
        }
        
        quadsDoneRW[slot + 1] = q;
    }
}

[OutputTopology("triangle")]
[NumThreads(32, 1, 1)]
void MeshShader(
    const uint gtid : SV_GroupThreadId,
    const uint2 gid : SV_GroupId,
    out vertices Vertex verts[6 * 32],
    out indices uint3 tris[4 * 32]
){
    const int flattendGid = gid.x * meshYfactor + gid.y;
    const int quadIdx = flattendGid * 32 + gtid;
    
    const int numTotalQuads = quadsDone[0].patchId;    
    const bool exit = quadIdx >= numTotalQuads;
    
    Quad q = (Quad)0;
    if(!exit) q = quadsDone[quadIdx + 1];
    DrawQuadMeshShaderBody(q, gtid, exit, verts, tris);
}
