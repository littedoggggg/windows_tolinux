#include <DescriptorHeap.h>

void TransitionBarrier(ID3D12GraphicsCommandList10* commandList,
                       ID3D12Resource*              resource,
                       D3D12_RESOURCE_STATES        before,
                       D3D12_RESOURCE_STATES        after) {
    auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(resource, before, after);
    commandList->ResourceBarrier(1, &barrier);
}

void UAVBarrier(ID3D12GraphicsCommandList10* commandList, ID3D12Resource* resource) {
    auto barrier = CD3DX12_RESOURCE_BARRIER::UAV(resource);
    commandList->ResourceBarrier(1, &barrier);
}

DescriptorHeap::DescriptorHeap(Device* device): device_(device) {
    D3D12_DESCRIPTOR_HEAP_DESC desc = {};
    desc.NumDescriptors             = SIZE;
    desc.Type                       = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    desc.Flags                      = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;

    ThrowIfFailed(device_->GetDevice()->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&heap_)));
}

DescriptorHeap::DescriptorHandlePair DescriptorHeap::NextHandle() {
    if(nextHandle_ >= SIZE) throw std::runtime_error("Heap too small");

    UINT inc = device_->GetDevice()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    DescriptorHandlePair h;
    h.cpu = heap_->GetCPUDescriptorHandleForHeapStart();
    h.gpu = heap_->GetGPUDescriptorHandleForHeapStart();

    h.cpu.ptr += nextHandle_ * inc;
    h.gpu.ptr += nextHandle_ * inc;
    ++nextHandle_;

    return h;
}

D3D12_GPU_DESCRIPTOR_HANDLE
DescriptorHeap::GetGPUHandleSRV(ID3D12Resource* buffer) {
    if(handles_.contains(buffer) && handles_.at(buffer).srv) return handles_.at(buffer).srv->gpu;

    throw std::runtime_error("handle does not exist");
}

D3D12_GPU_DESCRIPTOR_HANDLE
DescriptorHeap::GetGPUHandleUAV(ID3D12Resource* buffer) {
    if(handles_.contains(buffer) && handles_.at(buffer).uav) return handles_.at(buffer).uav->gpu;

    throw std::runtime_error("handle does not exist");
}

ID3D12DescriptorHeap** DescriptorHeap::GetAddressOf() { return heap_.GetAddressOf(); }

ID3D12DescriptorHeap* DescriptorHeap::Get() { return heap_.Get(); }
