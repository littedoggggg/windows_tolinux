#include <Camera.h>
#include <D3D12App.h>
#include <WorkGraph.h>
#include <XPUshared.h>
#include <chrono>
#include <dxcapi.h>
#include <fstream>
#include <imgui.h>
#include <iostream>
#include <locale>

using Microsoft::WRL::ComPtr;

struct App: public D3D12App {
    ComPtr<ID3D12Resource> constantBuffers_[Swapchain::BackbufferCount];
    size_t                 numPatches_;
    HybridCamera           camera_;

    ComPtr<ID3D12Resource> patchBuffer_;
    ComPtr<ID3D12Resource> finalMinus2Buffer_;
    ComPtr<ID3D12Resource> finalMinus1Buffer_;
    ComPtr<ID3D12Resource> finalBuffer_;
    ComPtr<ID3D12Resource> argumentBuffer_;

    ComPtr<ID3D12RootSignature> rootSignature_;

    ComPtr<ID3D12PipelineState> drawTessellationPS_;
    ComPtr<ID3D12PipelineState> PrepareDispatchPS_;
    ComPtr<ID3D12PipelineState> subdivideCS_;
    ComPtr<ID3D12PipelineState> firstSubdivideCS_;
    ComPtr<ID3D12PipelineState> msPipelineState_;
    std::unique_ptr<WorkGraph>  workGraph_;

    ComPtr<ID3D12CommandSignature> subdivideIndirectSignature_;
    ComPtr<ID3D12CommandSignature> drawIndirectSignature_;

    PerFrameConstants constants_ = {0};

    bool flyCullingCam_ = false;

    int screenshotPhase_ = -1;

    ShaderCompiler::ShaderDefines pipelineDefines_ = {{"WATERTIGHT", "1"},
                                                      {"SLITHER_TRIANGLES", "1"},
                                                      {"PATCH_FRUSTUM_CULLING", "1"},
                                                      {"BACK_QUAD_CULLING", "1"},
                                                      {"DYNAMIC_GRID", "1"},
                                                      {"BUNDLE_FACTOR", "16"},
                                                      {"PROFILING", "0"},
                                                      {"FORCE_RECURSE", "0"},
                                                      {"EPSILON", "1"},
                                                      {"LAMBDA", "0.5"}};

    bool enableWarp_ = false;

    enum class RenderMode : size_t { Tessellation = 0, ExecuteIndirect = 1, WorkGraphs = 2, All = 3, Count };

    static constexpr std::array<std::string_view, static_cast<size_t>(RenderMode::Count)> modes = {"Tessellation",
                                                                                                   "ExecuteIndirect",
                                                                                                   "WorkGraphs",
                                                                                                   "All"};

    RenderMode currentMode_ = RenderMode::Tessellation;

    std::array<bool, static_cast<size_t>(RenderMode::Count)> isRenderModeSupported_;

    bool IsRenderModeSupported(const RenderMode mode) const { return isRenderModeSupported_[static_cast<size_t>(mode)]; }

    void InitIsModeSupported() {
        if(device_.IsSoftwareAdapter()) {
            std::cout << "Your device is the warp adapter (sofware rasterization). There, we support tessellation. Our work graphs' and execute "
                         "indirect variant use mesh shader which use wave intrinsics assuming 32 or 64 wide and warp does not support that.\n"
                      << std::endl;
            isRenderModeSupported_[static_cast<size_t>(RenderMode::Tessellation)]    = true;
            isRenderModeSupported_[static_cast<size_t>(RenderMode::ExecuteIndirect)] = true;
            isRenderModeSupported_[static_cast<size_t>(RenderMode::WorkGraphs)]      = true;
        } else if(device_.HasWorkGraphSupport()) {
            isRenderModeSupported_[static_cast<size_t>(RenderMode::Tessellation)]    = true;
            isRenderModeSupported_[static_cast<size_t>(RenderMode::ExecuteIndirect)] = true;
            isRenderModeSupported_[static_cast<size_t>(RenderMode::WorkGraphs)]      = true;
        } else {
            std::cout << "Your adapter does not support work graphs with mesh nodes, so only tessellation and execute indirect are supported."
                      << std::endl;
            isRenderModeSupported_[static_cast<size_t>(RenderMode::Tessellation)]    = true;
            isRenderModeSupported_[static_cast<size_t>(RenderMode::ExecuteIndirect)] = true;
            isRenderModeSupported_[static_cast<size_t>(RenderMode::WorkGraphs)]      = false;
        }
    }

    size_t eiBufferSize;

