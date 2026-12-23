#pragma once

#include <span>

#include "Device.h"
#include "ShaderCompiler.h"

class WorkGraph {
  public:
    WorkGraph(const Device*                        device,
              ShaderCompiler*                      shaderCompiler,
              ID3D12RootSignature*                 rootSignature,
              DXGI_SAMPLE_DESC                     renderTargetSampleDesc,
              const std::string&                   shaderFile,
              const D3D12_CULL_MODE                meshNodeCullMode,
              const ShaderCompiler::ShaderDefines& defines);

    void DispatchGrid(ID3D12GraphicsCommandList10* commandList, unsigned x, unsigned y, unsigned z);
    bool ContainsMeshNodes() const;

    size_t GetBackingMemorySize() const;

  private:
    bool containsMeshNodes_ = false;

    size_t backingMemorySize_;

    ComPtr<ID3D12StateObject> stateObject_;
    ComPtr<ID3D12Resource>    backingMemory_;
    D3D12_SET_PROGRAM_DESC    programDesc_ = {};
    std::uint32_t             entryPointIndex_;
};