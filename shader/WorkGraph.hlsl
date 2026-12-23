#include "recursive.hlsl"
#include "PixelShader.hlsl"

struct DispatchGridRecord
{
    uint grid : SV_DispatchGrid;
};

[Shader("node")]
[NodeIsProgramEntry]
[NodeLaunch("broadcasting")]
[NodeMaxDispatchGrid((1 << 16) - 1, 1, 1)]
[NumThreads(32, 1, 1)]
void Entry(
    uint gtid : SV_GroupThreadId,
    uint gid : SV_GroupId,
    uint dtid : SV_DispatchThreadId,
    DispatchNodeInputRecord<DispatchGridRecord> input,
    #if DRAW_CAGE
    [MaxRecords(32)] NodeOutput<Quad> DrawCageMeshNode,
    #endif
    [MaxRecords(4*32)] NodeOutput<Quad> QuadNode,
    #if SPECIAL_NODES
    [MaxRecords(32)] NodeOutput<Quad> BundleMinimalQuads
    #else
    [MaxRecords(32)]   NodeOutput<Quad> BundleQuads
    #endif    
){
    uint numPatches, _;
    patches.GetDimensions(numPatches, _);
    
    bool patchExists = dtid < numPatches;
        
    Quad q = (Quad)0;
    q.patchId = dtid;
    
    bool subdivide = true;
    bool draw;
    bool4 areEdgesUnflat;
    if(patchExists) {
        ProcessSubPatch(patches[dtid].positions, subdivide, draw, areEdgesUnflat);    
    }
    
    bool writeRecurseOutput = patchExists && subdivide;
    ThreadNodeOutputRecords<Quad> recurseTO = QuadNode.GetThreadNodeOutputRecords(writeRecurseOutput * 4);    
    if(writeRecurseOutput){
        Quad output[4];
        Subdivide(q, areEdgesUnflat, output);
        for(int i = 0;i < 4; ++i){
            recurseTO.Get(i) = output[i];
        }
    }
    recurseTO.OutputComplete();
    
    bool writeDrawOutput = patchExists && draw;
    
    #if SPECIAL_NODES
    ThreadNodeOutputRecords<Quad> drawGO = BundleMinimalQuads.GetThreadNodeOutputRecords(writeDrawOutput);
    #else 
    ThreadNodeOutputRecords<Quad> drawGO = BundleQuads.GetThreadNodeOutputRecords(writeDrawOutput);    
    #endif
    if(writeDrawOutput){
        drawGO.Get() = q;
    }
    drawGO.OutputComplete();
    #if DRAW_CAGE    
    ThreadNodeOutputRecords<Quad> o = DrawCageMeshNode.GetThreadNodeOutputRecords(patchExists);
    if(patchExists){
        o.Get() = q;
    }
    o.OutputComplete();    
    #endif
}

[Shader("node")]
[NodeLaunch("thread")]
[NodeMaxRecursionDepth(MAX_SUPPORTED_DEPTH - 1)]
void QuadNode(
    ThreadNodeInputRecord<Quad> input,
    [MaxRecords(4)] NodeOutput<Quad> QuadNode,
    [MaxRecords(1)] NodeOutput<Quad> BundleQuads
    #if SPECIAL_NODES
    , [MaxRecordsSharedWith(BundleQuads)] NodeOutput<Quad> BundleMinimalQuads
    #endif
){
    const Quad q = input.Get();
    
    float3 subPatch[4][4] = patches[q.patchId].positions;
    
    //#define CHECK_WATERTIGHT_SUBDIVISION
    #ifdef CHECK_WATERTIGHT_SUBDIVISION
    if(!IsPatchSubdivisionWatertight(subPatch, q.x, q.y, q.depth)) return;
    #endif
    
    SubdividePatch(subPatch, q.x, q.y, q.depth);

    bool subdivide = GetRemainingRecursionLevels() != 0;
    bool draw;
    bool4 areEdgesUnflat;
    ProcessSubPatch(subPatch, subdivide, draw, areEdgesUnflat);
   
    ThreadNodeOutputRecords<Quad> recurseTO = QuadNode.GetThreadNodeOutputRecords(subdivide * 4);
    if(subdivide){
        Quad output[4];
        Subdivide(q, areEdgesUnflat, output);
        for(int i = 0;i < 4; ++i){
            recurseTO.Get(i) = output[i];
        }
    }
    recurseTO.OutputComplete();
    
    #if SPECIAL_NODES
    bool needsWedge = (q.adepth < q.depth) || (q.bdepth < q.depth);
    #else
    bool needsWedge = true;
    #endif
    
    bool drawOutput        = draw && needsWedge;    
    ThreadNodeOutputRecords<Quad> drawTO = BundleQuads.GetThreadNodeOutputRecords(drawOutput);
    if(drawOutput) drawTO.Get() = q;
    drawTO.OutputComplete();
    
    #if SPECIAL_NODES
    bool drawMinimalOutput = draw && !needsWedge;
    ThreadNodeOutputRecords<Quad> drawMinimalTO = BundleMinimalQuads.GetThreadNodeOutputRecords(drawMinimalOutput);
    if(drawMinimalOutput) drawMinimalTO.Get() = q;   
    drawMinimalTO.OutputComplete();
    #endif
}

