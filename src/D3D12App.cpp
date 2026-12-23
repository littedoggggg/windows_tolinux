#include "D3D12App.h"
#include <backends/imgui_impl_dx12.h>
#include <backends/imgui_impl_win32.h>
#include <fstream>
#include <iostream>

#include <XPUshared.h>

D3D12App::D3D12App(bool forceWarpAdapter)
    : window_(L"", 1920 * 2, 1080 * 2),
#ifdef NDEBUG
      device_(forceWarpAdapter, false, false),
#else
      device_(forceWarpAdapter, true, true),
#endif
      descriptorHeap_(&device_),
      swapchain_(&device_, &window_),
      shaderCompiler_(&device_),
      profiler_(device_) {
    descriptorHeap_.AddUAV<ProfilerStats>(profiler_.GetBuffer(), 1);
}

void D3D12App::ReadbackScreenshot(std::string path, ID3D12Resource* colorResource) {
    ID3D12GraphicsCommandList10* commandList = device_.GetNextFrameCommandList();

    D3D12_RESOURCE_DESC srcDesc = colorResource->GetDesc();

    UINT64                             totalBytes = 0;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint;
    UINT                               numRows;
    UINT64                             rowSizeInBytes;
    device_.GetDevice()->GetCopyableFootprints(&srcDesc, 0, 1, 0, &footprint, &numRows, &rowSizeInBytes, &totalBytes);

    CD3DX12_HEAP_PROPERTIES heapProps(D3D12_HEAP_TYPE_READBACK);
    CD3DX12_RESOURCE_DESC   bufferDesc = CD3DX12_RESOURCE_DESC::Buffer(totalBytes);

    ComPtr<ID3D12Resource> readbackBuffer;
    device_.GetDevice()->CreateCommittedResource(&heapProps,
                                                 D3D12_HEAP_FLAG_NONE,
                                                 &bufferDesc,
                                                 D3D12_RESOURCE_STATE_COPY_DEST,
                                                 nullptr,
                                                 IID_PPV_ARGS(&readbackBuffer));

    TransitionBarrier(commandList, colorResource, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_SOURCE);

    D3D12_TEXTURE_COPY_LOCATION src = {};
    src.pResource                   = colorResource;
    src.Type                        = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;

    D3D12_TEXTURE_COPY_LOCATION dst = {};
    dst.pResource                   = readbackBuffer.Get();
    dst.Type                        = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint             = footprint;

    commandList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);

    TransitionBarrier(commandList, colorResource, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PRESENT);

    device_.ExecuteCurrentFrameCommandList();
    device_.WaitForDevice();

    void*         mappedData = nullptr;
    CD3DX12_RANGE readRange(0, totalBytes);
    readbackBuffer->Map(0, &readRange, &mappedData);

    std::ofstream file(path, std::ios::binary);
    file << "P6\n" << swapchain_.GetWidth() << " " << swapchain_.GetHeight() << "\n255\n";

    uint8_t* srcData = reinterpret_cast<uint8_t*>(mappedData);

    for(UINT y = 0; y < numRows; ++y) {
        uint8_t* row = srcData + y * footprint.Footprint.RowPitch;

        for(UINT x = 0; x < swapchain_.GetWidth(); ++x) {
            file.write(reinterpret_cast<char*>(row + x * 4), 3); // RGB only
        }
    }
    readbackBuffer->Unmap(0, nullptr);
}

void D3D12App::TryRecreatePipelines() {
    device_.WaitForDevice();
    try {
        OnCreatePipelines();
        compilationError_.clear();
    } catch(const std::exception& e) {
        compilationError_ = e.what();
        std::cerr << e.what() << '\n';
    }
}
void D3D12App::OnCreatePipelines() {}
void D3D12App::OnHandleInput() {}
void D3D12App::OnDraw(ID3D12GraphicsCommandList10*, const Swapchain::RenderTarget&) {}
void D3D12App::OnDrawUI() {}

double D3D12App::GetTimeSinceStart() const {
    auto now = Clock::now();

    std::chrono::duration<double> elapsed = now - startTime_;
    return elapsed.count();
}

int D3D12App::operator()() {
    for(size_t frameNum = 0; window_.HandleEvents(); ++frameNum) {
        if(wantExit_) break;
        if((window_.GetWidth() != swapchain_.GetWidth()) || (window_.GetHeight() != swapchain_.GetHeight())) {
            if(window_.GetWidth() && window_.GetHeight()) {
                device_.WaitForDevice();
                swapchain_.Resize(window_.GetWidth(), window_.GetHeight());
            }
        }

        if(shaderCompiler_.CheckShaderSourceFiles()) {
            std::cout << "Changes to shader source files detected. Recompiling work graph...\n";
            TryRecreatePipelines();
        }

        ID3D12GraphicsCommandList10* commandList  = device_.GetNextFrameCommandList();
        const auto                   renderTarget = swapchain_.GetNextRenderTarget();

        swapchain_.BeginImguiFrame();
        OnHandleInput();

        TransitionBarrier(commandList, renderTarget.colorResource.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);

        D3D12_VIEWPORT viewport{0.f, 0.f, float(swapchain_.GetWidth()), float(swapchain_.GetHeight()), 0.f, 1.f};
        D3D12_RECT     scissor{0, 0, (LONG)swapchain_.GetWidth(), (LONG)swapchain_.GetHeight()};

        commandList->RSSetViewports(1, &viewport);
        commandList->RSSetScissorRects(1, &scissor);

        profiler_.BeginFrame(commandList);
        OnDraw(commandList, renderTarget);
        profiler_.EndFrame(commandList);

        if(screenshotPath_.empty()) {
            OnDrawUI();
        }

        swapchain_.EndImguiFrame(commandList);

        TransitionBarrier(commandList, renderTarget.colorResource.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);

        device_.ExecuteCurrentFrameCommandList();
        swapchain_.Present(vsync_);

        if(!screenshotPath_.empty()) {
            ReadbackScreenshot(screenshotPath_, renderTarget.colorResource.Get());
            screenshotPath_.clear();
        }
    }

    device_.WaitForDevice();    
    return 0;
}
