//#define FORCE_RECURSE

#include "common.hlsl"

float GetWireframeWeight(in float3 baryWeights, in float w = 0.25)
{
    float3 deltas = w * fwidth(baryWeights);
    baryWeights = smoothstep(deltas, 2 * deltas, baryWeights);
    return min(baryWeights.x, min(baryWeights.y, baryWeights.z));
}

float Specular(
    float3 normal,
    float3 toLightDir,
    float3 toViewDir,
    float shininess
){
    return pow(saturate(dot(reflect(-toLightDir, normal), toViewDir)), shininess);
}

float OrenNayarDiffuse(float3 N, float3 L, float3 V, float roughness)
{
    float NdotL = saturate(dot(N, L));
    float NdotV = saturate(dot(N, V));

    float sigma2 = roughness * roughness;
    float A = 1.0 - (sigma2 / (2.0 * (sigma2 + 0.33)));
    float B = 0.45 * sigma2 / (sigma2 + 0.09);

    float3 Lperp = normalize(L - N * NdotL);
    float3 Vperp = normalize(V - N * NdotV);
    float gamma = max(0, dot(Lperp, Vperp));

    float alpha = max(NdotL, NdotV);
    float beta  = min(NdotL, NdotV);

    return saturate(NdotL * (A + B * gamma * beta / alpha));
}

float OrenNayarLight(float3 N, float3 L, float3 V, float roughness)
{
    return OrenNayarDiffuse(N, L, V, roughness) + 0.2 * Specular(N, L, V, 128);
}

float hexEdge(in float2 p){
    const float2 s = float2(1, 1.7320508);
    
    float4 hC = floor(float4(p, p - float2(.5, 1))/s.xyxy) + .5;

    float4 h = float4(p - hC.xy*s, p - (hC.zw + .5)*s);
    
    float2 v = dot(h.xy, h.xy) < dot(h.zw, h.zw) ? h.xy : h.zw;

    p = abs(v);
    float ret = max(dot(p, s*.5), p.x);
    
    return 1.-smoothstep(0., .02, ret - .5 + .04);
}
   
float4 PixelShader(Vertex vertex, float3 bary : SV_Barycentrics) : SV_TARGET
{      
#if PROFILING
    InterlockedAdd(profilerBuffer[0].numPixels, 1);
#endif

    #if 1
    float3 normalWorld = bicubicBezierNormal(patches[vertex.patchId].positions, vertex.uv);
    #else
    float3 posWorld = bicubicBezier(patches[vertex.patchId].positions, vertex.uv);
    float3 normalWorld = normalize(cross(ddy(posWorld), ddx(posWorld)));    
    #endif
            
    float3 toViewDir = normalize(vertex.posWorld - frameConst.camWorld.xyz);
    
    float3 albedo = clamp(patches[vertex.patchId].color, 0.18, .95);

    if(frameConst.texture){        
        //albedo *= 0.7 + 0.3 * ((int(vertex.uv.x * 32) & 1) ^ (int(vertex.uv.y * 32) & 1));        
        albedo = lerp(float3(0.35,0.35,1), albedo, hexEdge((vertex.uv) * 8));
    }
    float3 color = 0.2 * albedo;

    
    color += albedo * OrenNayarLight(normalWorld, normalize(float3(0,0.25,0)), toViewDir, 0.5);

    color += albedo * OrenNayarLight(normalWorld, normalize(float3(+0.965,0.15,0.25800)), toViewDir, 0.5);
    color += albedo * OrenNayarLight(normalWorld, normalize(float3(-0.258,-0.15,-0.965)), toViewDir, 0.5);
    color += albedo * OrenNayarLight(normalWorld, normalize(float3(-0.707,-0.15,+0.707)), toViewDir, 0.5);    
        
    #if CHECK_WATERTIGHTNESS
    float3 a = GetAttributeAtVertex( vertex.posWorld, 0);
    float3 b = GetAttributeAtVertex( vertex.posWorld, 1);
    float3 c = GetAttributeAtVertex( vertex.posWorld, 2);
    
    float3 ca = (asuint(a) & 0b11) / 3.;
    float3 cb = (asuint(b) & 0b11) / 3.;
    float3 cc = (asuint(c) & 0b11) / 3.;
    color = ca * bary.x + cb * bary.y + cc * bary.z;
    #endif
        
    if(frameConst.showBorders){
        float2 d = abs(vertex.uv - 0.5);
        float edge = 0.4925, aa = 0.002;
        float2 mask = smoothstep(edge, edge + aa, d);
        color = lerp(color, 0.25 * color, max(mask.x, mask.y));
    }
    if (frameConst.showWireFrame == 1){
        color *= GetWireframeWeight(bary, 0.75);
    }else if (frameConst.showWireFrame == 2){
        float2 deltas = 1 * fwidth(bary.zy);
        float2 b = smoothstep(deltas, 2 * deltas, bary.zy);
        color *= min(b.x,b.y);
    }
    
    
    
    return float4(color, 0);
}
