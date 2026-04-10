#include "Model.h"
#include <cassert>

void Model::Initialize(ID3D12Device* device) {
	vertexResource_ = CreateBufferResource(device, sizeof(Vector4) * 3);

	// 2. 頂点バッファビュー(VBV)の設定
	vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
	vertexBufferView_.SizeInBytes = sizeof(Vector4) * 3;
	vertexBufferView_.StrideInBytes = sizeof(Vector4);

	// 3. 頂点データの書き込み (Map)
	Vector4* vertexData = nullptr;
	vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData));
	materialResource_ = CreateBufferResource(device, sizeof(Vector4));
	materialData_ = nullptr;
	materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));

	*materialData_ = Vector4(1.0f, 0.0f, 0.0f, 1.0f);

	wvpResource_ = CreateBufferResource(device, sizeof(Matrix4x4));
	wvpResource_->Map(0, nullptr, reinterpret_cast<void**>(&wvpData));
	*wvpData = Matrix4x4::MakeIdentity();

	// 三角形の頂点座標
	vertexData[0] = { -0.5f, -0.5f, 0.0f, 1.0f };
	vertexData[1] = { 0.0f,  0.5f, 0.0f, 1.0f };
	vertexData[2] = { 0.5f, -0.5f, 0.0f, 1.0f };

	transform_.scale = { 1.0f,1.0f,1.0f };
	transform_.rotate = { 0.0f,0.0f,0.0f };
	transform_.translate = { 0.0f,0.0f,0.0f };

	// MapしたらUnmapしなくてもいい（UPLOADヒープの場合）
}

void Model::Draw(ID3D12GraphicsCommandList* commandList) {
	// VBVをセットして描画
	commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);
	commandList->DrawInstanced(3, 1, 0, 0);
}

ID3D12Resource* Model::CreateBufferResource(ID3D12Device* device, size_t sizeInBytes) {
	assert(device != nullptr);
	// 1. ヒーププロパティの設定
	D3D12_HEAP_PROPERTIES uploadHeapProperties{};
	uploadHeapProperties.Type = D3D12_HEAP_TYPE_UPLOAD; // CPUから書き込むのでUPLOAD

	// 2. リソースの設定
	D3D12_RESOURCE_DESC resourceDesc{};
	resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	resourceDesc.Width = sizeInBytes; // バッファのサイズ
	resourceDesc.Height = 1;
	resourceDesc.DepthOrArraySize = 1;
	resourceDesc.MipLevels = 1;
	resourceDesc.SampleDesc.Count = 1;
	resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	// 3. リソースの作成
	ID3D12Resource* resource;
	HRESULT hr = device->CreateCommittedResource(
		&uploadHeapProperties, D3D12_HEAP_FLAG_NONE,
		&resourceDesc, D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr, IID_PPV_ARGS(&resource));

	assert(SUCCEEDED(hr));
	return resource;

}

void Model::RotationY(float rotationSpeed) {
	transform_.rotate.y += rotationSpeed;

	Matrix4x4 worldMatrix = Matrix4x4::MakeAffinMatrix(transform_.scale, transform_.rotate, transform_.translate);
	*wvpData = worldMatrix;


}