    App(const std::string& inputPath, bool forceWarpAdapter, std::string benchmarkPath, ShaderCompiler::ShaderDefines pipelineDefines)
        : D3D12App(forceWarpAdapter),
          pipelineDefines_(pipelineDefines) {
        InitIsModeSupported();

        SetCamera(0);

        // constant buffer
        {
            CD3DX12_HEAP_PROPERTIES heapProps(D3D12_HEAP_TYPE_UPLOAD);
            CD3DX12_RESOURCE_DESC   bufDesc = CD3DX12_RESOURCE_DESC::Buffer(sizeof(PerFrameConstants));

            for(size_t i = 0; i != Swapchain::BackbufferCount; ++i) {
                ThrowIfFailed(device_.GetDevice()->CreateCommittedResource(&heapProps,
                                                                           D3D12_HEAP_FLAG_NONE,
                                                                           &bufDesc,
                                                                           D3D12_RESOURCE_STATE_GENERIC_READ,
                                                                           nullptr,
                                                                           IID_PPV_ARGS(&constantBuffers_[i])));
            }
        }
        // patch data
        {
            std::vector<float3> patchData;

            for(std::string path: {
                    inputPath,
                    //std::string("converted_path.obj")
                }) {
                std::ifstream file(path);
                if(!file.is_open()) {
                    std::cerr << "Could not open file! " << inputPath << "\n";
                    std::exit(1);
                }

                std::string line = "";
                float3      currentControlPoint;
                while(std::getline(file, line)) {
                    if(!line.starts_with("v ")) continue;
                    std::stringstream ss(line.substr(2));
                    float3&           vertex = patchData.emplace_back();
                    ss >> vertex.x >> vertex.y >> vertex.z;
                }
            }
            numPatches_ = patchData.size() / 17;

            patchBuffer_ = CreateBuffer<Patch>(numPatches_, device_);
            InitializeBuffer(patchBuffer_, device_, std::span(patchData));

            descriptorHeap_.AddSRV<Patch>(patchBuffer_.Get(), numPatches_);
        }
        // scratch buffers
        {
            argumentBuffer_ = CreateBuffer<DispatchArguments>(1,
                                                              device_,
                                                              D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
                                                              D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT);

            descriptorHeap_.AddUAV<DispatchArguments>(argumentBuffer_.Get(), 1);

            //size_t BUFFER_SIZE_LIMIT = 128ll << 20; // 128 MiB TODO

            size_t maxFinalMinus2Quads = numPatches_ << (2 * (MAX_EI_DEPTH - 2));
            size_t maxFinalMinus1Quads = numPatches_ << (2 * (MAX_EI_DEPTH - 1));
            size_t maxFinalQuads       = numPatches_ << (2 * (MAX_EI_DEPTH - 0));

            eiBufferSize = (maxFinalQuads + maxFinalMinus1Quads + maxFinalMinus2Quads) * sizeof(Quad);

            std::cout << "Total EI Buffer size: " << eiBufferSize / (1e9) << "GB\n";

            finalMinus2Buffer_ = CreateBuffer<Quad>(1 + maxFinalMinus2Quads, device_, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
            finalMinus1Buffer_ = CreateBuffer<Quad>(1 + maxFinalMinus1Quads, device_, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
            finalBuffer_       = CreateBuffer<Quad>(1 + maxFinalQuads, device_, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);

            descriptorHeap_.AddSRV<Quad>(finalMinus2Buffer_.Get(), 1 + maxFinalMinus2Quads);
            descriptorHeap_.AddUAV<Quad>(finalMinus2Buffer_.Get(), 1 + maxFinalMinus2Quads);

            descriptorHeap_.AddSRV<Quad>(finalMinus1Buffer_.Get(), 1 + maxFinalMinus1Quads);
            descriptorHeap_.AddUAV<Quad>(finalMinus1Buffer_.Get(), 1 + maxFinalMinus1Quads);

            descriptorHeap_.AddSRV<Quad>(finalBuffer_.Get(), 1 + maxFinalQuads);
            descriptorHeap_.AddUAV<Quad>(finalBuffer_.Get(), 1 + maxFinalQuads);

            constants_.maxQuads = maxFinalQuads;
        }
        // root signature
        {
            std::vector<CD3DX12_ROOT_PARAMETER> rootParams;

            // CBVs
            rootParams.emplace_back().InitAsConstantBufferView(0, 0, D3D12_SHADER_VISIBILITY_ALL);

            CD3DX12_DESCRIPTOR_RANGE t0, t1, t2;

            t0.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);
            rootParams.emplace_back().InitAsDescriptorTable(1, &t0);
            t1.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1);
            rootParams.emplace_back().InitAsDescriptorTable(1, &t1);
            t2.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 2);
            rootParams.emplace_back().InitAsDescriptorTable(1, &t2);

            CD3DX12_DESCRIPTOR_RANGE u0, u1, u2;

            u0.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0);
            rootParams.emplace_back().InitAsDescriptorTable(1, &u0);
            u1.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 1);
            rootParams.emplace_back().InitAsDescriptorTable(1, &u1);
            u2.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 2);
            rootParams.emplace_back().InitAsDescriptorTable(1, &u2);

            rootParams.emplace_back().InitAsConstants(1, 1);

            CD3DX12_DESCRIPTOR_RANGE u0_1;
            u0_1.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0, 1);
            rootParams.emplace_back().InitAsDescriptorTable(1, &u0_1);

            CD3DX12_ROOT_SIGNATURE_DESC rootSigDesc;
            rootSigDesc.Init(rootParams.size(), rootParams.data(), 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE);

            ComPtr<ID3DBlob> signature, error;
            HRESULT          result = D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &error);
            if(FAILED(result) && error) {
                const char* msg = static_cast<const char*>(error->GetBufferPointer());
                std::cerr << "Root signature error: " << msg << std::endl;
            }
            ThrowIfFailed(device_.GetDevice()->CreateRootSignature(0,
                                                                   signature->GetBufferPointer(),
                                                                   signature->GetBufferSize(),
                                                                   IID_PPV_ARGS(&rootSignature_)));
        }

        try {
            OnCreatePipelines();
        } catch(const std::exception& e) {
            std::cerr << e.what();
            std::exit(1);
        }

        if(!benchmarkPath.empty()) {
            OnBenchmark(benchmarkPath);
        }
    }
    void OnCreatePipelines() override {
        const D3D12_CULL_MODE cullMode = D3D12_CULL_MODE_BACK;

        ComPtr<IDxcBlob> psBlob = shaderCompiler_.CompileShaderRetry("shader/PixelShader.hlsl", L"ps_6_8", L"PixelShader", pipelineDefines_).first;

        if(IsRenderModeSupported(RenderMode::Tessellation)) {
            ComPtr<IDxcBlob> vsBlob = shaderCompiler_
                                          .CompileShaderRetry("shader/Tessellation.hlsl", L"vs_6_8", L"TessellationVertexShader", pipelineDefines_)
                                          .first;
            ComPtr<IDxcBlob> hsBlob = shaderCompiler_
                                          .CompileShaderRetry("shader/Tessellation.hlsl", L"hs_6_8", L"TessellationHullShader", pipelineDefines_)
                                          .first;
            ComPtr<IDxcBlob> dsBlob = shaderCompiler_
                                          .CompileShaderRetry("shader/Tessellation.hlsl", L"ds_6_8", L"TessellationDomainShader", pipelineDefines_)
                                          .first;

            D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
            psoDesc.pRootSignature                     = rootSignature_.Get();
            psoDesc.VS                                 = {vsBlob->GetBufferPointer(), vsBlob->GetBufferSize()};
            psoDesc.HS                                 = {hsBlob->GetBufferPointer(), hsBlob->GetBufferSize()};
            psoDesc.DS                                 = {dsBlob->GetBufferPointer(), dsBlob->GetBufferSize()};
            psoDesc.PS                                 = {psBlob->GetBufferPointer(), psBlob->GetBufferSize()};

            psoDesc.BlendState               = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
            psoDesc.SampleMask               = UINT_MAX;
            psoDesc.RasterizerState          = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
            psoDesc.RasterizerState.CullMode = cullMode;
            psoDesc.DepthStencilState        = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);

            psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_PATCH;
            psoDesc.NumRenderTargets      = 1;
            psoDesc.RTVFormats[0]         = Swapchain::ColorTargetFormat;
            psoDesc.DSVFormat             = Swapchain::DepthTargetFormat;
            psoDesc.SampleDesc.Count      = 1;

            // No input assembler
            psoDesc.InputLayout = {nullptr, 0};
            ThrowIfFailed(device_.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&drawTessellationPS_)));
        }

        if(IsRenderModeSupported(RenderMode::ExecuteIndirect)) {
            {
                ComPtr<IDxcBlob> csBlob = shaderCompiler_
                                              .CompileShaderRetry("shader/ExecuteIndirect.hlsl", L"cs_6_8", L"PrepareDispatchCS", pipelineDefines_)
                                              .first;

                D3D12_COMPUTE_PIPELINE_STATE_DESC psoDesc = {};
                psoDesc.pRootSignature                    = rootSignature_.Get();
                psoDesc.CS                                = {csBlob->GetBufferPointer(), csBlob->GetBufferSize()};

                ThrowIfFailed(device_.GetDevice()->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(&PrepareDispatchPS_)));
            }
            {
                ComPtr<IDxcBlob> csBlob = shaderCompiler_
                                              .CompileShaderRetry("shader/ExecuteIndirect.hlsl", L"cs_6_8", L"FirstSubdivideCS", pipelineDefines_)
                                              .first;

                D3D12_COMPUTE_PIPELINE_STATE_DESC psoDesc = {};
                psoDesc.pRootSignature                    = rootSignature_.Get();
                psoDesc.CS                                = {csBlob->GetBufferPointer(), csBlob->GetBufferSize()};

                ThrowIfFailed(device_.GetDevice()->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(&firstSubdivideCS_)));
            }
            {
                ComPtr<IDxcBlob>
                    csBlob = shaderCompiler_.CompileShaderRetry("shader/ExecuteIndirect.hlsl", L"cs_6_8", L"SubdivideCS", pipelineDefines_).first;

                D3D12_COMPUTE_PIPELINE_STATE_DESC psoDesc = {};
                psoDesc.pRootSignature                    = rootSignature_.Get();
                psoDesc.CS                                = {csBlob->GetBufferPointer(), csBlob->GetBufferSize()};

                ThrowIfFailed(device_.GetDevice()->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(&subdivideCS_)));
            }
            {
                D3D12_FEATURE_DATA_SHADER_MODEL shaderModelData = {};
                shaderModelData.HighestShaderModel              = D3D_SHADER_MODEL_6_9;
                ThrowIfFailed(device_.GetDevice()->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &shaderModelData, sizeof(shaderModelData)));
                std::string  highestShaderModelParsed             = std::format("ms_{}_{}",
                                                                   shaderModelData.HighestShaderModel / 16,
                                                                   shaderModelData.HighestShaderModel % 16);
                std::wstring highestShaderModelParsedAsWideString = std::wstring(highestShaderModelParsed.begin(), highestShaderModelParsed.end());
                if(shaderModelData.HighestShaderModel < D3D_SHADER_MODEL_6_9)
                    isRenderModeSupported_[static_cast<size_t>(RenderMode::WorkGraphs)] = false;
                ComPtr<IDxcBlob> msBlob = shaderCompiler_
                                              .CompileShaderRetry("shader/ExecuteIndirect.hlsl",
                                                                  highestShaderModelParsedAsWideString.c_str(),
                                                                  L"MeshShader",
                                                                  pipelineDefines_)
                                              .first;

                D3DX12_MESH_SHADER_PIPELINE_STATE_DESC psoDesc = {};
                psoDesc.pRootSignature                         = rootSignature_.Get();
                psoDesc.MS                                     = {msBlob->GetBufferPointer(), msBlob->GetBufferSize()};
                psoDesc.PS                                     = {psBlob->GetBufferPointer(), psBlob->GetBufferSize()};
                psoDesc.BlendState                             = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
                psoDesc.SampleMask                             = UINT_MAX;
                psoDesc.RasterizerState                        = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
                psoDesc.RasterizerState.FrontCounterClockwise  = true;
                psoDesc.RasterizerState.CullMode               = cullMode;
                psoDesc.DepthStencilState                      = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
                psoDesc.PrimitiveTopologyType                  = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
                psoDesc.NumRenderTargets                       = 1;
                psoDesc.RTVFormats[0]                          = Swapchain::ColorTargetFormat;
                psoDesc.DSVFormat                              = Swapchain::DepthTargetFormat;
                psoDesc.SampleDesc.Count                       = 1;

                CD3DX12_PIPELINE_MESH_STATE_STREAM psoStream = CD3DX12_PIPELINE_MESH_STATE_STREAM(psoDesc);
                D3D12_PIPELINE_STATE_STREAM_DESC   streamDesc;
                streamDesc.pPipelineStateSubobjectStream = &psoStream;
                streamDesc.SizeInBytes                   = sizeof(psoStream);

                ThrowIfFailed(device_.GetDevice()->CreatePipelineState(&streamDesc, IID_PPV_ARGS(&msPipelineState_)));
            }
            {
                D3D12_INDIRECT_ARGUMENT_DESC arg{};
                arg.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH;

                D3D12_COMMAND_SIGNATURE_DESC desc{};
                desc.pArgumentDescs   = &arg;
                desc.NumArgumentDescs = 1;
                desc.ByteStride       = sizeof(D3D12_DISPATCH_ARGUMENTS);

                device_.GetDevice()->CreateCommandSignature(&desc, nullptr, IID_PPV_ARGS(&subdivideIndirectSignature_));
            }
            {
                D3D12_INDIRECT_ARGUMENT_DESC arg{};
                arg.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH_MESH;

                D3D12_COMMAND_SIGNATURE_DESC desc{};
                desc.pArgumentDescs   = &arg;
                desc.NumArgumentDescs = 1;
                desc.ByteStride       = sizeof(D3D12_DISPATCH_MESH_ARGUMENTS);

                device_.GetDevice()->CreateCommandSignature(&desc, nullptr, IID_PPV_ARGS(&drawIndirectSignature_));
            }
        }

        if(IsRenderModeSupported(RenderMode::WorkGraphs)) {
            workGraph_ = std::make_unique<WorkGraph>(&device_,
                                                     &shaderCompiler_,
                                                     rootSignature_.Get(),
                                                     DXGI_SAMPLE_DESC{1, 0},
                                                     "shader/WorkGraph.hlsl",
                                                     cullMode,
                                                     pipelineDefines_);
        }
    }

    void SetCamera(int idx) {
        switch(idx) {
        case 0:
            camera_.isShooterMode = true;
            camera_.pos           = {2.21822309f, -1.44369733f, -1.72433484f};
            camera_.yaw           = -5.26500273;
            camera_.pitch         = 0.175000027;
            return;

        case 1:
            camera_.isShooterMode = 1;
            camera_.radius        = 0.200992;
            camera_.pos           = float3(0.553961, -1.02326, -0.501994);
            camera_.yaw           = -3.96;
            camera_.pitch         = 0.290001;
            break;

        case 2:
            camera_.isShooterMode = 1;
            camera_.radius        = 0.0209689;
            camera_.pos           = float3(0.196319, -1.00085, -1.70768);
            camera_.yaw           = -6.11002;
            camera_.pitch         = 6.05318;
            return;

        case 3:
            camera_.isShooterMode = 1;
            camera_.radius        = 0.185493;
            camera_.pos           = float3(-1.27653, -3.06862, -0.0374336);
            camera_.yaw           = -8.57502;
            camera_.pitch         = 0.770001;
            return;

        case 4:
            camera_.isShooterMode = 1;
            camera_.radius        = 0.489415;
            camera_.pos           = float3(0.497068, -1.54455, -1.56507);
            camera_.yaw           = -7.77;
            camera_.pitch         = 0.345001;
            return;
        case 5:
            camera_.isShooterMode = 1;
            camera_.radius        = 0.00204682;
            camera_.pos           = float3(-0.881292, -1.93695, -1.16935);
            camera_.yaw           = -10.9951;
            camera_.pitch         = 0.210003;
            return;
        case 6:
            camera_.isShooterMode = 1;
            camera_.radius        = 0.0143451;
            camera_.pos           = float3(-1.52869, -2.30342, -0.395139);
            camera_.yaw           = -8.28501;
            camera_.pitch         = 0.405001;
            return;
        case 7:
            camera_.isShooterMode = 1;
            camera_.radius        = 0.00522385;
            camera_.pos           = float3(-0.35, -0.35, -20.35);
            camera_.yaw           = 0;
            camera_.pitch         = 1.015;
            return;
        case 8:
            camera_.isShooterMode = 1;
            camera_.radius        = 0.0350682;
            camera_.pos           = float3(-0.6, -0.33, -20.1);
            camera_.yaw           = 0;
            camera_.pitch         = 3.14159265 * 0.5;

        default: std::cerr << "Camera index " << idx << " does not exist\n";
        }
    }

    void OnHandleInput() override {
        const ImGuiIO& io = ImGui::GetIO();
        if((!io.WantCaptureMouse && !io.WantCaptureKeyboard) || flyCullingCam_) {
            camera_.ProcessInput(window_.GetWidth(), window_.GetHeight());
        }

        if(ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            wantExit_ = true;
        }
        if(ImGui::IsKeyPressed(ImGuiKey_1)) {
            if(!IsRenderModeSupported(RenderMode::Tessellation)) {
                std::cerr << modes[static_cast<size_t>(RenderMode::Tessellation)] << " not supported.\n";
            } else {
                currentMode_ = RenderMode::Tessellation;
            }
        }
        if(ImGui::IsKeyPressed(ImGuiKey_2)) {
            if(!IsRenderModeSupported(RenderMode::ExecuteIndirect)) {
                std::cerr << modes[static_cast<size_t>(RenderMode::ExecuteIndirect)] << " not supported.\n";
            } else {
                currentMode_ = RenderMode::ExecuteIndirect;
            }
        }
        if(ImGui::IsKeyPressed(ImGuiKey_3)) {
            if(!IsRenderModeSupported(RenderMode::WorkGraphs)) {
                std::cerr << modes[static_cast<size_t>(RenderMode::WorkGraphs)] << " not supported.\n";
            } else {
                currentMode_ = RenderMode::WorkGraphs;
            }
        }
        if(ImGui::IsKeyPressed(ImGuiKey_4)) {
            currentMode_ = RenderMode::All;
        }
        if(ImGui::IsKeyPressed(ImGuiKey_Z)) constants_.showWireFrame = (constants_.showWireFrame + 1) % 3;
        if(ImGui::IsKeyPressed(ImGuiKey_C)) {
            pipelineDefines_["DRAW_CAGE"] = (pipelineDefines_["DRAW_CAGE"] == "0") ? "1" : "0";
            TryRecreatePipelines();
        }
        if(ImGui::IsKeyPressed(ImGuiKey_Keypad1)) SetCamera(0);
        if(ImGui::IsKeyPressed(ImGuiKey_Keypad2)) SetCamera(1);
        if(ImGui::IsKeyPressed(ImGuiKey_Keypad3)) SetCamera(2);
        if(ImGui::IsKeyPressed(ImGuiKey_Keypad4)) SetCamera(3);
        if(ImGui::IsKeyPressed(ImGuiKey_Keypad5)) SetCamera(4);
        if(ImGui::IsKeyPressed(ImGuiKey_Keypad6)) SetCamera(5);
        if(ImGui::IsKeyPressed(ImGuiKey_Keypad7)) SetCamera(6);
        if(ImGui::IsKeyPressed(ImGuiKey_Keypad8)) SetCamera(7);
        if(ImGui::IsKeyPressed(ImGuiKey_Keypad9)) SetCamera(8);

        if(ImGui::IsKeyPressed(ImGuiKey_B)) constants_.showBorders = !constants_.showBorders;
        if(ImGui::IsKeyPressed(ImGuiKey_T)) constants_.texture = !constants_.texture;
        if(ImGui::IsKeyPressed(ImGuiKey_V)) vsync_ = !vsync_;
        if(ImGui::IsKeyPressed(ImGuiKey_L)) {
            std::cout << "camera_.isShooterMode = " << camera_.isShooterMode << "; ";
            std::cout << "camera_.radius = " << camera_.radius << "; ";
            std::cout << "camera_.pos = float3(" << camera_.pos.x << ',' << camera_.pos.y << ',' << camera_.pos.z << "); ";
            std::cout << "camera_.yaw = " << camera_.yaw << "; ";
            std::cout << "camera_.pitch = " << camera_.pitch << "; ";
            std::cout << std::endl;
        }
        if(ImGui::IsKeyPressed(ImGuiKey_P)) {
            auto oldLevel = profiler_.GetLevel();
            profiler_.NextLevel();
            std::cout << profiler_.GetLevel() << '\n';
            if(profiler_.GetLevel() == 3) {
                pipelineDefines_["PROFILING"] = "1";
                TryRecreatePipelines();
            } else if(oldLevel == 3) {
                pipelineDefines_["PROFILING"] = "0";
                TryRecreatePipelines();
            }
        }
        if(ImGui::IsKeyPressed(ImGuiKey_F5)) {
            std::ostringstream oss;
            auto               now = std::chrono::system_clock::now();
            auto               tt  = std::chrono::system_clock::to_time_t(now);
            auto               tm  = *std::gmtime(&tt);
            oss << "screenshots/screenshot_" << modes[static_cast<size_t>(currentMode_)] << "-" << std::put_time(&tm, "%Y-%m-%d_%H-%M-%S")
                << ".ppm";
            screenshotPath_ = (oss.str());
        }
        if(ImGui::IsKeyPressed(ImGuiKey_F6)) {
            screenshotPhase_ = 0;
        }

        if(screenshotPhase_ >= 0) {
            switch(screenshotPhase_) {
            case 0:
                currentMode_    = RenderMode::Tessellation;
                screenshotPath_ = ("screenshots/Tessellation.ppm");
                break;
            case 1:
                currentMode_    = RenderMode::ExecuteIndirect;
                screenshotPath_ = ("screenshots/ExecuteIndirect.ppm");
                break;
            case 2:
                currentMode_    = RenderMode::WorkGraphs;
                screenshotPath_ = ("screenshots/WorkGraphs.ppm");
                break;
            case 3:
                currentMode_                      = RenderMode::Tessellation;
                pipelineDefines_["FORCE_RECURSE"] = "1";
                TryRecreatePipelines();
                screenshotPath_ = ("screenshots/Truth.ppm");
                break;
            default:
                std::system("start /B py flip.py screenshots/Truth.ppm screenshots/Tessellation.ppm");
                std::system("start /B py flip.py screenshots/Truth.ppm screenshots/ExecuteIndirect.ppm");
                std::system("start /B py flip.py screenshots/Truth.ppm screenshots/WorkGraphs.ppm");
                screenshotPhase_                  = -2;
                pipelineDefines_["FORCE_RECURSE"] = "0";
                TryRecreatePipelines();
            }
            ++screenshotPhase_;
        }

        if(ImGui::IsKeyPressed(ImGuiKey_F)) flyCullingCam_ = !flyCullingCam_;
        if(flyCullingCam_) {
            double time = 0.25 * GetTimeSinceStart();

            float3 pos   = GetFlyPos(time);
            float3 d     = GetFlyPos(time - 0.1) - pos;
            float  lenXZ = std::sqrt(d.x * d.x + d.z * d.z);
            float  yaw   = std::atan2(d.x, -d.z);
            float  pitch = -std::atan2(d.y, lenXZ);

            camera_.ForceCullingCamera(pos, yaw, pitch);
        }
    }

    void OnDraw(ID3D12GraphicsCommandList10* commandList, const Swapchain::RenderTarget& renderTarget) override {
        constants_.world2clip                = camera_.world2clip;
        constants_.world2cam                 = camera_.world2cam;
        constants_.cullingWorld2cam          = camera_.cullingWorld2cam;
        constants_.cullingWorld2pixel        = camera_.cullingWorld2pixel;
        constants_.cullingWorld2clip         = camera_.cullingWorld2clip;
        constants_.pixelsPerWorldAtUnitDepth = camera_.pixelsPerWorldAtUnitDepth;
        constants_.camWorld                  = {camera_.camWorld.x, camera_.camWorld.y, camera_.camWorld.z, 1};

        constants_.renderSize = uint2{window_.GetWidth(), window_.GetHeight()};

        float clearColor[4] = {1.f, 1.f, 1.f, 1.f};
        commandList->ClearRenderTargetView(renderTarget.colorDescriptorHandle, clearColor, 0, nullptr);
        commandList->ClearDepthStencilView(renderTarget.depthDescriptorHandle, D3D12_CLEAR_FLAG_DEPTH, 1.f, 0, 0, nullptr);
        commandList->OMSetRenderTargets(1, &renderTarget.colorDescriptorHandle, false, &renderTarget.depthDescriptorHandle);

        profiler_.Step(commandList, "patches");
        { // OnRender
            ComPtr<ID3D12Resource>& contantBuffer = constantBuffers_[device_.GetFrameIndex()];
            void*                   mapped        = nullptr;
            CD3DX12_RANGE           readRange(0, 0);
            contantBuffer->Map(0, &readRange, &mapped);
            memcpy(mapped, &constants_, sizeof(PerFrameConstants));
            contantBuffer->Unmap(0, nullptr);

            commandList->SetGraphicsRootSignature(rootSignature_.Get());
            commandList->SetComputeRootSignature(rootSignature_.Get());
            commandList->SetDescriptorHeaps(1, descriptorHeap_.GetAddressOf());

            commandList->SetGraphicsRootConstantBufferView(0, contantBuffer->GetGPUVirtualAddress());
            commandList->SetComputeRootConstantBufferView(0, contantBuffer->GetGPUVirtualAddress());

            commandList->SetGraphicsRootDescriptorTable(1, descriptorHeap_.GetGPUHandleSRV(patchBuffer_.Get()));
            commandList->SetComputeRootDescriptorTable(1, descriptorHeap_.GetGPUHandleSRV(patchBuffer_.Get()));

            commandList->SetGraphicsRootDescriptorTable(8, descriptorHeap_.GetGPUHandleUAV(profiler_.GetBuffer()));
            commandList->SetComputeRootDescriptorTable(8, descriptorHeap_.GetGPUHandleUAV(profiler_.GetBuffer()));

            switch(currentMode_) {
            case RenderMode::Tessellation: DrawUsingTessellation(commandList); break;
            case RenderMode::ExecuteIndirect: DrawUsingExecuteIndirect(commandList); break;
            case RenderMode::WorkGraphs: DrawUsingWorkGraphs(commandList); break;
            case RenderMode::All: {
                DrawUsingTessellation(commandList);
                commandList->ClearDepthStencilView(renderTarget.depthDescriptorHandle, D3D12_CLEAR_FLAG_DEPTH, 1.f, 0, 0, nullptr);
                UAVBarrier(commandList, nullptr);
                DrawUsingExecuteIndirect(commandList);
                commandList->ClearDepthStencilView(renderTarget.depthDescriptorHandle, D3D12_CLEAR_FLAG_DEPTH, 1.f, 0, 0, nullptr);
                UAVBarrier(commandList, nullptr);
                DrawUsingWorkGraphs(commandList);
            }
            }
        }
    }

    void PrepareExecuteIndirectDispatch(ID3D12GraphicsCommandList10* commandList,
                                        bool                         resetOutputCounter,
                                        bool                         setDispatchSizeSubdivide,
                                        bool                         setDispatchSizeDraw) {
        uint arguments = 0;
        arguments |= static_cast<uint>(resetOutputCounter) << 0;
        arguments |= static_cast<uint>(setDispatchSizeSubdivide) << 1;
        arguments |= static_cast<uint>(setDispatchSizeDraw) << 2;

        if((setDispatchSizeSubdivide || setDispatchSizeDraw)) {
            TransitionBarrier(commandList, argumentBuffer_.Get(), D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        }

        commandList->SetPipelineState(PrepareDispatchPS_.Get());
        commandList->SetComputeRoot32BitConstant(7, arguments, 0);
        commandList->Dispatch(1, 1, 1);

        if(setDispatchSizeSubdivide || setDispatchSizeDraw) {
            TransitionBarrier(commandList, argumentBuffer_.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT);
        }
    }

    void DrawUsingExecuteIndirect(ID3D12GraphicsCommandList10* commandList) {
        if(!IsRenderModeSupported(RenderMode::ExecuteIndirect)) {
            std::cerr << modes[static_cast<size_t>(RenderMode::ExecuteIndirect)] << " not supported.\n";
            return;
        }

        UINT numPatchesWorstCase = numPatches_;

        auto* from = finalMinus2Buffer_.Get();
        auto* to   = finalMinus1Buffer_.Get();
        if(MAX_EI_DEPTH & 1) std::swap(from, to);

        // Preparation
        {
            commandList->SetComputeRootDescriptorTable(6, descriptorHeap_.GetGPUHandleUAV(argumentBuffer_.Get()));
            commandList->SetComputeRootDescriptorTable(5, descriptorHeap_.GetGPUHandleUAV(finalBuffer_.Get()));

            // reset final output buffer counter
            commandList->SetComputeRootDescriptorTable(4, descriptorHeap_.GetGPUHandleUAV(finalBuffer_.Get()));
            PrepareExecuteIndirectDispatch(commandList, true, false, false);

            UAVBarrier(commandList, finalBuffer_.Get());
        }
        // --- Subidive to DEPTH 1 ---
        {
            commandList->SetComputeRootDescriptorTable(4, descriptorHeap_.GetGPUHandleUAV(to));
            PrepareExecuteIndirectDispatch(commandList, true, false, false);

            UAVBarrier(commandList, to);

            commandList->SetPipelineState(firstSubdivideCS_.Get());
            commandList->Dispatch((numPatches_ + 255) / 256, 1, 1);

            numPatchesWorstCase *= 4;

            TransitionBarrier(commandList, to, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        }

        std::swap(from, to);

        // --- Subidive to DEPTH 2 ... (MAX_DEPTH - 1) ---
        for(int i = 0; i < (MAX_EI_DEPTH - 2); ++i) {
            commandList->SetComputeRootDescriptorTable(2, descriptorHeap_.GetGPUHandleSRV(from));
            commandList->SetComputeRootDescriptorTable(4, descriptorHeap_.GetGPUHandleUAV(to));
            PrepareExecuteIndirectDispatch(commandList, true, true, false);

            UAVBarrier(commandList, to);

            commandList->SetPipelineState(subdivideCS_.Get());
            commandList->ExecuteIndirect(subdivideIndirectSignature_.Get(), 1, argumentBuffer_.Get(), 0, nullptr, 0);
            numPatchesWorstCase *= 4;

            TransitionBarrier(commandList, from, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            TransitionBarrier(commandList, to, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);

            std::swap(from, to);
        }

        // Iteration to depth MAX_DEPTH
        commandList->SetComputeRootDescriptorTable(2, descriptorHeap_.GetGPUHandleSRV(from));
        commandList->SetComputeRootDescriptorTable(4, descriptorHeap_.GetGPUHandleUAV(finalBuffer_.Get()));
        PrepareExecuteIndirectDispatch(commandList, false, true, false);

        commandList->SetPipelineState(subdivideCS_.Get());
        commandList->ExecuteIndirect(subdivideIndirectSignature_.Get(), 1, argumentBuffer_.Get(), 0, nullptr, 0);
        numPatchesWorstCase *= 4;

        TransitionBarrier(commandList, from, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        TransitionBarrier(commandList, finalBuffer_.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);

        commandList->SetComputeRootDescriptorTable(3, descriptorHeap_.GetGPUHandleSRV(finalBuffer_.Get()));
        PrepareExecuteIndirectDispatch(commandList, false, false, true);

        commandList->SetGraphicsRootDescriptorTable(3, descriptorHeap_.GetGPUHandleSRV(finalBuffer_.Get()));
        commandList->SetPipelineState(msPipelineState_.Get());
        commandList->ExecuteIndirect(drawIndirectSignature_.Get(), 1, argumentBuffer_.Get(), 0, nullptr, 0);

        TransitionBarrier(commandList, finalBuffer_.Get(), D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    }
    void DrawUsingTessellation(ID3D12GraphicsCommandList10* commandList) {
        if(!IsRenderModeSupported(RenderMode::Tessellation)) {
            std::cerr << modes[static_cast<size_t>(RenderMode::Tessellation)] << " not supported.\n";
            return;
        }
        commandList->SetPipelineState(drawTessellationPS_.Get());
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_1_CONTROL_POINT_PATCHLIST);
        commandList->DrawInstanced(numPatches_, 1, 0, 0);
    }

    void DrawUsingWorkGraphs(ID3D12GraphicsCommandList10* commandList) {
        if(!IsRenderModeSupported(RenderMode::WorkGraphs)) {
            std::cerr << modes[static_cast<size_t>(RenderMode::WorkGraphs)] << " not supported.\n";
            return;
        }
        workGraph_->DispatchGrid(commandList, (numPatches_ + 31) / 32, 1, 1);
    }

    void OnDrawUI() override {
        const ImGuiIO&     io = ImGui::GetIO();
        std::wstringstream wss;
        wss << L"WorkGraphBezierSubidv - Mode: " << ConvertStringToWString(modes[static_cast<size_t>(currentMode_)]) << L" | frame2frame: ";
        wss << std::setw(7) << (io.DeltaTime * 1000.f) << L"ms (";
        wss << std::setw(6) << (1.f / io.DeltaTime) << L"fps)";
        SetWindowText(window_.GetHandle(), wss.str().c_str());

        if(!compilationError_.empty()) {
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(5, 5));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

            ImGui::SetNextWindowPos(ImVec2(0, swapchain_.GetHeight()), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
            ImGui::SetNextWindowBgAlpha(0.0f);

            ImGui::Begin("##bl_text",
                         nullptr,
                         ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_AlwaysAutoResize);

            ImGui::TextColored({.75, 0, 0, 1}, compilationError_.c_str());

            ImGui::End();
            ImGui::PopStyleVar(2);
        }

        const auto formatNumber = [](double v) -> std::string {
            std::string  ret;
            std::int64_t integral = std::floor(v);
            double       decimal  = v - integral;
            if(decimal != 0. && integral < 1000) {
                ret = "." + std::format("{:03}", uint(decimal * 1000.));
            }
            while(integral > 1000) {
                ret = std::format("'{:03}{}", integral % 1000, ret);
                integral /= 1000;
            }
            ret = std::format("{}{}", integral, ret);
            return ret;
        };

        if(profiler_.GetLevel() > 0 && ImGui::Begin("Profiler", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            auto profilerData = profiler_.GetLastSummary();

            ImGui::Text("Level: %d", profiler_.GetLevel());

            if(ImGui::BeginTable("StatsTable", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                // Set column alignments
                ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed);
                ImGui::TableSetupColumn("Value");
                ImGui::TableHeadersRow();

                if(profilerData.contains("tf2f")) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::Text("frame2frame:");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%s", formatNumber(profilerData["tf2f"].median).c_str());
                }

                if(profilerData.contains("qCP")) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::Text("T in Frustum:");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%s", formatNumber(profilerData["qCP"].median).c_str());
                }

                if(profilerData.contains("qCI")) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::Text("T query:");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%s", formatNumber(profilerData["qCI"].median).c_str());
                }

                if(profiler_.GetLevel() > 2) {
                    if(profilerData.contains("pnumTriangles")) {
                        double T = profilerData["pnumTriangles"].median;
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::Text("T atomic:");
                        ImGui::TableSetColumnIndex(1);
                        ImGui::Text("%s", formatNumber(T).c_str());
                        if(profilerData.contains("pnumWedges") && profilerData.contains("pwedgeRatio")) {
                            double W = profilerData["pnumWedges"].median;
                            ImGui::TableNextRow();
                            ImGui::TableSetColumnIndex(0);
                            ImGui::Text("Wedges atomic:");
                            ImGui::TableSetColumnIndex(1);
                            ImGui::Text("%s (%s%%)", formatNumber(W).c_str(), formatNumber(100. * profilerData["pwedgeRatio"].median).c_str());
                        }
                    }
                }

                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::Text("Patches:");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%s", formatNumber(numPatches_).c_str());

                if(profilerData.contains("qHSI")) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::Text("Patches HS:");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%s", formatNumber(profilerData["qHSI"].median).c_str());
                }

                if(profilerData.contains("pnumPatches")) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::Text("Patches atomic:");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%s", formatNumber(profilerData["pnumPatches"].median).c_str());
                }

                if(profilerData.contains("pminDepth") && profilerData.contains("pmaxDepth")) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::Text("Depth:");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%s - %s",
                                formatNumber(profilerData["pminDepth"].median).c_str(),
                                formatNumber(profilerData["pmaxDepth"].median).c_str());
                }
                ImGui::EndTable();
            }

            ImGui::End();
        }
    }
    float3 GetFlyPos(double time) {
        return float3(1, -1.4, -1) + float3(1.75, 0.52, 1.3) * float3(PerlinNoise2D(float2(time, 0.5)),
                                                                      PerlinNoise2D(float2(time, 1.5)),
                                                                      PerlinNoise2D(float2(time, 2.5)));
    }
    void OnBenchmark(std::string outputPath) {
        std::cout << swapchain_.GetWidth() << "x" << swapchain_.GetHeight() << '\n';

#if 0
        {
            std::ofstream file("path.obj");
            for(int i = 0; i < 2000; ++i) {
                auto pos = GetFlyPos(i * 0.01);
                file << "v " << pos.x << " " << pos.y << " " << pos.z << '\n';
            }
            for(int i = 1; i < 2000; ++i) {
                file << "l " << i << " " << i + 1 << '\n';
            }
        }
#endif

        camera_.isShooterMode = true;
        profiler_.ResizeQueue(2000);

        size_t bufferSizes[3];
        bufferSizes[0] = 0;
        bufferSizes[1] = eiBufferSize;
        bufferSizes[2] = workGraph_ ? workGraph_->GetBackingMemorySize() : 0;

        auto render = [&](int numFrames) {
            float3 prevPos = GetFlyPos(-0.01);
            for(int i = 0; i < numFrames; ++i) {
                camera_.pos   = GetFlyPos(i * 0.01);
                float3 d      = prevPos - camera_.pos;
                float  lenXZ  = std::sqrt(d.x * d.x + d.z * d.z);
                camera_.yaw   = std::atan2(d.x, -d.z);
                camera_.pitch = -std::atan2(d.y, lenXZ);
                prevPos       = camera_.pos;

                camera_.ProcessInput(window_.GetWidth(), window_.GetHeight());

                ID3D12GraphicsCommandList10* commandList  = device_.GetNextFrameCommandList();
                const auto                   renderTarget = swapchain_.GetNextRenderTarget();

                profiler_.BeginFrame(commandList);

                TransitionBarrier(commandList, renderTarget.colorResource.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);

                D3D12_VIEWPORT viewport{0.f, 0.f, float(swapchain_.GetWidth()), float(swapchain_.GetHeight()), 0.f, 1.f};
                D3D12_RECT     scissor{0, 0, (LONG)swapchain_.GetWidth(), (LONG)swapchain_.GetHeight()};

                commandList->RSSetViewports(1, &viewport);
                commandList->RSSetScissorRects(1, &scissor);

                OnDraw(commandList, renderTarget);

                profiler_.Step(commandList, "present");

                TransitionBarrier(commandList, renderTarget.colorResource.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);

                profiler_.EndFrame(commandList);

                device_.ExecuteCurrentFrameCommandList();
                swapchain_.Present(false);
            }
        };

        auto screenshot = [&](std::string path) {
            camera_.ProcessInput(window_.GetWidth(), window_.GetHeight());

            ID3D12GraphicsCommandList10* commandList  = device_.GetNextFrameCommandList();
            const auto                   renderTarget = swapchain_.GetNextRenderTarget();

            TransitionBarrier(commandList, renderTarget.colorResource.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);

            D3D12_VIEWPORT viewport{0.f, 0.f, float(swapchain_.GetWidth()), float(swapchain_.GetHeight()), 0.f, 1.f};
            D3D12_RECT     scissor{0, 0, (LONG)swapchain_.GetWidth(), (LONG)swapchain_.GetHeight()};

            commandList->RSSetViewports(1, &viewport);
            commandList->RSSetScissorRects(1, &scissor);

            OnDraw(commandList, renderTarget);

            TransitionBarrier(commandList, renderTarget.colorResource.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);

            device_.ExecuteCurrentFrameCommandList();
            swapchain_.Present(false);

            ReadbackScreenshot(path, renderTarget.colorResource.Get());
        };

        std::string outputNameBase;
        {
            std::ostringstream ss;
            ss << outputPath;
            if(!outputPath.ends_with("/") && !outputPath.ends_with("\\")) {
                ss << "/";
            }
            outputNameBase = ss.str();
        }

        std::ofstream json(outputNameBase + "/benchmark.json");
        json << "{\n \"adapter\" : \"" << device_.GetAdapterDescription() << "\"";

        for(size_t modeIterator = 0; modeIterator < static_cast<size_t>(RenderMode::Count) - 1; ++modeIterator) {
            currentMode_ = static_cast<RenderMode>(modeIterator);
            json << ",\n \"" << modes[modeIterator] << "\" : {\n";

            json << "  \"Backing Memory\" : " << bufferSizes[modeIterator];

            json << ",\n  \"Summary\" : {\n";

            profiler_.SetLevel(3);
            pipelineDefines_["PROFILING"] = "1";
            TryRecreatePipelines();
            render(2000);

            const auto values = profiler_.GetSummary();

            bool first = true;
            for(const auto& [step, v]: values) {
                if(!step.starts_with("p")) continue;

                if(!first) json << ",\n";
                first = false;

                json << "   \"" << step << "\" : {\n";
                json << "    \"min\" : " << v.min << ",\n";
                json << "    \"max\" : " << v.max << ",\n";
                json << "    \"mean\" : " << v.mean << ",\n";
                json << "    \"median\" : " << v.median << "\n";
                json << "   }";
            }

            profiler_.SetLevel(1);
            pipelineDefines_["PROFILING"] = "0";
            TryRecreatePipelines();

            // lets do it twice for warmup?
            render(2000);
            render(2000);

            const auto timings = profiler_.GetSummary();
            std::cout << modes[modeIterator] << ": " << timings.at("tf2f").median << '\n';

            for(const auto& [step, v]: timings) {
                json << ",\n";
                json << "   \"" << step << "\" : {\n";
                json << "    \"min\" : " << v.min << ",\n";
                json << "    \"max\" : " << v.max << ",\n";
                json << "    \"mean\" : " << v.mean << ",\n";
                json << "    \"median\" : " << v.median << ",\n";

                json << "    \"samples\" : [ ";
                first = true;
                for(const auto& frame: profiler_.GetQueue()) {
                    if(!first) json << ", ";
                    first = false;
                    json << frame.at(step);
                }
                json << " ]\n";

                json << "   }";
            }
            json << "\n  }";

            json << "\n }";
        }
        json << "\n}\n";

        for(int i = 0; i < 6; ++i) {
            SetCamera(i);
            camera_.ProcessInput(window_.GetWidth(), window_.GetHeight());

            for(size_t modeIterator = 0; modeIterator < static_cast<size_t>(RenderMode::Count) - 1; ++modeIterator) {
                currentMode_ = static_cast<RenderMode>(modeIterator);
                screenshot(std::format("{}/{}_{}.ppm", outputNameBase, i, modes[modeIterator]));
            }
            currentMode_                      = RenderMode::Tessellation;
            pipelineDefines_["FORCE_RECURSE"] = "1";
            TryRecreatePipelines();
            screenshot(std::format("{}/{}_Truth.ppm", outputNameBase, i));
            pipelineDefines_["FORCE_RECURSE"] = "0";
            TryRecreatePipelines();
        }

        std::exit(0);
    }
};

