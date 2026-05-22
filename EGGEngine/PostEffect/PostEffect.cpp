#include "PostEffect.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include <cassert>

namespace EGGEngine {

    // ============================================================
    // Initialize
    // ============================================================
    void PostEffect::Initialize()
    {
        auto* dxc = DirectXCommon::GetInstance();
        width_ = 1280; // WindowApp と合わせる
        height_ = 720;

        CreateOffscreenResource();
        CreateBlurPipeline();

        // 定数バッファ
        blurParamResource_ = dxc->CreateBufferResource(sizeof(BlurParam));
        blurParamResource_->Map(0, nullptr, reinterpret_cast<void**>(&blurParamData_));
        *blurParamData_ = { 0.0f, 1.0f / width_, 1.0f / height_, 0.0f };

        // noBlur用定数バッファ（sigma=0固定）
        noBlurParamResource_ = dxc->CreateBufferResource(sizeof(BlurParam));
        noBlurParamResource_->Map(0, nullptr, reinterpret_cast<void**>(&noBlurParamData_));
        *noBlurParamData_ = { 0.0f, 1.0f / width_, 1.0f / height_, 0.0f };
    }

    // ============================================================
    // GetDSVHandle ゲッター
    // ============================================================
    D3D12_CPU_DESCRIPTOR_HANDLE PostEffect::GetDSVHandle() const
    {
        return DirectXCommon::GetInstance()->GetDSVHandle();
    }

    // ============================================================
    // BeginScene : オフスクリーン RT へ切り替え
    // ============================================================
    void PostEffect::BeginScene()
    {
        auto* dxc = DirectXCommon::GetInstance();
        auto  cmd = dxc->GetCommandList();

        // バリア: SRV → RenderTarget
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        barrier.Transition.pResource = offscreenResource_.Get();
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        cmd->ResourceBarrier(1, &barrier);

        // 深度は DirectXCommon が持つ DSV をそのまま流用
        // (DirectXCommon::BeginFrame でセットされた DSV ハンドルを取得する)
        // ここでは dsvDescriptorHeap の先頭を直接参照する
        auto dsvHandle = dxc->GetDSVHandle(); // ← 後述のゲッターを追加する

        float clearColor[] = { 0.1f, 0.25f, 0.5f, 1.0f };
        cmd->OMSetRenderTargets(1, &offscreenRtvHandle_, false, &dsvHandle);
        cmd->ClearRenderTargetView(offscreenRtvHandle_, clearColor, 0, nullptr);
        // 深度クリアは DirectXCommon::BeginFrame() で既に行われているので省略可
        // （BeginFrame を先に呼び、その後 BeginScene を呼ぶ構成の場合）
    }

    // ============================================================
    // EndScene : バリアを SRV 用に戻す
    // ============================================================
    void PostEffect::EndScene()
    {
        auto  cmd = DirectXCommon::GetInstance()->GetCommandList();

        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        barrier.Transition.pResource = offscreenResource_.Get();
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        cmd->ResourceBarrier(1, &barrier);
    }

    // ============================================================
    // DrawBlur : バックバッファへ転写（ブラー付き）
    // ============================================================
    void PostEffect::DrawBlur(float sigma)
    {
        auto* dxc = DirectXCommon::GetInstance();
        auto  cmd = dxc->GetCommandList();

        UINT backBufferIndex = dxc->GetSwapChain()->GetCurrentBackBufferIndex();

        // 深度バッファも戻す（EyeGrassは深度テストが必要なため）
        auto dsvHandle = dxc->GetDSVHandle();
        cmd->OMSetRenderTargets(1, &dxc->rtvHandles_[backBufferIndex], false, &dsvHandle);
        cmd->OMSetStencilRef(1);

        // 定数バッファ更新
        blurParamData_->sigma = sigma;
        blurParamData_->texelW = 1.0f / static_cast<float>(width_);
        blurParamData_->texelH = 1.0f / static_cast<float>(height_);

        // Blur 用パイプラインに切り替え
        cmd->SetGraphicsRootSignature(blurRootSignature_.Get());
        cmd->SetPipelineState(blurPipelineState_.Get());

        // SRV ヒープはすでに BeginFrame() で設定済みなので、ここでは再セットしない

        // b0: BlurParam, t0: offscreenSRV
        cmd->SetGraphicsRootConstantBufferView(0, blurParamResource_->GetGPUVirtualAddress());
        cmd->SetGraphicsRootDescriptorTable(1, offscreenSrvHandle_);

        // 頂点バッファなしで 3頂点描画（Blur.VS.hlsl が SV_VertexID で生成）
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        // cmd->IASetVertexBuffers(0, 0, nullptr);
        cmd->DrawInstanced(3, 1, 0, 0);

        OutputDebugStringA("DrawBlur called\n");

        // パイプラインを通常描画用に戻す
        cmd->SetGraphicsRootSignature(dxc->GetRootSignature().Get());
        cmd->SetPipelineState(dxc->GetPipelineState().Get());

        D3D12_VIEWPORT vp{ 0, 0, (float)width_, (float)height_, 0.0f, 1.0f };
        D3D12_RECT scissor{ 0, 0, (LONG)width_, (LONG)height_ };
        cmd->RSSetViewports(1, &vp);
        cmd->RSSetScissorRects(1, &scissor);


    }

