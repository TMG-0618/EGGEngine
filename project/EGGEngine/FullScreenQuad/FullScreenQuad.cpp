#include "FullscreenQuad.h"

#include "EGGEngine/DirectXCommon/DirectXCommon.h"

using namespace EGGEngine;

FullscreenQuad::~FullscreenQuad()
{
	if (vertexResource_)
	{
		vertexResource_->Unmap(0, nullptr);
	}
}

void FullscreenQuad::Initialize()
{
	CreateVertexBuffer();
}

void FullscreenQuad::CreateVertexBuffer()
{
	auto* dx = DirectXCommon::GetInstance();

	vertexResource_ = dx->CreateBufferResource(sizeof(Vertex) * 4);
	vertexResource_->SetName(L"FullscreenQuadVertexBuffer");

	vertexResource_->Map(
		0,
		nullptr,
		reinterpret_cast<void**>(&vertexData_));

	// 左上
	vertexData_[0].position = { -1.0f,  1.0f, 0.0f, 1.0f };
	vertexData_[0].uv = { 0.0f, 0.0f };

	// 右上
	vertexData_[1].position = { 1.0f,  1.0f, 0.0f, 1.0f };
	vertexData_[1].uv = { 1.0f, 0.0f };

	// 左下
	vertexData_[2].position = { -1.0f, -1.0f, 0.0f, 1.0f };
	vertexData_[2].uv = { 0.0f, 1.0f };

	// 右下
	vertexData_[3].position = { 1.0f, -1.0f, 0.0f, 1.0f };
	vertexData_[3].uv = { 1.0f, 1.0f };

	vbView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
	vbView_.SizeInBytes = sizeof(Vertex) * 4;
	vbView_.StrideInBytes = sizeof(Vertex);
}

void FullscreenQuad::Draw(D3D12_GPU_DESCRIPTOR_HANDLE texture)
{
	auto* dx = DirectXCommon::GetInstance();
	auto cmd = dx->GetCommandList();

	// 頂点バッファ
	cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
	cmd->IASetVertexBuffers(0, 1, &vbView_);

	// t0 にテクスチャをセット
	cmd->SetGraphicsRootDescriptorTable(0, texture);

	// フルスクリーンクアッド描画
	cmd->DrawInstanced(4, 1, 0, 0);
}

void FullscreenQuad::Finalize()
{
	if (vertexResource_)
	{
		vertexResource_->Unmap(0, nullptr);
	}

	vertexData_ = nullptr;

	vertexResource_.Reset();
}