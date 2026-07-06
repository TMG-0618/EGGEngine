#pragma once
#include <d3d12.h>
#include <wrl.h>
#include <cstdint>

class DescriptorManager
{
public:
    void Initialize(ID3D12Device* device);
    void Finalize();

    ID3D12DescriptorHeap* GetSRVHeap();
    ID3D12DescriptorHeap* GetRTVHeap();
    ID3D12DescriptorHeap* GetDSVHeap();

    UINT GetSRVDescriptorSize() const;
    UINT GetRTVDescriptorSize() const;
    UINT GetDSVDescriptorSize() const;

private:
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> srvHeap_;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtvHeap_;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> dsvHeap_;

    UINT descriptorSizeSRV_;
    UINT descriptorSizeRTV_;
    UINT descriptorSizeDSV_;
};