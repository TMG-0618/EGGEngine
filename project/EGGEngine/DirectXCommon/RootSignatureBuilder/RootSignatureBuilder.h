// RootSignatureBuilder.h
#pragma once
#include <d3d12.h>
#include <wrl.h>
#include <vector>
#include <deque>
#include<string>

class RootSignatureBuilder
{
public:
	RootSignatureBuilder& AddCBV(UINT shaderRegister, D3D12_SHADER_VISIBILITY visibility);
	RootSignatureBuilder& AddSRV(UINT shaderRegister, D3D12_SHADER_VISIBILITY visibility);
	RootSignatureBuilder& AddUAV(UINT shaderRegister, D3D12_SHADER_VISIBILITY visibility);

	// 今回はテーブル1つにつきレンジ1個の単純な形のみサポート（Texture SRV用など）
	RootSignatureBuilder& AddDescriptorTable(
		D3D12_DESCRIPTOR_RANGE_TYPE rangeType,
		UINT baseShaderRegister,
		UINT numDescriptors,
		D3D12_SHADER_VISIBILITY visibility);

	RootSignatureBuilder& AddStaticSampler(const D3D12_STATIC_SAMPLER_DESC& sampler);
	RootSignatureBuilder& SetFlags(D3D12_ROOT_SIGNATURE_FLAGS flags);

	Microsoft::WRL::ComPtr<ID3D12RootSignature> Build(ID3D12Device* device, const std::string& debugName = "");

private:
	std::vector<D3D12_ROOT_PARAMETER> rootParameters_;
	std::vector<D3D12_STATIC_SAMPLER_DESC> staticSamplers_;

	// D3D12_ROOT_PARAMETER::DescriptorTable はレンジ配列へのポインタを保持するため、
	// push_backで再配置されない安定したストレージとしてdequeを使う
	std::deque<D3D12_DESCRIPTOR_RANGE> descriptorRanges_;

	D3D12_ROOT_SIGNATURE_FLAGS flags_ = D3D12_ROOT_SIGNATURE_FLAG_NONE;
};