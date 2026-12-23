#pragma once
#include <DescriptorHeap.h>
#include <Device.h>
#include <ShaderCompiler.h>
#include <Swapchain.h>
#include <Timer.h>
#include <Window.h>
#include <chrono>
#include <string>

class ID3D12GraphicsCommandList10;

class D3D12App {
  protected:
    Window         window_;
    Device         device_;
    DescriptorHeap descriptorHeap_;
    Swapchain      swapchain_;
    ShaderCompiler shaderCompiler_;
    std::string    compilationError_;
    Profiler       profiler_;
    std::string    screenshotPath_;

    bool vsync_;
    bool wantExit_ = false;

    void TryRecreatePipelines();
    
    void ReadbackScreenshot(std::string path, ID3D12Resource* colorResource);

  private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point startTime_;

  public:
    D3D12App(bool forceWarpAdapter);

    virtual void OnCreatePipelines();
    virtual void OnHandleInput();
    virtual void OnDraw(ID3D12GraphicsCommandList10* commandList, const Swapchain::RenderTarget& renderTarget);
    virtual void OnDrawUI();

    double GetTimeSinceStart() const;

    int operator()();
};
