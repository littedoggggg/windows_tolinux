#pragma once
#include <hlm.h>
#include <ostream>

struct HybridCamera {
    bool isShooterMode       = false;
    bool updateCullingCamera = true;

    float4x4 world2cam;
    float4x4 cam2clip;
    float4x4 clip2pixel;
    float4x4 world2clip;
    float4x4 world2pixel;
    float4x4 cullingWorld2cam;
    float4x4 cullingWorld2pixel;
    float4x4 cullingWorld2clip;
    float3   camWorld;

    float radius = 5;
    float yaw    = 0;
    float pitch  = 0;
    float3 pos;    
    float lastMouseX = 0, lastMouseY = 0;

    float pixelsPerWorldAtUnitDepth;

    HybridCamera() = default;
    void ForceCullingCamera(float3 pos, float yaw, float pitch);
    void ProcessInput(int width, int height);
};