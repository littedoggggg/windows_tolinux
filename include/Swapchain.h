#pragma once

#include <Device.h>
#include <Window.h>

class Swapchain final {
  public:
    static constexpr std::uint32_t BackbufferCount   = 3;
    static constexpr auto          ColorTargetFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
    static constexpr auto          DepthTargetFormat = DXGI_FORMAT_D32_FLOAT;

    struct RenderTarget {
        ComPtr<ID3D12Resource>      colorResource;
        D3D12_CPU_DESCRIPTOR_HANDLE colorDescriptorHandle;
        ComPtr<ID3D12Resource>      depthResource;
        D3D12_CPU_DESCRIPTOR_HANDLE depthDescriptorHandle;
    };

    Swapchain(const Device* device, const Window* window);

    ~Swapchain();

    RenderTarget GetNextRenderTarget();
    void         BeginImguiFrame();
    void         EndImguiFrame(ID3D12GraphicsCommandList10*);
    void         Present(bool vsync = true);

    void Resize(std::uint32_t width, std::uint32_t height);

    std::uint32_t GetWidth() const;
    std::uint32_t GetHeight() const;

  private:
    void PrepareRenderTargets();

    std::uint32_t width_;
    std::uint32_t height_;

    const Device* device_;

    ComPtr<IDXGISwapChain3> swapchain_;
    HANDLE                  swapchainWaitableObject_;

    struct FrameResources {
        ComPtr<ID3D12Resource>      resource;
        D3D12_CPU_DESCRIPTOR_HANDLE descriptorHandle;
    };

    ComPtr<ID3D12DescriptorHeap>                rtvDescriptorHeap_;
    std::array<FrameResources, BackbufferCount> colorTargets_;

    ComPtr<ID3D12DescriptorHeap> dsvDescriptorHeap_;
    ComPtr<ID3D12Resource>       depthResource_;
    D3D12_CPU_DESCRIPTOR_HANDLE  depthDescriptorHandle_;

    ComPtr<ID3D12DescriptorHeap> uiDescriptorHeap_; // I am fully aware that this doesnt fit the Swapchain...
};