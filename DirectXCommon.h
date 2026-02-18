#pragma once
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl.h> // ComPtr用
#include <cstdint>
#include <vector>

// 前方宣言（WinAppのポインタを使うため）
class WinApp;

class DirectXCommon {
public:
    // 初期化
    void Initialize(WinApp* winApp);

    // 描画前処理（バリア、画面クリア）
    void PreDraw();

    // 描画後処理（バリア、Present）
    void PostDraw();

    // ゲッター
    ID3D12Device* GetDevice() const { return device_.Get(); }
    ID3D12GraphicsCommandList* GetCommandList() const { return commandList_.Get(); }

private:
    // ComPtr: スマートポインタ（自動でReleaseしてくれる）
    template <class T> using ComPtr = Microsoft::WRL::ComPtr<T>;

    ComPtr<IDXGIFactory7> dxgiFactory_;
    ComPtr<IDXGIAdapter4> useAdapter_;
    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> commandQueue_;
    ComPtr<ID3D12CommandAllocator> commandAllocator_;
    ComPtr<ID3D12GraphicsCommandList> commandList_;
    ComPtr<IDXGISwapChain4> swapChain_;
    ComPtr<ID3D12DescriptorHeap> rtvHeap_;
    ComPtr<ID3D12Resource> swapChainResources_[2];
    ComPtr<ID3D12Fence> fence_;

    uint64_t fenceValue_ = 0;
    HANDLE fenceEvent_ = nullptr;
    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandles_[2];

    // 初期化用メソッド
    void InitializeDevice();
    void InitializeCommand();
    void InitializeSwapChain(WinApp* winApp);
    void InitializeRenderTargets();
    void InitializeFence();
};