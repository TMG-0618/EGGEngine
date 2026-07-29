#include "GraphicsPipeline.h"

#include "EGGEngine/DirectXCommon/DirectXCommon.h"

#include <d3dx12.h>
#include <cassert>

using namespace EGGEngine;

void GraphicsPipeline::Create(
    const std::wstring& vsPath,
    const std::wstring& psPath)
{
    CreateRootSignature();
    CreatePipelineState(vsPath, psPath);
}

void GraphicsPipeline::CreateRootSignature()
{
    auto device = DirectXCommon::GetInstance()->GetDevice();

    CD3DX12_DESCRIPTOR_RANGE range;
    range.Init(
        D3D12_DESCRIPTOR_RANGE_TYPE_SRV,
        1,
        0);

    CD3DX12_ROOT_PARAMETER rootParameter;
    rootParameter.InitAsDescriptorTable(
        1,
        &range,
        D3D12_SHADER_VISIBILITY_PIXEL);

    CD3DX12_STATIC_SAMPLER_DESC sampler(
        0,
        D3D12_FILTER_MIN_MAG_MIP_LINEAR);

    CD3DX12_ROOT_SIGNATURE_DESC desc;

    desc.Init(
        1,
        &rootParameter,
        1,
        &sampler,
        D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

    Microsoft::WRL::ComPtr<ID3DBlob> signature;
    Microsoft::WRL::ComPtr<ID3DBlob> error;

    HRESULT hr = D3D12SerializeRootSignature(
        &desc,
        D3D_ROOT_SIGNATURE_VERSION_1,
        &signature,
        &error);

    assert(SUCCEEDED(hr));

    hr = device->CreateRootSignature(
        0,
        signature->GetBufferPointer(),
        signature->GetBufferSize(),
        IID_PPV_ARGS(&rootSignature_));

    assert(SUCCEEDED(hr));

    rootSignature_->SetName(L"GraphicsPipelineRootSignature");
}

void GraphicsPipeline::CreatePipelineState(
    const std::wstring& vsPath,
    const std::wstring& psPath)
{
    auto* dx = DirectXCommon::GetInstance();
    auto device = dx->GetDevice();

    auto vs = dx->CompileShader(vsPath, L"vs_6_0");
    auto ps = dx->CompileShader(psPath, L"ps_6_0");

    D3D12_INPUT_ELEMENT_DESC inputLayout[] =
    {
        {
            "POSITION",
            0,
            DXGI_FORMAT_R32G32B32A32_FLOAT,
            0,
            D3D12_APPEND_ALIGNED_ELEMENT,
            D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,
            0
        },
        {
            "TEXCOORD",
            0,
            DXGI_FORMAT_R32G32_FLOAT,
            0,
            D3D12_APPEND_ALIGNED_ELEMENT,
            D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,
            0
        }
    };

    D3D12_BLEND_DESC blend{};

    blend.RenderTarget[0].RenderTargetWriteMask =
        D3D12_COLOR_WRITE_ENABLE_ALL;

    D3D12_RASTERIZER_DESC rasterizer{};

    rasterizer.FillMode = D3D12_FILL_MODE_SOLID;
    rasterizer.CullMode = D3D12_CULL_MODE_NONE;

    D3D12_DEPTH_STENCIL_DESC depth{};

    depth.DepthEnable = FALSE;
    depth.StencilEnable = FALSE;

    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};

    desc.pRootSignature = rootSignature_.Get();

    desc.VS =
    {
        vs->GetBufferPointer(),
        vs->GetBufferSize()
    };

    desc.PS =
    {
        ps->GetBufferPointer(),
        ps->GetBufferSize()
    };

    desc.BlendState = blend;
    desc.RasterizerState = rasterizer;
    desc.DepthStencilState = depth;

    desc.SampleMask = UINT_MAX;

    desc.PrimitiveTopologyType =
        D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

    desc.NumRenderTargets = 1;
    desc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;

    desc.SampleDesc.Count = 1;

    desc.InputLayout =
    {
        inputLayout,
        _countof(inputLayout)
    };

    HRESULT hr =
        device->CreateGraphicsPipelineState(
            &desc,
            IID_PPV_ARGS(&pipelineState_));

    assert(SUCCEEDED(hr));

    pipelineState_->SetName(L"GraphicsPipeline");
}

void GraphicsPipeline::Finalize()
{
    pipelineState_.Reset();
    rootSignature_.Reset();
}