#pragma once
#include <d3d12.h>
#include <cstdint>
#include <queue>

struct RTVAllocation
{
    uint32_t index = UINT32_MAX;
    D3D12_CPU_DESCRIPTOR_HANDLE cpuHandle{};
};

class RTVManager
{
public:

    void Initialize(
        ID3D12DescriptorHeap* heap,
        UINT descriptorSize,
        uint32_t maxDescriptorCount);

    RTVAllocation Allocate();

    void Free(uint32_t index);

    D3D12_CPU_DESCRIPTOR_HANDLE GetCPUHandle(uint32_t index) const;

private:

    std::queue<uint32_t> freeList_;

    uint32_t nextIndex_ = 0;

    uint32_t maxDescriptorCount_ = 0;

    ID3D12DescriptorHeap* heap_ = nullptr;

    UINT descriptorSize_ = 0;
};