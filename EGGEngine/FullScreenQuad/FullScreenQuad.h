#pragma once
#include <wrl.h>
#include <d3d12.h>
#include"EGGEngine/Math/Vector/Vector4/Vector4.h"
#include"EGGEngine/Math/Vector/Vector2/Vector2.h"

namespace EGGEngine
{

	class FullscreenQuad
	{
	public:

		FullscreenQuad() = default;
		~FullscreenQuad();

		void Initialize();

		void Finalize();

		void Draw(D3D12_GPU_DESCRIPTOR_HANDLE texture);
	private:

		struct Vertex
		{
			Vector4 position;
			Vector2 uv;
		};

	private:

		void CreateVertexBuffer();

	private:

		Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;

		Vertex* vertexData_ = nullptr;

		D3D12_VERTEX_BUFFER_VIEW vbView_{};

	};

}