static const int bundleSize = BUNDLE_FACTOR * 32;
struct QuadBundle
{
#if DYNAMIC_GRID
    uint grid : SV_DispatchGrid;
#endif
    int count;
    Quad quads[bundleSize];
};

[Shader("node")]
[NodeLaunch("coalescing")]
[NumThreads(bundleSize, 1, 1)]
void BundleQuads(
    const uint gtid : SV_GroupThreadID,
    [MaxRecords(bundleSize)] GroupNodeInputRecords<Quad> input,
    [MaxRecords(1)] NodeOutput<QuadBundle> DrawQuadMeshNode
){
    GroupNodeOutputRecords<QuadBundle> o = DrawQuadMeshNode.GetGroupNodeOutputRecords(1);
    o.Get().count = input.Count();
    #if DYNAMIC_GRID
    o.Get().grid = (input.Count() + 31) / 32;
    #endif
    if(gtid < input.Count()){
        o.Get().quads[gtid] = input.Get(gtid);
    }
    o.OutputComplete();
}

#if SPECIAL_NODES
[Shader("node")]
[NodeLaunch("coalescing")]
[NumThreads(bundleSize, 1, 1)]
void BundleMinimalQuads(
    const uint gtid : SV_GroupThreadID,
    [MaxRecords(bundleSize)] GroupNodeInputRecords<Quad> input,
    [MaxRecords(1)] NodeOutput<QuadBundle> DrawMinimalQuadMeshNode
){
    GroupNodeOutputRecords<QuadBundle> o = DrawMinimalQuadMeshNode.GetGroupNodeOutputRecords(1);
    o.Get().count = input.Count();
    if(gtid < input.Count()){
        o.Get().quads[gtid] = input.Get(gtid);
    }
    o.OutputComplete();
}


static const int simpleQuadsPerGroup = 64;

struct C{
    float3 c[16];
};

groupshared C cs[simpleQuadsPerGroup];

