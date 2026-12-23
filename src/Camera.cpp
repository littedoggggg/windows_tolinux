#include <Camera.h>
#include <algorithm>
#include <cmath>
#include <imgui.h>

#include <numbers>

#define HLM_IMPLEMENTATION
#include <hlm.h>

void HybridCamera::ForceCullingCamera(float3 pos, float yaw, float pitch) {
    float4x4 rotation  = mul(rotateX(pitch), rotateY(yaw));
    cullingWorld2cam   = mul(rotation, translate(pos));
    cullingWorld2clip  = mul(cam2clip, cullingWorld2cam);
    cullingWorld2pixel = mul(clip2pixel, cullingWorld2clip);
    if(updateCullingCamera) {
        world2cam   = cullingWorld2cam;
        world2clip  = cullingWorld2clip;
        world2pixel = cullingWorld2pixel;
    }
}

void HybridCamera::ProcessInput(int width, int height) {
    const auto& io      = ImGui::GetIO();
    float       dMouseX = std::clamp(ImGui::GetMousePos().x - lastMouseX, -100.f, 100.f);
    float       dMouseY = std::clamp(ImGui::GetMousePos().y - lastMouseY, -100.f, 100.f);

    float4x4 rotation = mul(rotateX(pitch), rotateY(yaw));

    if(ImGui::IsKeyPressed(ImGuiKey_Tab)) updateCullingCamera = !updateCullingCamera;

    const bool turntableInput = ImGui::IsMouseDown(ImGuiMouseButton_Middle);
    const bool shooterInput   = ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsKeyDown(ImGuiKey_W) || ImGui::IsKeyDown(ImGuiKey_A) ||
                              ImGui::IsKeyDown(ImGuiKey_S) || ImGui::IsKeyDown(ImGuiKey_D) || ImGui::IsKeyDown(ImGuiKey_Space);

    if(isShooterMode && turntableInput) {
        isShooterMode = false;
        float3 d      = float3(rotation.rows[2]);
        radius        = std::max(dot(-pos, d) / dot(d, d), 0.5f);
        pos += float3(radius) * d;
    } else if(!isShooterMode && shooterInput) {
        isShooterMode = true;
        pos -= float3(radius) * float3(rotation.rows[2]);
        radius = 1;
    }

    if(isShooterMode) {
        radius = std::max(0.0001f, radius + radius * io.MouseWheel * 0.25f);

        if(ImGui::IsKeyDown(ImGuiKey_W)) pos += float3(rotation.rows[2]) * radius * io.DeltaTime;
        if(ImGui::IsKeyDown(ImGuiKey_S)) pos -= float3(rotation.rows[2]) * radius * io.DeltaTime;

        if(ImGui::IsKeyDown(ImGuiKey_A)) pos += float3(rotation.rows[0]) * radius * io.DeltaTime;
        if(ImGui::IsKeyDown(ImGuiKey_D)) pos -= float3(rotation.rows[0]) * radius * io.DeltaTime;

        if(ImGui::IsKeyDown(ImGuiKey_Space)) pos -= float3(rotation.rows[1]) * radius * io.DeltaTime;
        if(ImGui::IsKeyDown(ImGuiKey_LeftShift)) pos += float3(rotation.rows[1]) * radius * io.DeltaTime;

        if(ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            if(pitch >= (0.5 * std::numbers::pi) && pitch < (1.5 * std::numbers::pi)) {
                yaw -= dMouseX * 0.005f;
            } else {
                yaw += dMouseX * 0.005f;
            }
            pitch += dMouseY * 0.005f;
        }

        world2cam = mul(rotation, translate(pos));

        float4x4 cam2world = mul(translate(-pos), transpose(rotation));
        camWorld           = float3(cam2world.rows[0].w, cam2world.rows[1].w, cam2world.rows[2].w);
    } else {
        radius -= radius * io.MouseWheel * 0.05f;
        if(ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
            if(ImGui::IsKeyDown(ImGuiKey_LeftShift)) {
                pos.x += rotation.rows[0].x * dMouseX * radius * 0.0006f;
                pos.y += rotation.rows[0].y * dMouseX * radius * 0.0006f;
                pos.z += rotation.rows[0].z * dMouseX * radius * 0.0006f;

                pos.x -= rotation.rows[1].x * dMouseY * radius * 0.0006f;
                pos.y -= rotation.rows[1].y * dMouseY * radius * 0.0006f;
                pos.z -= rotation.rows[1].z * dMouseY * radius * 0.0006f;
            } else {
                if(pitch >= (0.5f * std::numbers::pi) && pitch < (1.5f * std::numbers::pi)) {
                    yaw -= dMouseX * 0.005f;
                } else {
                    yaw += dMouseX * 0.005f;
                }
                pitch += dMouseY * 0.005f;
            }
        }
        world2cam = mul(translate(0, 0, -radius), mul(rotation, translate(pos)));

        float4x4 cam2world = mul(translate(-pos), mul(transpose(rotation), translate(0, 0, radius)));
        camWorld           = {cam2world.rows[0].w, cam2world.rows[1].w, cam2world.rows[2].w};
    }
    pitch = fmod(pitch + 2 * std::numbers::pi, 2 * std::numbers::pi);

    float fovX = 90.0f * std::numbers::pi / 180.0f;

    float zfar  = 50;
    float znear = 0.01;

    float aspect = width / float(height);
    float scale  = 1.0f / tan(fovX * 0.5f);

    cam2clip           = id();
    cam2clip.rows[0].x = scale;
    cam2clip.rows[1].y = scale * aspect;
    cam2clip.rows[2].z = -zfar / (zfar - znear);
    cam2clip.rows[2].w = -znear * zfar / (zfar - znear);
    cam2clip.rows[3].z = -1;
    cam2clip.rows[3].w = 0;

    pixelsPerWorldAtUnitDepth = scale * (width * 0.5f);

    float4x4 a = {1, 0, 0, 1, 0, -1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float4x4 b = {0.5, 0, 0, 0, 0, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1};
    float4x4 c = {static_cast<float>(width), 0, 0, 0, 0, static_cast<float>(height) * 0.5f, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    clip2pixel = mul(c, mul(b, a));

    world2clip  = mul(cam2clip, world2cam);
    world2pixel = mul(clip2pixel, world2clip);

    if(updateCullingCamera) {
        cullingWorld2cam   = world2cam;
        cullingWorld2clip  = world2clip;
        cullingWorld2pixel = world2pixel;
    }

    lastMouseX = ImGui::GetMousePos().x;
    lastMouseY = ImGui::GetMousePos().y;
}
