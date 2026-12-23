#pragma once

#include <Device.h>
#include <optional>
#include <span>
#include <stdexcept>
#include <unordered_map>

void TransitionBarrier(ID3D12GraphicsCommandList10* commandList,
                       ID3D12Resource*              resource,
                       D3D12_RESOURCE_STATES        stateBefore,
                       D3D12_RESOURCE_STATES        stateAfter);

void UAVBarrier(ID3D12GraphicsCommandList10* commandList, ID3D12Resource* resource);

class DescriptorHeap {
  public:
    explicit DescriptorHeap(Device* device);

    template<typename T>
    void AddSRV(ID3D12Resource* buffer, size_t numElements);

    template<typename T>
    void AddUAV(ID3D12Resource* buffer, size_t numElements);

    D3D12_GPU_DESCRIPTOR_HANDLE GetGPUHandleSRV(ID3D12Resource* buffer);
    D3D12_GPU_DESCRIPTOR_HANDLE GetGPUHandleUAV(ID3D12Resource* buffer);

    ID3D12DescriptorHeap** GetAddressOf();
    ID3D12DescriptorHeap*  Get();

  private:
    struct DescriptorHandlePair {
        D3D12_CPU_DESCRIPTOR_HANDLE cpu;
        D3D12_GPU_DESCRIPTOR_HANDLE gpu;
    };

    struct DescriptorHandles {
        std::optional<DescriptorHandlePair> srv, uav;
    };

    DescriptorHandlePair NextHandle();

    static constexpr size_t SIZE = 32;

    size_t                                                 nextHandle_ = 0;
    ComPtr<ID3D12DescriptorHeap>                           heap_;
    Device*                                                device_;
    std::unordered_map<ID3D12Resource*, DescriptorHandles> handles_;
};

template<typename T>
ComPtr<ID3D12Resource> CreateBuffer(size_t                numElements,
                                    Device&               device,
                                    D3D12_RESOURCE_FLAGS  flags        = D3D12_RESOURCE_FLAG_NONE,
                                    D3D12_RESOURCE_STATES initialState = D3D12_RESOURCE_STATE_COMMON,
                                    D3D12_HEAP_TYPE       heapType     = D3D12_HEAP_TYPE_DEFAULT);

template<typename T>
void InitializeBuffer(ComPtr<ID3D12Resource> buffer, Device& device, const std::span<T> data);

/* ===== Template implementations ===== */

template<typename T>
void DescriptorHeap::AddSRV(ID3D12Resource* buffer, size_t numElements) {
    D3D12_SHADER_RESOURCE_VIEW_DESC desc = {};
    desc.Shader4ComponentMapping         = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    desc.ViewDimension                   = D3D12_SRV_DIMENSION_BUFFER;
    desc.Format                          = DXGI_FORMAT_UNKNOWN;
    desc.Buffer.NumElements              = numElements;
    desc.Buffer.StructureByteStride      = sizeof(T);

    auto handle = (handles_[buffer].srv = NextHandle()).value().cpu;
    device_->GetDevice()->CreateShaderResourceView(buffer, &desc, handle);
}

template<typename T>
void DescriptorHeap::AddUAV(ID3D12Resource* buffer, size_t numElements) {
    D3D12_UNORDERED_ACCESS_VIEW_DESC desc = {};
    desc.ViewDimension                    = D3D12_UAV_DIMENSION_BUFFER;
    desc.Format                           = DXGI_FORMAT_UNKNOWN;
    desc.Buffer.NumElements               = numElements;
    desc.Buffer.StructureByteStride       = sizeof(T);

    auto handle = (handles_[buffer].uav = NextHandle()).value().cpu;
    device_->GetDevice()->CreateUnorderedAccessView(buffer, nullptr, &desc, handle);
}

template<typename T>
ComPtr<ID3D12Resource>
    CreateBuffer(size_t numElements, Device& device, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES initialState, D3D12_HEAP_TYPE heapType) {
    static_assert(sizeof(T) % 4 == 0);

    ComPtr<ID3D12Resource> buffer;
    auto                   heapProps = CD3DX12_HEAP_PROPERTIES(heapType);
    auto                   desc      = CD3DX12_RESOURCE_DESC::Buffer(numElements * sizeof(T), flags);

    ThrowIfFailed(
        device.GetDevice()->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &desc, initialState, nullptr, IID_PPV_ARGS(&buffer)));

    return buffer;
}

template<typename T>
void InitializeBuffer(ComPtr<ID3D12Resource> buffer, Device& device, const std::span<T> data) {
    if(data.size_bytes() > buffer->GetDesc().Width) throw std::runtime_error("too large");

    ComPtr<ID3D12Resource> upload;

    auto heapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
    auto desc      = CD3DX12_RESOURCE_DESC::Buffer(data.size_bytes());

    ThrowIfFailed(
        device.GetDevice()
            ->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COPY_SOURCE, nullptr, IID_PPV_ARGS(&upload)));

    D3D12_RANGE r{0, 0};
    D3D12_RANGE w{0, data.size_bytes()};

    void* mapped;
    upload->Map(0, &r, &mapped);
    std::memcpy(mapped, data.data(), data.size_bytes());
    upload->Unmap(0, &w);

    auto* cmd = device.GetNextFrameCommandList();

    TransitionBarrier(cmd, buffer.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_DEST);

    cmd->CopyBufferRegion(buffer.Get(), 0, upload.Get(), 0, data.size_bytes());

    TransitionBarrier(cmd, buffer.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);

    device.ExecuteCurrentFrameCommandList();
    device.WaitForDevice();
}