[Shader("node")]
[NodeLaunch("mesh")]
[NodeId("DrawMinimalQuadMeshNode")]
[OutputTopology("triangle")]
[NodeDispatchGrid((bundleSize + simpleQuadsPerGroup - 1) / simpleQuadsPerGroup, 1, 1)]
[NumThreads(128, 1, 1)]
void DrawMinimalQuadMeshShader(
    DispatchNodeInputRecord<QuadBundle> input,
    const uint gtid : SV_GroupThreadId,
    const uint gid : SV_GroupId,
    out vertices Vertex verts[4 * simpleQuadsPerGroup],
    out indices uint3 tris[2 * simpleQuadsPerGroup]
){  
    int numGlobalQuads = input.Get().count;
    
    int numQuadsBeforeGroup = simpleQuadsPerGroup * gid;    
    int numQuadsGroup = clamp(numGlobalQuads - numQuadsBeforeGroup, 0, simpleQuadsPerGroup);
    
    int numVertices  = numQuadsGroup * 4;
    int numTriangles = numQuadsGroup * 2;
    
    SetMeshOutputCounts(numVertices, numTriangles);
    
    /*
    if(gtid < numQuadsGroup){
        int patchId = input.Get().quads[numQuadsBeforeGroup + gtid].patchId;
        cs[gtid].c = patches[patchId].positions;
    }
    GroupMemoryBarrierWithGroupSync();
    */
    Vertex v;
    for(int i = 0; i < 2; ++i){
        int vertId = 128 * i + gtid;
        if(vertId >= numVertices) continue;
        
        int localQuadId = vertId / 4;
        int cornerId = vertId % 4;
        
        int globalQuadId = numQuadsBeforeGroup + localQuadId;
        
        Quad q = input.Get().quads[globalQuadId];
        
        v.patchId = q.patchId;
    
        v.uv.x = recParam(q.x + ((cornerId >> 0) & 1), q.depth);
        v.uv.y = recParam(q.y + ((cornerId >> 1) & 1), q.depth);        
        //v.posWorld = bicubicBezier(cs[localQuadId].c, v.uv);        
        v.posWorld = bicubicBezier(patches[q.patchId].positions, v.uv);
        
        v.posClip = mul(frameConst.world2clip, float4(v.posWorld, 1));
       
        verts[vertId] = v;
    }    
    {
        int triId = gtid;
        if(triId >= numTriangles) return;
        
        int localQuadId = triId / 2;
        int sideId = triId % 2;
        
        tris[triId] = 4 * localQuadId + (sideId ? uint3(1,3,2) : uint3(0,1,2));
    }    
}
float4 DrawMinimalQuadPixelShader(
    Vertex vertex,
    float3 bary : SV_Barycentrics) : SV_TARGET
{
    return PixelShader(vertex, bary);
}
#endif

[Shader("node")]
[NodeLaunch("mesh")]
[NodeId("DrawQuadMeshNode")]
[OutputTopology("triangle")]
#if DYNAMIC_GRID
[NodeMaxDispatchGrid((bundleSize + 31) / 32, 1, 1)]
#else
[NodeDispatchGrid((bundleSize + 31) / 32, 1, 1)]
#endif
[NumThreads(32, 1, 1)]
void DrawQuadMeshShader(
    DispatchNodeInputRecord<QuadBundle> input,
    const uint gtid : SV_GroupThreadId,
    const uint dtid : SV_DispatchThreadId,
    out vertices Vertex verts[6 * 32],
    out indices uint3 tris[4 * 32]
){
    const int numPatchesDispatch = input.Get().count;
    bool exit = dtid >= numPatchesDispatch;
    
    Quad q = input.Get().quads[exit ? 0 : dtid];
    DrawQuadMeshShaderBody(q, gtid, exit, verts, tris);
}

float4 DrawQuadPixelShader(
    Vertex vertex,
    float3 bary : SV_Barycentrics) : SV_TARGET
{
    return PixelShader(vertex, bary);
}


#if DRAW_CAGE

struct CageVertex {
    float4 posClip : SV_POSITION;
};
struct CagePrimitive {
    float3 color : COLOR0;
    bool isLine : BLEND_INDICES0;
};

static const int numPoints = 16;
static const int numLines = 2 * 3 * 4;

static const int numVertsPoint = 3;
static const int numVertsLine = 4;

static const int numTrisPoint = 1;
static const int numTrisLine  = 2;

