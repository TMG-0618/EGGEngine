#pragma once
#include <d3d12.h>
#include <cstdint>
#include <queue>

struct SRVAllocation
{
    uint32_t index = UINT32_MAX;
    D3D12_CPU_DESCRIPTOR_HANDLE cpuHandle{};
    D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle{};
};

class SRVManager
{
public:

    void Initialize(
        ID3D12DescriptorHeap* heap,
        UINT descriptorSize,
        uint32_t maxDescriptorCount);

    void Finalize();

    SRVAllocation Allocate();

    void Free(uint32_t index);

    D3D12_CPU_DESCRIPTOR_HANDLE GetCPUHandle(uint32_t index) const;

    D3D12_GPU_DESCRIPTOR_HANDLE GetGPUHandle(uint32_t index) const;

    // CPU ハンドルから、ヒープの何番かを求める (ImGui から返ってきた SRV を Free するとき用)
    uint32_t GetIndex(D3D12_CPU_DESCRIPTOR_HANDLE cpuHandle) const;

private:

    std::queue<uint32_t> freeList_;

    uint32_t nextIndex_ = 0;
    uint32_t maxDescriptorCount_ = 0;

    ID3D12DescriptorHeap* heap_ = nullptr;

    UINT descriptorSize_ = 0;
};