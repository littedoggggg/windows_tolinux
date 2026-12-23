#pragma once

#include <DescriptorHeap.h>
#include <Device.h>
#include <XPUshared.h>
#include <iostream>
#include <map>
#include <numeric>
#include <unordered_map>

class Profiler {
  public:
    static const size_t MAX_TIMER_STEPS    = 32;
    static const size_t DEFAULT_QUEUE_SIZE = 128;
    static const size_t MAX_PRINT_WIDTH    = 75;

    struct Statistics {
        double median;
        double mean;
        double min;
        double max;
    };

    using PerFrameMeasurenments = std::unordered_map<std::string, double>;
    using MultiFrameSummary     = std::unordered_map<std::string, Statistics>;

  private:
    size_t level_ = 1;

    Device& device_;

    size_t                   numFramesInQueue_ = 0;
    std::vector<std::string> stepNames_;

    std::vector<PerFrameMeasurenments> frameMeasurenmentsQueue_;

    ComPtr<ID3D12QueryHeap> timerHeaps_[Device::BufferedFramesCount];
    ComPtr<ID3D12Resource>  timerReadbackBuffers_[Device::BufferedFramesCount];

    ComPtr<ID3D12QueryHeap> pipeStatsHeaps_[Device::BufferedFramesCount];
    ComPtr<ID3D12Resource>  pipeStatsBuffers_[Device::BufferedFramesCount];

    ComPtr<ID3D12Resource> profilerBuffer_;
    ComPtr<ID3D12Resource> profilerResetBuffer_;
    ComPtr<ID3D12Resource> profilerReadbackBuffers_[Device::BufferedFramesCount];

    MultiFrameSummary lastSummary_;

