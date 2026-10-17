#include "SRVManager.h"

#include <cassert>

void SRVManager::Initialize(
    ID3D12DescriptorHeap* heap,
    UINT descriptorSize,
    uint32_t maxDescriptorCount)
{
    heap_ = heap;
    descriptorSize_ = descriptorSize;
    maxDescriptorCount_ = maxDescriptorCount;

    nextIndex_ = 1;

    while (!freeList_.empty())
    {
        freeList_.pop();
    }
}

void SRVManager::Finalize()
{
    heap_ = nullptr;
    descriptorSize_ = 0;
    maxDescriptorCount_ = 0;
    nextIndex_ = 0;

    while (!freeList_.empty())
    {
        freeList_.pop();
    }
}

SRVAllocation SRVManager::Allocate()
{
    uint32_t index;

    if (!freeList_.empty())
    {
        index = freeList_.front();
        freeList_.pop();
    } else
    {
        assert(nextIndex_ < maxDescriptorCount_);

        index = nextIndex_;
        ++nextIndex_;
    }

    SRVAllocation allocation;

    allocation.index = index;
    allocation.cpuHandle = GetCPUHandle(index);
    allocation.gpuHandle = GetGPUHandle(index);

    return allocation;
}

void SRVManager::Free(uint32_t index)
{
    // 0 番は使わない (Initialize で 1 番から配っている)。範囲外は無視する
    if (index == 0 || index >= nextIndex_) return;

    freeList_.push(index);
}

uint32_t SRVManager::GetIndex(D3D12_CPU_DESCRIPTOR_HANDLE cpuHandle) const
{
    if (!heap_ || descriptorSize_ == 0) return 0;
    const SIZE_T start = heap_->GetCPUDescriptorHandleForHeapStart().ptr;
    if (cpuHandle.ptr < start) return 0;
    return static_cast<uint32_t>((cpuHandle.ptr - start) / descriptorSize_);
}

D3D12_CPU_DESCRIPTOR_HANDLE SRVManager::GetCPUHandle(uint32_t index) const
{
    D3D12_CPU_DESCRIPTOR_HANDLE handle =
        heap_->GetCPUDescriptorHandleForHeapStart();

    handle.ptr +=
        static_cast<SIZE_T>(descriptorSize_) * index;

    return handle;
}

D3D12_GPU_DESCRIPTOR_HANDLE SRVManager::GetGPUHandle(uint32_t index) const
{
    D3D12_GPU_DESCRIPTOR_HANDLE handle =
        heap_->GetGPUDescriptorHandleForHeapStart();

    handle.ptr +=
        static_cast<UINT64>(descriptorSize_) * index;

    return handle;
}