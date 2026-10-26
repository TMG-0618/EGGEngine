#include "RenderTexture.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include <cassert>
#include<format>

namespace EGGEngine {

    RenderTexture::~RenderTexture()
    {

    }

    void RenderTexture::Initialize(uint32_t width, uint32_t height)
    {
        width_ = width;
        height_ = height;
        srvDesc_.Format = kFormat;
        srvDesc_.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc_.Shader4ComponentMapping =
            D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srvDesc_.Texture2D.MipLevels = 1;
        CreateResources();
		resource_->SetName(std::format(L"RenderTexture {}x{}", width_, height_).c_str());
    }

    void RenderTexture::CreateResources()
    {
        auto* dxc = DirectXCommon::GetInstance();
        auto  device = dxc->GetDevice();

        // --- テクスチャリソース (RenderTarget + SRV 兼用) ---
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = width_;
        desc.Height = height_;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = kFormat;
        desc.SampleDesc.Count = 1;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

        D3D12_CLEAR_VALUE clearValue{};
        clearValue.Format = kFormat;
        clearValue.Color[0] = kClearColor[0];
        clearValue.Color[1] = kClearColor[1];
        clearValue.Color[2] = kClearColor[2];
        clearValue.Color[3] = kClearColor[3];

        D3D12_HEAP_PROPERTIES props{};
        props.Type = D3D12_HEAP_TYPE_DEFAULT;

        HRESULT hr = device->CreateCommittedResource(
            &props, D3D12_HEAP_FLAG_NONE, &desc,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,  // 初期状態はSRV
            &clearValue, IID_PPV_ARGS(&resource_));
        assert(SUCCEEDED(hr));
		resource_->SetName(L"RenderTextureResource");

        // --- RTV (DirectXCommon の RTV ヒープからスロットを確保) ---
        if (!rtvAllocated_)
        {
            rtvHandle_ = dxc->AllocateRTV();
            rtvAllocated_ = true;
        }

        D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
        rtvDesc.Format = kFormat;
        rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        device->CreateRenderTargetView(resource_.Get(), &rtvDesc, rtvHandle_);

        // --- SRV (DirectXCommon の SRV ヒープへ登録) ---
        srvHandle_ = dxc->AllocateSRV(resource_, kFormat);
    }

    void RenderTexture::BeginRender()
    {
        assert(resource_);

        auto* dxc = DirectXCommon::GetInstance();
        auto  cmd = dxc->GetCommandList();

        // バリア: SRV → RenderTarget
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = resource_.Get();
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        cmd->ResourceBarrier(1, &barrier);

        auto dsvHandle = dxc->GetDSVHandle();

        cmd->OMSetRenderTargets(1, &rtvHandle_, false, &dsvHandle);
        cmd->ClearRenderTargetView(rtvHandle_, kClearColor, 0, nullptr);
        cmd->ClearDepthStencilView(dsvHandle, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

        auto srvHeap = dxc->GetSRVHeap();
        ID3D12DescriptorHeap* heaps[] = { srvHeap };
        cmd->SetDescriptorHeaps(1, heaps);

        // パイプラインとルートシグネチャを通常描画用に戻す
        cmd->SetGraphicsRootSignature(dxc->GetObject3DPipeline().rootSignature.Get()); // ← 変更
        cmd->SetPipelineState(dxc->GetObject3DPipeline().pipelineState.Get());        // ← 変更
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        D3D12_VIEWPORT vp{};
        vp.Width = static_cast<float>(width_);
        vp.Height = static_cast<float>(height_);
        vp.MaxDepth = 1.0f;
        cmd->RSSetViewports(1, &vp);

        D3D12_RECT scissor{};
        scissor.right = static_cast<LONG>(width_);
        scissor.bottom = static_cast<LONG>(height_);
        cmd->RSSetScissorRects(1, &scissor);
    }

    void RenderTexture::BindAsRenderTarget()
    {
        auto* dxc = DirectXCommon::GetInstance();
        auto  cmd = dxc->GetCommandList();
        auto dsvHandle = dxc->GetDSVHandle();
        cmd->OMSetRenderTargets(1, &rtvHandle_, false, &dsvHandle);

        D3D12_VIEWPORT vp{};
        vp.Width = static_cast<float>(width_);
        vp.Height = static_cast<float>(height_);
        vp.MaxDepth = 1.0f;
        cmd->RSSetViewports(1, &vp);

        D3D12_RECT scissor{};
        scissor.right = static_cast<LONG>(width_);
        scissor.bottom = static_cast<LONG>(height_);
        cmd->RSSetScissorRects(1, &scissor);
    }

    void RenderTexture::EndRender()
    {
        auto* dxc = DirectXCommon::GetInstance();
        auto  cmd = dxc->GetCommandList();

        // バリア: RenderTarget → SRV
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = resource_.Get();
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        cmd->ResourceBarrier(1, &barrier);

        // バックバッファをRTVに戻す（ImGuiはバックバッファに描画するため必須）
        UINT backBufferIndex = dxc->GetSwapChain()->GetCurrentBackBufferIndex();
        D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = dxc->GetRTVHandle(backBufferIndex);
        D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = dxc->GetDSVHandle();
        cmd->OMSetRenderTargets(1, &rtvHandle, false, &dsvHandle);

        // ビューポートをフル解像度に戻す
        D3D12_VIEWPORT vp{};
        vp.Width = static_cast<float>(dxc->GetBackBufferWidth());
        vp.Height = static_cast<float>(dxc->GetBackBufferHeight());
        vp.MaxDepth = 1.0f;
        cmd->RSSetViewports(1, &vp);

        D3D12_RECT scissor{};
        scissor.right = static_cast<LONG>(dxc->GetBackBufferWidth());
        scissor.bottom = static_cast<LONG>(dxc->GetBackBufferHeight());
        cmd->RSSetScissorRects(1, &scissor);
    }

    const D3D12_SHADER_RESOURCE_VIEW_DESC& RenderTexture::GetSRVDesc() const
    {
        return srvDesc_;
    }

    void RenderTexture::Resize(uint32_t width, uint32_t height)
    {
        // 最小化している間は WM_SIZE が 0 の大きさを知らせてくる。
        // 0 でない大きさが届くまで、前の描画先をそのまま使う
        if (width == 0 || height == 0)
            return;

        if (width == width_ && height == height_)
            return;
        resource_.Reset();

        width_ = width;
        height_ = height;

        CreateResources();

        auto desc = resource_->GetDesc();
    }

    void RenderTexture::Finalize()
    {
        resource_.Reset();

        rtvHandle_ = {};
        rtvAllocated_ = false;
        srvHandle_ = {};
    }

} // namespace EGGEngine