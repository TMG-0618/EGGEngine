#pragma once
#include <d3d12.h>
#include <wrl.h>
#include <cstdint>

class DescriptorManager
{
public:
    void Initialize(ID3D12Device* device);
    void Finalize();

    ID3D12DescriptorHeap* GetSRVHeap() const;
    ID3D12DescriptorHeap* GetRTVHeap() const;
    ID3D12DescriptorHeap* GetDSVHeap() const;

    UINT GetSRVDescriptorSize() const;
    UINT GetRTVDescriptorSize() const;
    UINT GetDSVDescriptorSize() const;

    uint32_t GetSRVCount() const;
    uint32_t GetRTVCount() const;
    uint32_t GetDSVCount() const;


private:


    // SRV ヒープの大きさ。テクスチャ管理と ImGui (フォント・Game View など) で共有するので多めに取る
    static constexpr uint32_t kSRVCount = 1024;
    static constexpr uint32_t kRTVCount = 8;
    static constexpr uint32_t kDSVCount = 1;

    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> srvHeap_;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtvHeap_;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> dsvHeap_;

    UINT descriptorSizeSRV_ = 0;
    UINT descriptorSizeRTV_ = 0;
    UINT descriptorSizeDSV_ = 0;
};