// RootSignatureBuilder.cpp
#include "RootSignatureBuilder.h"
#include <cassert>
#include <Windows.h>

RootSignatureBuilder& RootSignatureBuilder::AddCBV(UINT shaderRegister, D3D12_SHADER_VISIBILITY visibility)
{
	D3D12_ROOT_PARAMETER param{};
	param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	param.ShaderVisibility = visibility;
	param.Descriptor.ShaderRegister = shaderRegister;
	rootParameters_.push_back(param);
	return *this;
}

RootSignatureBuilder& RootSignatureBuilder::AddSRV(UINT shaderRegister, D3D12_SHADER_VISIBILITY visibility)
{
	D3D12_ROOT_PARAMETER param{};
	param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
	param.ShaderVisibility = visibility;
	param.Descriptor.ShaderRegister = shaderRegister;
	rootParameters_.push_back(param);
	return *this;
}

RootSignatureBuilder& RootSignatureBuilder::AddUAV(UINT shaderRegister, D3D12_SHADER_VISIBILITY visibility)
{
	D3D12_ROOT_PARAMETER param{};
	param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
	param.ShaderVisibility = visibility;
	param.Descriptor.ShaderRegister = shaderRegister;
	rootParameters_.push_back(param);
	return *this;
}

RootSignatureBuilder& RootSignatureBuilder::AddDescriptorTable(
	D3D12_DESCRIPTOR_RANGE_TYPE rangeType,
	UINT baseShaderRegister,
	UINT numDescriptors,
	D3D12_SHADER_VISIBILITY visibility)
{
	D3D12_DESCRIPTOR_RANGE range{};
	range.RangeType = rangeType;
	range.BaseShaderRegister = baseShaderRegister;
	range.NumDescriptors = numDescriptors;
	range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

	descriptorRanges_.push_back(range); // dequeなのでこの後の要素追加でアドレスは変わらない
	const D3D12_DESCRIPTOR_RANGE* rangePtr = &descriptorRanges_.back();

	D3D12_ROOT_PARAMETER param{};
	param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
	param.ShaderVisibility = visibility;
	param.DescriptorTable.pDescriptorRanges = rangePtr;
	param.DescriptorTable.NumDescriptorRanges = 1;
	rootParameters_.push_back(param);
	return *this;
}

RootSignatureBuilder& RootSignatureBuilder::AddStaticSampler(const D3D12_STATIC_SAMPLER_DESC& sampler)
{
	staticSamplers_.push_back(sampler);
	return *this;
}

RootSignatureBuilder& RootSignatureBuilder::SetFlags(D3D12_ROOT_SIGNATURE_FLAGS flags)
{
	flags_ = flags;
	return *this;
}

Microsoft::WRL::ComPtr<ID3D12RootSignature> RootSignatureBuilder::Build(ID3D12Device* device, const std::string& debugName)
{
	D3D12_ROOT_SIGNATURE_DESC desc{};
	desc.Flags = flags_;
	desc.pParameters = rootParameters_.data();
	desc.NumParameters = static_cast<UINT>(rootParameters_.size());
	desc.pStaticSamplers = staticSamplers_.data();
	desc.NumStaticSamplers = static_cast<UINT>(staticSamplers_.size());

	Microsoft::WRL::ComPtr<ID3DBlob> sigBlob, errBlob;
	HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &errBlob);
	if (FAILED(hr)) {
		if (errBlob) {
			OutputDebugStringA(reinterpret_cast<char*>(errBlob->GetBufferPointer()));
		}
		assert(false);
	}

	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature;
	hr = device->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(), IID_PPV_ARGS(&rootSignature));
	assert(SUCCEEDED(hr));

	if (!debugName.empty()) {
		std::wstring wname(debugName.begin(), debugName.end());
		rootSignature->SetName(wname.c_str());
	}

	return rootSignature;
}