    // ============================================================
    // CreateOffscreenResource
    // ============================================================
    void PostEffect::CreateOffscreenResource()
    {
        auto* dxc = DirectXCommon::GetInstance();
        auto  device = dxc->GetDevice();

        // テクスチャリソース
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = width_;
        desc.Height = height_;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        desc.SampleDesc.Count = 1;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

        D3D12_CLEAR_VALUE clearValue{};
        clearValue.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        clearValue.Color[0] = 0.1f; clearValue.Color[1] = 0.25f;
        clearValue.Color[2] = 0.5f; clearValue.Color[3] = 1.0f;

        D3D12_HEAP_PROPERTIES props{};
        props.Type = D3D12_HEAP_TYPE_DEFAULT;

        HRESULT hr = device->CreateCommittedResource(
            &props, D3D12_HEAP_FLAG_NONE, &desc,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,  // 初期状態は SRV
            &clearValue, IID_PPV_ARGS(&offscreenResource_));
        assert(SUCCEEDED(hr));

        // RTV (DirectXCommon の RTV ヒープ スロット 2 を借りる)
        offscreenRtvHandle_ = dxc->AllocateRTV();

        D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
        rtvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        device->CreateRenderTargetView(offscreenResource_.Get(), &rtvDesc, offscreenRtvHandle_);

        // SRV (DirectXCommon の SRV ヒープへ登録)
        offscreenSrvHandle_ = dxc->AllocateSRV(offscreenResource_, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB);
    }

