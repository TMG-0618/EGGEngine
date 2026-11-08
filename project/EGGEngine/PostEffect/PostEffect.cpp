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
        // ハードコードせず、現在のバックバッファサイズから取る
        // (DirectXCommon::Resize() でウィンドウサイズが変わりうるため)
        width_ = static_cast<int32_t>(dxc->GetBackBufferWidth());
        height_ = static_cast<int32_t>(dxc->GetBackBufferHeight());

        CreateOffscreenResource();
        CreatePingPongResource();
        CreateBlur2PassPipeline();

        hBlurParamResource_ = dxc->CreateBufferResource(sizeof(BlurParam));
        hBlurParamResource_->Map(0, nullptr, reinterpret_cast<void**>(&hBlurParamData_));
        *hBlurParamData_ = { 0.0f, 1.0f / width_, 1.0f / height_, 0.0f };

        vBlurParamResource_ = dxc->CreateBufferResource(sizeof(BlurParam));
        vBlurParamResource_->Map(0, nullptr, reinterpret_cast<void**>(&vBlurParamData_));
        *vBlurParamData_ = { 0.0f, 1.0f / width_, 1.0f / height_, 0.0f };
    }

    // ============================================================
    // GetDSVHandle
    // ============================================================
    D3D12_CPU_DESCRIPTOR_HANDLE PostEffect::GetDSVHandle() const
    {
        return DirectXCommon::GetInstance()->GetDSVHandle();
    }

    // ============================================================
    // BeginScene
    // ============================================================
    void PostEffect::BeginScene()
    {
        auto* dxc = DirectXCommon::GetInstance();
        auto  cmd = dxc->GetCommandList();

        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        barrier.Transition.pResource = offscreenResource_.Get();
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        cmd->ResourceBarrier(1, &barrier);

        auto dsvHandle = dxc->GetDSVHandle();
        float clearColor[] = { 0.1f, 0.25f, 0.5f, 1.0f };
        cmd->OMSetRenderTargets(1, &offscreenRtvHandle_, false, &dsvHandle);
        cmd->ClearRenderTargetView(offscreenRtvHandle_, clearColor, 0, nullptr);
    }

    // ============================================================
    // EndScene
    // ============================================================
    void PostEffect::EndScene()
    {
        auto cmd = DirectXCommon::GetInstance()->GetCommandList();

        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        barrier.Transition.pResource = offscreenResource_.Get();
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        cmd->ResourceBarrier(1, &barrier);
    }

    // ============================================================
    // CreateOffscreenResource
    // ============================================================
    void PostEffect::CreateOffscreenResource()
    {
        auto* dxc = DirectXCommon::GetInstance();
        auto  device = dxc->GetDevice();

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
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
            &clearValue, IID_PPV_ARGS(&offscreenResource_));
        assert(SUCCEEDED(hr));

        offscreenRtvHandle_ = dxc->AllocateRTV();

        D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
        rtvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        device->CreateRenderTargetView(offscreenResource_.Get(), &rtvDesc, offscreenRtvHandle_);

        offscreenSrvHandle_ = dxc->AllocateSRV(offscreenResource_, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB);
    }

    // ============================================================
    // CreatePingPongResource
    // ============================================================
    void PostEffect::CreatePingPongResource()
    {
        auto* dxc = DirectXCommon::GetInstance();
        auto  device = dxc->GetDevice();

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
        clearValue.Color[0] = 0.0f;
        clearValue.Color[1] = 0.0f;
        clearValue.Color[2] = 0.0f;
        clearValue.Color[3] = 1.0f;

        D3D12_HEAP_PROPERTIES props{};
        props.Type = D3D12_HEAP_TYPE_DEFAULT;

        HRESULT hr = device->CreateCommittedResource(
            &props, D3D12_HEAP_FLAG_NONE, &desc,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
            &clearValue, IID_PPV_ARGS(&pingPongResource_));
        assert(SUCCEEDED(hr));

        pingPongRtvHandle_ = dxc->AllocateRTV();

        D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
        rtvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        device->CreateRenderTargetView(pingPongResource_.Get(), &rtvDesc, pingPongRtvHandle_);

        pingPongSrvHandle_ = dxc->AllocateSRV(pingPongResource_, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB);
    }

    // ============================================================
    // CreateBlur2PassPipeline
    // ルートシグネチャ: b0=BlurParam CBV, t0=シーンテクスチャ SRV
    // 眼鏡/ステンシル判定は廃止したため、深度・ステンシルは完全に無効化する。
    // ============================================================
    void PostEffect::CreateBlur2PassPipeline()
    {
        auto* dxc = DirectXCommon::GetInstance();
        auto  device = dxc->GetDevice();
        HRESULT hr;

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
        if (FAILED(hr)) {
            OutputDebugStringA(reinterpret_cast<char*>(errBlob->GetBufferPointer()));
            assert(false);
        }
        hr = device->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(),
            IID_PPV_ARGS(&hBlurRootSignature_));
        assert(SUCCEEDED(hr));
        vBlurRootSignature_ = hBlurRootSignature_; // HBlur/VBlurはレイアウトが同じなので共用

        auto vs = dxc->CompileShader(L"EngineResources/Shaders/Blur.VS.hlsl", L"vs_6_0");
        auto hps = dxc->CompileShader(L"EngineResources/Shaders/HBlur.PS.hlsl", L"ps_6_0");
        auto vps = dxc->CompileShader(L"EngineResources/Shaders/VBlur.PS.hlsl", L"ps_6_0");

        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
        psoDesc.pRootSignature = hBlurRootSignature_.Get();
        psoDesc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
        psoDesc.NumRenderTargets = 1;
        psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
        psoDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        // 眼鏡ステンシル判定は廃止。深度・ステンシルは両パスとも完全に無効化する。
        psoDesc.DepthStencilState.DepthEnable = FALSE;
        psoDesc.DepthStencilState.StencilEnable = FALSE;
        psoDesc.DSVFormat = DXGI_FORMAT_UNKNOWN;

        // HBlur: offscreen(シーン) → pingPong
        psoDesc.PS = { hps->GetBufferPointer(), hps->GetBufferSize() };
        hr = device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&hBlurPipelineState_));
        assert(SUCCEEDED(hr));

        // VBlur: pingPong → バックバッファ
        psoDesc.pRootSignature = vBlurRootSignature_.Get();
        psoDesc.PS = { vps->GetBufferPointer(), vps->GetBufferSize() };
        hr = device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&vBlurPipelineState_));
        assert(SUCCEEDED(hr));
    }

    // ============================================================
    // DrawBlur2Pass
    // ============================================================
    void PostEffect::DrawBlur2Pass(float sigma, D3D12_CPU_DESCRIPTOR_HANDLE targetRtv)
    {
        auto* dxc = DirectXCommon::GetInstance();
        auto  cmd = dxc->GetCommandList();

        // ---- pass1: offscreen(シーン) → pingPong (横ブラー) ----
        D3D12_RESOURCE_BARRIER toRT{};
        toRT.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        toRT.Transition.pResource = pingPongResource_.Get();
        toRT.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        toRT.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        cmd->ResourceBarrier(1, &toRT);

        cmd->OMSetRenderTargets(1, &pingPongRtvHandle_, false, nullptr);

        hBlurParamData_->sigma = sigma;
        hBlurParamData_->texelW = 1.0f / static_cast<float>(width_);
        hBlurParamData_->texelH = 1.0f / static_cast<float>(height_);

        cmd->SetGraphicsRootSignature(hBlurRootSignature_.Get());
        cmd->SetPipelineState(hBlurPipelineState_.Get());
        cmd->SetGraphicsRootConstantBufferView(0, hBlurParamResource_->GetGPUVirtualAddress());
        cmd->SetGraphicsRootDescriptorTable(1, offscreenSrvHandle_); // シーン(オリジナル)をサンプル
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->DrawInstanced(3, 1, 0, 0);

        // pingPong を SRV に戻す
        D3D12_RESOURCE_BARRIER toSRV = toRT;
        toSRV.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        toSRV.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        cmd->ResourceBarrier(1, &toSRV);

        // ---- pass2: pingPong → targetRtv (縦ブラー) ----
        // targetRtv は呼び出し側 (Renderer::GetSceneTexture() など) が既に
        // RENDER_TARGET 状態にしてある前提。ここではバリアを張らない。
        cmd->OMSetRenderTargets(1, &targetRtv, false, nullptr);

        vBlurParamData_->sigma = sigma;
        vBlurParamData_->texelW = 1.0f / static_cast<float>(width_);
        vBlurParamData_->texelH = 1.0f / static_cast<float>(height_);

        cmd->SetGraphicsRootSignature(vBlurRootSignature_.Get());
        cmd->SetPipelineState(vBlurPipelineState_.Get());
        cmd->SetGraphicsRootConstantBufferView(0, vBlurParamResource_->GetGPUVirtualAddress());
        cmd->SetGraphicsRootDescriptorTable(1, pingPongSrvHandle_); // 横ブラー済みをサンプル
        cmd->DrawInstanced(3, 1, 0, 0);

        // パイプラインを通常描画用に戻す
        cmd->SetGraphicsRootSignature(dxc->GetObject3DPipeline().rootSignature.Get()); // ← 変更
        cmd->SetPipelineState(dxc->GetObject3DPipeline().pipelineState.Get());        // ← 変更

        D3D12_VIEWPORT vp{ 0, 0, (float)width_, (float)height_, 0.0f, 1.0f };
        D3D12_RECT scissor{ 0, 0, (LONG)width_, (LONG)height_ };
        cmd->RSSetViewports(1, &vp);
        cmd->RSSetScissorRects(1, &scissor);
    }

    // ============================================================
    // DrawNoBlur
    // HBlur.PS.hlsl / VBlur.PS.hlsl は sigma<0.001 だと早期リターンして
    // そのままサンプルするだけになるので、sigma=0 で2パスを回せば
    // 「ブラーなし転写」と同じ結果になる。
    // ============================================================
    void PostEffect::DrawNoBlur(D3D12_CPU_DESCRIPTOR_HANDLE targetRtv)
    {
        DrawBlur2Pass(0.0f, targetRtv);
    }

} // namespace EGGEngine