namespace {
void reportLiveObjects() {
    Microsoft::WRL::ComPtr<IDXGIDebug1> dxgiDebug;
    if(SUCCEEDED(DXGIGetDebugInterface1(0, IID_PPV_ARGS(&dxgiDebug)))) {
        dxgiDebug->ReportLiveObjects(DXGI_DEBUG_ALL,
                                     DXGI_DEBUG_RLO_FLAGS(DXGI_DEBUG_RLO_FLAGS(DXGI_DEBUG_RLO_SUMMARY | DXGI_DEBUG_RLO_IGNORE_INTERNAL)));
    }
}
} // namespace

int main(int argc, char* argv[]) {
    std::stringstream ss;
    ss << "Usage: ";
    ss << argv[0];
    ss << " <scene path>";
    ss << " [--warp]";
    ss << " [--benchmark <path>]";
    ss << " [--DEFINE <int>] ...\n";
    std::string usageString = ss.str();
    if(argc < 2) {
        std::cerr << usageString;
        throw std::runtime_error("invalid arguments");
    }

    const std::string             inputPath        = argv[1];
    bool                          forceWarpAdapter = false;
    std::string                   benchmarkPath    = {};
    ShaderCompiler::ShaderDefines pipelineDefines  = {{"WATERTIGHT", "1"},
                                                      {"SLITHER_TRIANGLES", "1"},
                                                      {"PATCH_FRUSTUM_CULLING", "1"},
                                                      {"BACK_QUAD_CULLING", "1"},
                                                      {"DYNAMIC_GRID", "1"},
                                                      {"BUNDLE_FACTOR", "16"},
                                                      {"PROFILING", "0"},
                                                      {"FORCE_RECURSE", "0"},
                                                      {"EPSILON", "1"},
                                                      {"LAMBDA", "0.5"}};

    for(int i = 2; i < argc; ++i) {
        std::string flag = argv[i];

        if(flag.rfind("--", 0) != 0) {
            std::cerr << usageString;
            throw std::runtime_error("invalid arguments");
        }

        if(flag == "--warp") {
            forceWarpAdapter = true;
        } else {
            if(i + 1 >= argc) {
                std::cerr << usageString;
                throw std::runtime_error("missing value for flag " + flag);
            }

            std::string value = argv[++i];

            if(flag == "--benchmark") {
                benchmarkPath = value;
            } else {
                std::cout << flag.substr(2) << " : " << value << '\n';
                pipelineDefines[flag.substr(2)] = value;
            }
        }
    }

    auto result = App(inputPath, forceWarpAdapter, benchmarkPath, pipelineDefines)();
    reportLiveObjects();
    return result;
}