    // ============================================================
    // CreateBlurPipeline
    // ============================================================
    void PostEffect::CreateBlurPipeline()
    {
        auto* dxc = DirectXCommon::GetInstance();
        auto  device = dxc->GetDevice();
        HRESULT hr;

        // --- RootSignature ---
        // slot0: CBV b0 (BlurParam)
        // slot1: DescriptorTable t0 (offscreen texture SRV)
        D3D12_DESCRIPTOR_RANGE srvRange{};
        srvRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        srvRange.NumDescriptors = 1;
        srvRange.BaseShaderRegister = 0;
        srvRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

        D3D12_ROOT_PARAMETER rootParams[2]{};
        rootParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        rootParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        rootParams[0].Descriptor.ShaderRegister = 0;

        rootParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rootParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        rootParams[1].DescriptorTable.pDescriptorRanges = &srvRange;
        rootParams[1].DescriptorTable.NumDescriptorRanges = 1;

        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        sampler.MaxLOD = D3D12_FLOAT32_MAX;
        sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_ROOT_SIGNATURE_DESC rsDesc{};
        rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        rsDesc.pParameters = rootParams;
        rsDesc.NumParameters = _countof(rootParams);
        rsDesc.pStaticSamplers = &sampler;
        rsDesc.NumStaticSamplers = 1;

        Microsoft::WRL::ComPtr<ID3DBlob> sigBlob, errBlob;
        hr = D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &errBlob);
        if (FAILED(hr)) { OutputDebugStringA(reinterpret_cast<char*>(errBlob->GetBufferPointer())); assert(false); }
        hr = device->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(), IID_PPV_ARGS(&blurRootSignature_));
        assert(SUCCEEDED(hr));

        // --- シェーダコンパイル ---
        auto vs = dxc->CompileShader(L"EGGEngine/Shader/Blur.VS.hlsl", L"vs_6_0");
        auto ps = dxc->CompileShader(L"EGGEngine/Shader/Blur.PS.hlsl", L"ps_6_0");

        // --- PSO ---
        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
        psoDesc.pRootSignature = blurRootSignature_.Get();
        psoDesc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
        psoDesc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
        psoDesc.NumRenderTargets = 1;
        psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;

        // ブレンド: 不透明
        psoDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

        // ラスタライザ: カリングなし (フルスクリーントライアングル)
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;

        psoDesc.DepthStencilState.DepthEnable = FALSE;
        psoDesc.DepthStencilState.StencilEnable = TRUE;
        psoDesc.DepthStencilState.StencilReadMask = 0xFF;
        psoDesc.DepthStencilState.StencilWriteMask = 0x00;
        psoDesc.DepthStencilState.FrontFace.StencilFailOp = D3D12_STENCIL_OP_KEEP;
        psoDesc.DepthStencilState.FrontFace.StencilDepthFailOp = D3D12_STENCIL_OP_KEEP;
        psoDesc.DepthStencilState.FrontFace.StencilPassOp = D3D12_STENCIL_OP_KEEP;
        psoDesc.DepthStencilState.FrontFace.StencilFunc = D3D12_COMPARISON_FUNC_NOT_EQUAL; // ≠1のみ通過
        psoDesc.DepthStencilState.BackFace = psoDesc.DepthStencilState.FrontFace;
        psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

        hr = device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&blurPipelineState_));
        assert(SUCCEEDED(hr));

        psoDesc.DepthStencilState.StencilEnable = TRUE;
        psoDesc.DepthStencilState.StencilReadMask = 0xFF;
        psoDesc.DepthStencilState.StencilWriteMask = 0x00;
        psoDesc.DepthStencilState.FrontFace.StencilFailOp = D3D12_STENCIL_OP_KEEP;
        psoDesc.DepthStencilState.FrontFace.StencilDepthFailOp = D3D12_STENCIL_OP_KEEP;
        psoDesc.DepthStencilState.FrontFace.StencilPassOp = D3D12_STENCIL_OP_KEEP;
        psoDesc.DepthStencilState.FrontFace.StencilFunc = D3D12_COMPARISON_FUNC_EQUAL;
        psoDesc.DepthStencilState.BackFace = psoDesc.DepthStencilState.FrontFace;

        noBlurRootSignature_ = blurRootSignature_;
        HRESULT hr2 = device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&noBlurPipelineState_));
        assert(SUCCEEDED(hr2));
    }

    void PostEffect::DrawNoBlur()
    {
        auto* dxc = DirectXCommon::GetInstance();
        auto  cmd = dxc->GetCommandList();

        UINT backBufferIndex = dxc->GetSwapChain()->GetCurrentBackBufferIndex();
        auto dsvHandle = dxc->GetDSVHandle();
        cmd->OMSetRenderTargets(1, &dxc->rtvHandles_[backBufferIndex], false, &dsvHandle);
        cmd->OMSetStencilRef(1);



        cmd->SetGraphicsRootSignature(noBlurRootSignature_.Get());
        cmd->SetPipelineState(noBlurPipelineState_.Get());

        cmd->SetGraphicsRootConstantBufferView(0, noBlurParamResource_->GetGPUVirtualAddress());
        cmd->SetGraphicsRootDescriptorTable(1, offscreenSrvHandle_);

        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->DrawInstanced(3, 1, 0, 0);

        cmd->SetGraphicsRootSignature(dxc->GetRootSignature().Get());
        cmd->SetPipelineState(dxc->GetPipelineState().Get());

        D3D12_VIEWPORT vp{ 0, 0, (float)width_, (float)height_, 0.0f, 1.0f };
        D3D12_RECT scissor{ 0, 0, (LONG)width_, (LONG)height_ };
        cmd->RSSetViewports(1, &vp);
        cmd->RSSetScissorRects(1, &scissor);
    }


}