#pragma once

#include <array>
#include <memory>

// Device.h is also the common header for all D3D12 & WRL headers
#include <d3dx12/d3dx12.h>
#include <dxgi1_6.h>
#include <dxgidebug.h>
#include <wrl/client.h>

// List of annoying defines in Windows.h
#undef min
#undef max
#undef CreateWindow
#undef CreateFile
#undef GetMessage
#undef RGB
#undef Yield

// Helper for ComPtr
using Microsoft::WRL::ComPtr;

// Helpers for D3D12 methods
void ThrowIfFailed(HRESULT hr);

class Device {
public:
    static constexpr std::uint32_t BufferedFramesCount = 3;

    Device(bool forceWarpAdapter, bool enableDebugLayer, bool enableGpuValidationLayer);

    void WaitForDevice();

    ID3D12GraphicsCommandList10* GetNextFrameCommandList();
    std::uint32_t                GetFrameIndex();
    void                         ExecuteCurrentFrameCommandList();

    IDXGIFactory4*      GetDXGIFactory() const;
    ID3D12Device9*      GetDevice() const;
    ID3D12CommandQueue* GetCommandQueue() const;

    bool               IsSoftwareAdapter() const;
    bool               HasWorkGraphSupport() const;
    const std::string& GetAdapterDescription() const;

    D3D12_WORK_GRAPHS_TIER GetSupportedWorkGraphsTier() const;

    bool HasDebugLayer() const;

private:
    void                   CreateDXGIFactory(bool enableDebugLayer, bool enableGpuValidationLayer);
    ComPtr<ID3D12Device9>  CreateDevice(IDXGIAdapter1* adapter, bool forceHardware, bool forceWorkGraphs) const;
    D3D12_WORK_GRAPHS_TIER GetSupportedWorkGraphsTier(ID3D12Device9* device) const;
    void                   CreateDeviceResources();

    void RegisterDebugMessageCallback();

    ComPtr<IDXGIFactory6> dxgiFactory_;

    bool        softwareAdapter_    = false;
    bool        workGraphsSupport_  = false;
    std::string adapterDescription_ = "Unknown Adapter";

    ComPtr<ID3D12Device9>      device_;
    ComPtr<ID3D12CommandQueue> commandQueue_;

    struct FrameContext {
        ComPtr<ID3D12CommandAllocator>      commandAllocator;
        ComPtr<ID3D12GraphicsCommandList10> commandList;
        std::uint64_t                       waitFenceValue = 0;
    };

    std::array<FrameContext, BufferedFramesCount> frameContexts_;
    std::uint32_t                                 frameIndex_;

    ComPtr<ID3D12Fence> fence_;
    HANDLE              fenceEvent_;
    std::uint64_t       signaledFenceValue_ = 0;

    bool hasDebugLayer_;
};