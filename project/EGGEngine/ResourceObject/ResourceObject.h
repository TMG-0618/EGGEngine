#pragma once
#include<d3d12.h>
#include<utility>
#include<wrl.h>

class ResourceObject {

public:

	// resource の持ち主になる (参照カウントは増やさない。解放は ComPtr がデストラクタで自動で行う)
	explicit ResourceObject(ID3D12Resource* resource) {
		resource_.Attach(resource);
	}
	explicit ResourceObject(Microsoft::WRL::ComPtr<ID3D12Resource> resource)
		: resource_(std::move(resource))
	{}

	ID3D12Resource* Get() { return resource_.Get(); }

private:
	Microsoft::WRL::ComPtr<ID3D12Resource> resource_;
};