static const int numVerts = numVertsPoint * numPoints + numVertsLine * numLines;
static const int numTris  = numTrisPoint  * numPoints + numTrisLine  * numLines;

    
[Shader("node")]
[NodeLaunch("mesh")]
[NodeId("DrawCageMeshNode")]
[OutputTopology("triangle")]
[NodeDispatchGrid(1, 1, 1)]
[NumThreads(1, 1, 1)]
void DrawCageMeshShader(
    DispatchNodeInputRecord<Quad> input,
    const uint gtid : SV_GroupThreadId,
    out vertices CageVertex verts[numVerts],
    out indices uint3 tris[numTris],
    out primitives CagePrimitive prims[numTris]
){
    SetMeshOutputCounts(numVerts, numTris);
    
    
    const Quad q = input.Get();    
    const float3 c[16] = patches[q.patchId].positions;
           
    float aspect = float(frameConst.renderSize.x) / frameConst.renderSize.y;
    float scale = 1;
    scale = min(scale, distance(c[ 0], c[ 3]));
    scale = min(scale, distance(c[ 3], c[15]));
    scale = min(scale, distance(c[15], c[12]));
    scale = min(scale, distance(c[12], c[ 0]));
    scale *= 0.9;//1.5;
    float ls = 0.005;
    
    static const float2 pointOffset[3] = {{0, sqrt(3)/3.}, {-0.5, -sqrt(3)/6.}, {0.5, -sqrt(3)/6.}};
        
    CageVertex v;
    CagePrimitive prim;
    prim.isLine = false;
    
    for(int i = 0; i < numTris; ++i){
        tris[i] = 0;
    }
    
    
    for(int i = 0; i < 16; ++i){
        float4 clipPos = mul(frameConst.world2clip, float4(c[i], 1));
        for(int j = 0; j < 3; ++j){
            v.posClip = clipPos + 0.075 * scale * float4(pointOffset[j].x, pointOffset[j].y * aspect, 0, 0);        
            verts[3 * i + j] = v;
        }        
        tris[i] = 3 * i + uint3(0,1,2);
        prims[i] = prim;
    }
    
    prim.isLine = true;
    
    const float3 C[4][4] = c;
    
    float3 camForward = -normalize(((frameConst.world2cam))[2].xyz);
    
    for(int k = 0; k < 2; ++k)
    for(int j = 0; j < 4; ++j)
    for(int i = 0; i < 3; ++i){
        float3 a,b;
        if(k == 0){
            a = C[j][i + 0];
            b = C[j][i + 1];
        }else{
            a = C[i + 0][j];
            b = C[i + 1][j];
        }
        int baseVert = 3 * 16 + 12 * 4 * k + 12 * j + 4 * i;
        int baseTri  =     16 + 12 * 2 * k +  6 * j + 2 * i;
                        
        float3 ab = normalize(b - a);
                
        float3 aCam = mul(frameConst.world2cam, float4(a, 1)).xyz;
        float3 bCam = mul(frameConst.world2cam, float4(b, 1)).xyz;
        
        float3 aFromCam = mul(transpose(frameConst.world2cam), float4(aCam,0)).xyz;
        float3 bFromCam = mul(transpose(frameConst.world2cam), float4(bCam,0)).xyz;
        
        float3 aPerp = normalize(cross(ab, aFromCam));
        float3 bPerp = normalize(cross(ab, bFromCam));
                
        v.posClip = mul(frameConst.world2clip, float4(a + ls * scale * aPerp, 1));
        verts[baseVert + 0] = v;
        
        v.posClip = mul(frameConst.world2clip, float4(a - ls * scale * aPerp, 1));
        verts[baseVert + 1] = v;
        
        v.posClip = mul(frameConst.world2clip, float4(b + ls * scale * bPerp, 1));
        verts[baseVert + 2] = v;
        
        v.posClip = mul(frameConst.world2clip, float4(b - ls * scale * bPerp, 1));
        verts[baseVert + 3] = v;

        tris[baseTri + 0] = baseVert + uint3(0,1,2); prims[baseTri + 0] = prim;
        tris[baseTri + 1] = baseVert + uint3(1,3,2); prims[baseTri + 1] = prim;
    }    
}

struct Pixel
{
    float4 color : SV_Target;
    float  depth : SV_Depth;
};
   
Pixel DrawCagePixelShader(
    CageVertex    vert,
    CagePrimitive prim,
    float3 bary : SV_Barycentrics)
{
    if(!prim.isLine && distance(bary, 1./3.xxx) > 1./3) discard;
    
    Pixel p;
    p.color = 0;
    p.depth = vert.posClip.z - 0.1;
    return p;
}
#endif