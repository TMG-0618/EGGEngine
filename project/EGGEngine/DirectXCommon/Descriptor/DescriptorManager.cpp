#include "DescriptorManager.h"
#include<cassert>


namespace
{
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> CreateDescriptorHeap(
        ID3D12Device* device,
        D3D12_DESCRIPTOR_HEAP_TYPE type,
        UINT numDescriptors,
        bool shaderVisible)
    {
        D3D12_DESCRIPTOR_HEAP_DESC desc{};
        desc.Type = type;
        desc.NumDescriptors = numDescriptors;
        desc.Flags = shaderVisible ?
            D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE :
            D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

        Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> heap;
        HRESULT hr = device->CreateDescriptorHeap(
            &desc,
            IID_PPV_ARGS(&heap));

        assert(SUCCEEDED(hr));

        return heap;
    }
}

void DescriptorManager::Initialize(ID3D12Device* device)
{
    rtvHeap_ = CreateDescriptorHeap(
        device,
        D3D12_DESCRIPTOR_HEAP_TYPE_RTV,
        kRTVCount,
        false);

    srvHeap_ = CreateDescriptorHeap(
        device,
        D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
        kSRVCount,
        true);

    dsvHeap_ = CreateDescriptorHeap(
        device,
        D3D12_DESCRIPTOR_HEAP_TYPE_DSV,
        kDSVCount,
        false);

    descriptorSizeSRV_ =
        device->GetDescriptorHandleIncrementSize(
            D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    descriptorSizeRTV_ =
        device->GetDescriptorHandleIncrementSize(
            D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    descriptorSizeDSV_ =
        device->GetDescriptorHandleIncrementSize(
            D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
}

void DescriptorManager::Finalize()
{
    srvHeap_.Reset();
    rtvHeap_.Reset();
    dsvHeap_.Reset();

    descriptorSizeSRV_ = 0;
    descriptorSizeRTV_ = 0;
    descriptorSizeDSV_ = 0;
}

ID3D12DescriptorHeap* DescriptorManager::GetSRVHeap() const
{
    return srvHeap_.Get();
}

ID3D12DescriptorHeap* DescriptorManager::GetRTVHeap() const
{
    return rtvHeap_.Get();
}

ID3D12DescriptorHeap* DescriptorManager::GetDSVHeap() const
{
    return dsvHeap_.Get();
}

UINT DescriptorManager::GetSRVDescriptorSize() const
{
    return descriptorSizeSRV_;
}

UINT DescriptorManager::GetRTVDescriptorSize() const
{
    return descriptorSizeRTV_;
}

UINT DescriptorManager::GetDSVDescriptorSize() const
{
    return descriptorSizeDSV_;
}

uint32_t DescriptorManager::GetSRVCount() const
{
    return kSRVCount;
}

uint32_t DescriptorManager::GetRTVCount() const
{
    return kRTVCount;
}

uint32_t DescriptorManager::GetDSVCount() const
{
    return kDSVCount;
}