  public:
    Profiler(Device& device): device_(device), frameMeasurenmentsQueue_(DEFAULT_QUEUE_SIZE) {
        {
            D3D12_QUERY_HEAP_DESC desc = {};
            desc.Type                  = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
            desc.Count                 = MAX_TIMER_STEPS;

            for(int i = 0; i < Device::BufferedFramesCount; ++i) {
                ThrowIfFailed(device_.GetDevice()->CreateQueryHeap(&desc, IID_PPV_ARGS(&timerHeaps_[i])));

                timerReadbackBuffers_[i] = CreateBuffer<uint64_t>(MAX_TIMER_STEPS,
                                                                  device,
                                                                  D3D12_RESOURCE_FLAG_NONE,
                                                                  D3D12_RESOURCE_STATE_COPY_DEST,
                                                                  D3D12_HEAP_TYPE_READBACK);
            }
        }
        if(device_.HasDebugLayer()) {
            D3D12_QUERY_HEAP_DESC desc = {};
            desc.Type                  = D3D12_QUERY_HEAP_TYPE_PIPELINE_STATISTICS1;
            desc.Count                 = 1;

            for(int i = 0; i < 3; ++i) {
                device_.GetDevice()->CreateQueryHeap(&desc, IID_PPV_ARGS(&pipeStatsHeaps_[i]));

                pipeStatsBuffers_[i] = CreateBuffer<D3D12_QUERY_DATA_PIPELINE_STATISTICS1>(1,
                                                                                           device_,
                                                                                           D3D12_RESOURCE_FLAG_NONE,
                                                                                           D3D12_RESOURCE_STATE_COPY_DEST,
                                                                                           D3D12_HEAP_TYPE_READBACK);
            }
        }
        {
            profilerBuffer_ = CreateBuffer<ProfilerStats>(1,
                                                          device_,
                                                          D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
                                                          D3D12_RESOURCE_STATE_UNORDERED_ACCESS);

            profilerResetBuffer_ = CreateBuffer<ProfilerStats>(1, device_);

            for(int i = 0; i < Device::BufferedFramesCount; ++i) {
                profilerReadbackBuffers_[i] = CreateBuffer<ProfilerStats>(1,
                                                                          device_,
                                                                          D3D12_RESOURCE_FLAG_NONE,
                                                                          D3D12_RESOURCE_STATE_COPY_DEST,
                                                                          D3D12_HEAP_TYPE_READBACK);
            }

            ProfilerStats stats = {};
            stats.minDepth      = std::numeric_limits<decltype(stats.minDepth)>::max();
            InitializeBuffer<ProfilerStats>(profilerBuffer_, device_, std::span(&stats, 1));
            InitializeBuffer<ProfilerStats>(profilerResetBuffer_, device_, std::span(&stats, 1));
        }
    }
    void BeginFrame(ID3D12GraphicsCommandList10* commandList) {
        if(numFramesInQueue_ == frameMeasurenmentsQueue_.size()) {
            lastSummary_      = GetSummary();
            numFramesInQueue_ = 0;
        }

        size_t frameIdx = device_.GetFrameIndex();

        frameMeasurenmentsQueue_[numFramesInQueue_].clear();
        if(level_ > 0) {
            if(stepNames_.size() > 2) {
                std::vector<uint64_t> values(stepNames_.size(), 0);

                uint64_t*   ptr = nullptr;
                D3D12_RANGE r{0, sizeof(uint64_t) * stepNames_.size()}, w{0, 0};
                timerReadbackBuffers_[frameIdx]->Map(0, &r, reinterpret_cast<void**>(&ptr));
                std::memcpy(values.data(), ptr, r.End);
                timerReadbackBuffers_[frameIdx]->Unmap(0, &w);

                uint64_t gpuFreqU;
                device_.GetCommandQueue()->GetTimestampFrequency(&gpuFreqU);
                double toMsFactor = 1000. / static_cast<double>(gpuFreqU);

                frameMeasurenmentsQueue_[numFramesInQueue_]["tf2f"] = (values.back() - values.front()) * toMsFactor;

                for(size_t i = 1; i != stepNames_.size(); ++i) {
                    frameMeasurenmentsQueue_[numFramesInQueue_]["t" + stepNames_[i - 1]] = (values[i] - values[i - 1]) * toMsFactor;
                }
            }

            stepNames_.clear();

            Step(commandList, "Prepare");
        }
        if(level_ > 1 && device_.HasDebugLayer()) {
            D3D12_QUERY_DATA_PIPELINE_STATISTICS1* ptr = nullptr;

            D3D12_RANGE r{0, sizeof(D3D12_QUERY_DATA_PIPELINE_STATISTICS1)}, w{0, 0};
            pipeStatsBuffers_[frameIdx]->Map(0, &r, reinterpret_cast<void**>(&ptr));

            frameMeasurenmentsQueue_[numFramesInQueue_]["qIAV"] = ptr->IAVertices;
            frameMeasurenmentsQueue_[numFramesInQueue_]["qIAP"] = ptr->IAPrimitives;
            frameMeasurenmentsQueue_[numFramesInQueue_]["qVSI"] = ptr->VSInvocations;
            frameMeasurenmentsQueue_[numFramesInQueue_]["qGSI"] = ptr->GSInvocations;
            frameMeasurenmentsQueue_[numFramesInQueue_]["qGSP"] = ptr->GSPrimitives;
            frameMeasurenmentsQueue_[numFramesInQueue_]["qCI"]  = ptr->CInvocations;
            frameMeasurenmentsQueue_[numFramesInQueue_]["qCP"]  = ptr->CPrimitives;
            frameMeasurenmentsQueue_[numFramesInQueue_]["qPSI"] = ptr->PSInvocations;
            frameMeasurenmentsQueue_[numFramesInQueue_]["qHSI"] = ptr->HSInvocations;
            frameMeasurenmentsQueue_[numFramesInQueue_]["qDSI"] = ptr->DSInvocations;
            frameMeasurenmentsQueue_[numFramesInQueue_]["qCSI"] = ptr->CSInvocations;
            frameMeasurenmentsQueue_[numFramesInQueue_]["qASI"] = ptr->ASInvocations;
            frameMeasurenmentsQueue_[numFramesInQueue_]["qMSI"] = ptr->MSInvocations;
            frameMeasurenmentsQueue_[numFramesInQueue_]["qMSP"] = ptr->MSPrimitives;

            pipeStatsBuffers_[frameIdx]->Unmap(0, &w);

            commandList->BeginQuery(pipeStatsHeaps_[frameIdx].Get(), D3D12_QUERY_TYPE_PIPELINE_STATISTICS1, 0);
        }
        if(level_ > 2) {
            ProfilerStats* ptr = nullptr;
            D3D12_RANGE    r{0, sizeof(ProfilerStats)}, w{0, 0};
            profilerReadbackBuffers_[frameIdx]->Map(0, &r, reinterpret_cast<void**>(&ptr));

            frameMeasurenmentsQueue_[numFramesInQueue_]["pnumPatches"]   = ptr->numPatches;
            frameMeasurenmentsQueue_[numFramesInQueue_]["pnumVertices"]  = ptr->numVertices;
            frameMeasurenmentsQueue_[numFramesInQueue_]["pnumTriangles"] = ptr->numTriangles;
            frameMeasurenmentsQueue_[numFramesInQueue_]["pnumWedges"]    = ptr->numWedges;
            frameMeasurenmentsQueue_[numFramesInQueue_]["pnumPixels"]    = ptr->numPixels;
            frameMeasurenmentsQueue_[numFramesInQueue_]["pminDepth"]     = ptr->minDepth;
            frameMeasurenmentsQueue_[numFramesInQueue_]["pmaxDepth"]     = ptr->maxDepth;
            frameMeasurenmentsQueue_[numFramesInQueue_]["pwedgeRatio"]   = static_cast<double>(ptr->numWedges) / ptr->numTriangles;

            profilerReadbackBuffers_[frameIdx]->Unmap(0, &w);

            TransitionBarrier(commandList, profilerBuffer_.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
            commandList->CopyResource(profilerBuffer_.Get(), profilerResetBuffer_.Get());
            TransitionBarrier(commandList, profilerBuffer_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        }

        numFramesInQueue_++;
    }

    void Step(ID3D12GraphicsCommandList10* commandList, std::string_view name) {
        if(level_ <= 0) return;
        if(stepNames_.size() >= MAX_TIMER_STEPS - 1) {
            std::cerr << "WARNING maximum number of steps reached!\n";
            return;
        }
        size_t frameIdx = device_.GetFrameIndex();
        commandList->EndQuery(timerHeaps_[frameIdx].Get(), D3D12_QUERY_TYPE_TIMESTAMP, stepNames_.size());
        stepNames_.emplace_back(name);
    }

    void EndFrame(ID3D12GraphicsCommandList10* commandList) {
        size_t frameIdx = device_.GetFrameIndex();
        if(level_ > 0) {
            commandList->EndQuery(timerHeaps_[frameIdx].Get(), D3D12_QUERY_TYPE_TIMESTAMP, stepNames_.size());
            stepNames_.emplace_back("EndFrame");
            commandList->ResolveQueryData(timerHeaps_[frameIdx].Get(),
                                          D3D12_QUERY_TYPE_TIMESTAMP,
                                          0,
                                          stepNames_.size(),
                                          timerReadbackBuffers_[frameIdx].Get(),
                                          0);
        }
        if(level_ > 1 && device_.HasDebugLayer()) {
            commandList->EndQuery(pipeStatsHeaps_[frameIdx].Get(), D3D12_QUERY_TYPE_PIPELINE_STATISTICS1, 0);
            commandList->ResolveQueryData(pipeStatsHeaps_[frameIdx].Get(),
                                          D3D12_QUERY_TYPE_PIPELINE_STATISTICS1,
                                          0,
                                          1,
                                          pipeStatsBuffers_[frameIdx].Get(),
                                          0);
        }
        if(level_ > 2) {
            TransitionBarrier(commandList, profilerBuffer_.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
            commandList->CopyResource(profilerReadbackBuffers_[device_.GetFrameIndex()].Get(), profilerBuffer_.Get());
        }
    }

    const std::vector<PerFrameMeasurenments>& GetQueue() { return frameMeasurenmentsQueue_; }
    MultiFrameSummary                         GetSummary() {
        MultiFrameSummary summary;
        for(const auto& frame: frameMeasurenmentsQueue_) {
            for(const auto& [k, v]: frame) {
                summary.try_emplace(k);
            }
        }

        for(auto& [k, stats]: summary) {
            std::vector<double> values;
            values.reserve(frameMeasurenmentsQueue_.size());
            for(const auto& frame: frameMeasurenmentsQueue_) {
                auto itr = frame.find(k);
                if(itr != frame.end()) {
                    values.emplace_back(itr->second);
                }
            }

            stats.min  = std::numeric_limits<decltype(stats.min)>::infinity();
            stats.max  = std::numeric_limits<decltype(stats.max)>::lowest();
            stats.mean = 0;
            size_t n   = 0;

            for(double v: values) {
                if(!isfinite(v)) continue;
                stats.min = std::min(stats.min, v);
                stats.max = std::max(stats.max, v);
                stats.mean += v;
                ++n;
            }

            stats.mean /= std::max(1ull, n);

            auto mid = values.begin() + values.size() / 2;
            std::nth_element(values.begin(), mid, values.end());
            stats.median = *mid;

            if(values.size() % 2 == 0) {
                auto mid2    = std::max_element(values.begin(), mid);
                stats.median = (*mid + *mid2) * 0.5;
            }
        }
        return summary;
    }

    MultiFrameSummary GetLastSummary() { return lastSummary_; }

    void ResizeQueue(size_t newSize) {
        frameMeasurenmentsQueue_.resize(newSize);
        numFramesInQueue_ = 0;
    }
    ID3D12Resource* GetBuffer() { return profilerBuffer_.Get(); }

    size_t GetLevel() { return level_; }
    size_t SetLevel(size_t level) { return level_ = level % 4; }
    size_t NextLevel() { return SetLevel(level_ + 1); }
};