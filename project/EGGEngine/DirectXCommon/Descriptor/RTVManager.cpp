#include "RTVManager.h"

#include <cassert>

void RTVManager::Initialize(
    ID3D12DescriptorHeap* heap,
    UINT descriptorSize,
    uint32_t maxDescriptorCount)
{
    heap_ = heap;
    descriptorSize_ = descriptorSize;
    maxDescriptorCount_ = maxDescriptorCount;

    // SwapChainの0,1を予約
    nextIndex_ = 2;

    while (!freeList_.empty())
    {
        freeList_.pop();
    }
}

RTVAllocation RTVManager::Allocate()
{
    if (!freeList_.empty())
    {
        uint32_t index = freeList_.front();
        freeList_.pop();

        return { index, GetCPUHandle(index) };
    }

    assert(nextIndex_ < maxDescriptorCount_);

    uint32_t index = nextIndex_++;

    return { index, GetCPUHandle(index) };
}

void RTVManager::Free(uint32_t index)
{
    assert(index >= 2);
    assert(index < nextIndex_);
    freeList_.push(index);
}

D3D12_CPU_DESCRIPTOR_HANDLE RTVManager::GetCPUHandle(uint32_t index) const
{
    D3D12_CPU_DESCRIPTOR_HANDLE handle =
        heap_->GetCPUDescriptorHandleForHeapStart();

    handle.ptr +=
        static_cast<SIZE_T>(descriptorSize_) * index;

    return handle;
}