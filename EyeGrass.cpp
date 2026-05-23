#include "EyeGrass.h"
#include <cassert>
#include <numbers>

using namespace EGGEngine;

EyeGrass::EyeGrass() {}
EyeGrass::~EyeGrass() {}

void EyeGrass::Initialize(
	Camera* camera,
	DebugCamera* debugCamera,
	Model* model,
	DirectionalLight light,
	Vector3 position)
{
	assert(model);
	model_ = model;
	camera_ = camera;
	debugCamera_ = debugCamera;
	light_ = light;
	worldTransform_.Initialize();

	worldTransform_.translate_ = position;
	worldTransform_.rotate_ = { 0.0f, std::numbers::pi_v<float> / 2.0f, 0.0f };
	worldTransform_.scale_ = { 1.0f, 1.0f, 1.0f };
	worldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(
		worldTransform_.scale_, worldTransform_.rotate_, worldTransform_.translate_);
	worldTransform_.TransferMatrix();

	model_->SetColor({ 1.0f, 1.0f, 1.0f, 0.2f });
}

void EyeGrass::Update()
{
	switch (mode_) {

	case Mode::FollowCamera:
		// 通常カメラに追従
		worldTransform_.rotate_ = camera_->rotate;
		worldTransform_.translate_ = camera_->translate;
		break;

	case Mode::FollowDebugCamera:
		// デバッグカメラに追従
		// DebugCamera はビュー行列を持っているのでその逆行列から位置・回転を取得する
	{
		Matrix4x4 invView = Matrix4x4::Inverse(debugCamera_->GetViewMatrix());
		worldTransform_.translate_ = { invView.m[3][0], invView.m[3][1], invView.m[3][2] };
		// 回転はワールド行列から直接渡す（TransferMatrix内で再計算しないよう matWorld_ を直接セット）
		worldTransform_.matWorld_ = invView;
		worldTransform_.TransferMatrix();
		return; // matWorld_ を直接セットしたので以降の計算はスキップ
	}

	case Mode::Independence:
	default:
		// 手動設定された位置・回転をそのまま使う
		worldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(
			worldTransform_.scale_, worldTransform_.rotate_, worldTransform_.translate_);
		break;
	}

	worldTransform_.TransferMatrix();
}

void EyeGrass::Draw()
{
	model_->Draw(worldTransform_, *camera_, light_);
}

void EyeGrass::CreateStencilPipeline()
{
	auto* dxc = DirectXCommon::GetInstance();
	auto device = dxc->GetDevice();

	stencilRootSignature_ = dxc->GetRootSignature();

	auto vs = dxc->CompileShader(L"EGGEngine/Shader/Object3d.VS.hlsl", L"vs_6_0");

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
	psoDesc.pRootSignature = stencilRootSignature_.Get();
	psoDesc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
	psoDesc.PS = {};

	psoDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = 0;
	psoDesc.NumRenderTargets = 1;
	psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;

	psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;

	D3D12_INPUT_ELEMENT_DESC inputLayout[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,  0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 16, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	};

	psoDesc.InputLayout = { inputLayout, _countof(inputLayout) };
	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	psoDesc.SampleDesc.Count = 1;
	psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;

	psoDesc.DepthStencilState.DepthEnable = TRUE;
	psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
	psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
	psoDesc.DepthStencilState.StencilEnable = TRUE;
	psoDesc.DepthStencilState.StencilReadMask = 0xFF;
	psoDesc.DepthStencilState.StencilWriteMask = 0xFF;

	psoDesc.DepthStencilState.FrontFace.StencilFailOp = D3D12_STENCIL_OP_KEEP;
	psoDesc.DepthStencilState.FrontFace.StencilDepthFailOp = D3D12_STENCIL_OP_KEEP;
	psoDesc.DepthStencilState.FrontFace.StencilPassOp = D3D12_STENCIL_OP_REPLACE;
	psoDesc.DepthStencilState.FrontFace.StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS;
	psoDesc.DepthStencilState.BackFace = psoDesc.DepthStencilState.FrontFace;

	psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

	HRESULT hr = device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&stencilPipeLineState_));
	assert(SUCCEEDED(hr));
}

void EyeGrass::DrawStencil()
{
	// FollowDebugCamera のときはデバッグカメラ基準で WVP を計算する
	const Matrix4x4& vp = (mode_ == Mode::FollowDebugCamera)
		? Matrix4x4::Multiply(debugCamera_->GetViewMatrix(), debugCamera_->GetProjectionMatrix())
		: camera_->GetViewProjectionMatrix();

	auto* dxc = DirectXCommon::GetInstance();
	auto  cmd = dxc->GetCommandList();

	auto* wvpData = model_->GetWVPData();
	wvpData->World = worldTransform_.matWorld_;
	wvpData->WVP = Matrix4x4::Multiply(worldTransform_.matWorld_, vp);

	UINT backBufferIndex = dxc->GetSwapChain()->GetCurrentBackBufferIndex();
	auto dsvHandle = dxc->GetDSVHandle();
	cmd->OMSetRenderTargets(1, &dxc->rtvHandles_[backBufferIndex], false, &dsvHandle);

	cmd->SetGraphicsRootSignature(stencilRootSignature_.Get());
	cmd->SetPipelineState(stencilPipeLineState_.Get());
	cmd->OMSetStencilRef(1);

	cmd->SetGraphicsRootConstantBufferView(1, model_->GetWVPGPUAddress());

	const auto& vbv = model_->GetVertexBufferView(0);
	cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	cmd->IASetVertexBuffers(0, 1, &vbv);
	cmd->DrawInstanced(model_->GetVertexCount(0), 1, 0, 0);

	cmd->SetGraphicsRootSignature(dxc->GetRootSignature().Get());
	cmd->SetPipelineState(dxc->GetPipelineState().Get());
}