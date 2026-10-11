#include "Model.h"
#include "d3dx12.h"   // UpdateSubresources など(DirectXCommon.h からは外したので直接インクルード)
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/TextureManager/TextureManager.h"
#include"EGGEngine/Camera/Camera.h"
#include"EGGEngine/WorldTransform/WorldTransform.h"
#include <cassert>
#include <fstream>
#include <sstream>

namespace EGGEngine {

	D3D12_GPU_DESCRIPTOR_HANDLE Model::dummyTextureSrvHandleGPU_ = {};
	Microsoft::WRL::ComPtr<ID3D12Resource> Model::dummyTextureResource_;
	bool Model::dummyTextureInitialized_ = false;

	bool Model::blendPipelinesInitialized_ = false;
	std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, static_cast<size_t>(Model::BlendMode::kCount)> Model::blendPipelineStates_;

	Model::~Model() {
		// Map済みリソースを Unmap してから解放する
		// (Unmap なしで解放するとリークチェッカーが反応する場合がある)
		if (materialResource_) materialResource_->Unmap(0, nullptr);
		if (cubeVertexResource_) cubeVertexResource_->Unmap(0, nullptr);

		// 頂点バッファも Unmap
		for (auto& vb : vertexResources_) {
			if (vb) vb->Unmap(0, nullptr);
		}
	}

	// ============================================================
	// 静的ファクトリメソッド
	// ============================================================
	std::unique_ptr<Model> Model::Create() {
		std::unique_ptr<Model> model = std::unique_ptr<Model>(new Model());
		// 定数バッファだけ事前に確保しておく (Draw 内の遅延生成でも動くが明示的に用意)
		auto* dx = DirectXCommon::GetInstance();

		model->materialResource_ = dx->CreateBufferResource(sizeof(Material));
		model->materialResource_->SetName(L"ModelMaterialConstBuffer");
		model->materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&model->materialData_));
		model->materialData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
		model->materialData_->enableLighting = true;
		model->materialData_->uvTransform = Matrix4x4::MakeIdentity();

		return model;
	}

	std::unique_ptr<Model> Model::CreateFromOBJ(const std::string& filename, const std::string& directoryPath) {
		std::unique_ptr<Model> model = std::unique_ptr<Model>(new Model());
		model->CreateObject(filename, directoryPath);
		return model;
	}

	ID3D12PipelineState* Model::GetBlendPipelineState(BlendMode mode) {
		if (!blendPipelinesInitialized_) {
			InitializeBlendPipelines();
			blendPipelinesInitialized_ = true;
		}
		return blendPipelineStates_[static_cast<size_t>(mode)].Get();
	}

	void Model::StaticFinalize() {
		dummyTextureResource_.Reset();
		dummyTextureSrvHandleGPU_ = {};
		dummyTextureInitialized_ = false;

		for (auto& pso : blendPipelineStates_) {
			pso.Reset();
		}
		blendPipelinesInitialized_ = false;
	}

	// ============================================================
	// 静的メソッド
	// ============================================================
	void Model::PreDraw() {

	}
	void Model::PostDraw() {

	}

	// ============================================================
	// CreateObject
	// ============================================================
	void Model::CreateObject(const std::string& filename, const std::string& directoryPath)
	{
		modelData_ = LoadObjFile(directoryPath, filename);

		bool first = true;
		for (auto& mesh : modelData_.meshes) for (auto& v : mesh.vertices) {
			const Vector3 p{ v.position.x, v.position.y, v.position.z };
			if (first) { boundsMin_ = boundsMax_ = p; first = false; continue; }
			boundsMin_ = { (std::min)(boundsMin_.x,p.x), (std::min)(boundsMin_.y,p.y), (std::min)(boundsMin_.z,p.z) };
			boundsMax_ = { (std::max)(boundsMax_.x,p.x), (std::max)(boundsMax_.y,p.y), (std::max)(boundsMax_.z,p.z) };
		}

		// --- 頂点バッファ生成 ---
		for (auto& mesh : modelData_.meshes) {
			size_t size = sizeof(VertexData) * mesh.vertices.size();
			auto vb = DirectXCommon::GetInstance()->CreateBufferResource(size);
			vb->SetName(L"ModelVertexBuffer");

			VertexData* mapped = nullptr;
			vb->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
			std::memcpy(mapped, mesh.vertices.data(), size);

			D3D12_VERTEX_BUFFER_VIEW view{};
			view.BufferLocation = vb->GetGPUVirtualAddress();
			view.SizeInBytes = UINT(size);
			view.StrideInBytes = sizeof(VertexData);

			vertexResources_.push_back(vb);
			vertexBufferViews_.push_back(view);
		}

		// --- マテリアル定数バッファ ---
		materialResource_ = DirectXCommon::GetInstance()->CreateBufferResource(sizeof(Material));
		materialResource_->SetName(L"ModelMaterialConstBuffer");
		materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));
		materialData_->color = modelData_.meshes.back().material.color;
		materialData_->enableLighting = true;
		materialData_->uvTransform = Matrix4x4::MakeIdentity();

		// --- テクスチャ ---
		const std::string& texPath = modelData_.meshes.back().material.textureFilePath;
		if (!texPath.empty()) {
			uint32_t handle = TextureManager::Load(texPath);
			textureSrvHandleGPU_ = TextureManager::GetInstance()->GetGPUSRVHandle(handle);
		}

		if (texPath.empty()) {
			if (!dummyTextureInitialized_) {
				InitializeDummyTexture();
				dummyTextureInitialized_ = true;
			}

			textureSrvHandleGPU_ = dummyTextureSrvHandleGPU_;
		}
	}

	// ============================================================
	// InitializeBlendPipelines
	// DirectXCommon の既定パイプラインと RootSignature/InputLayout/シェーダは同じで
	// BlendState だけ差し替えた PSO を BlendMode::kCount 種類ぶん作る。
	// ============================================================
	void Model::InitializeBlendPipelines()
	{
		auto* dx = DirectXCommon::GetInstance();
		auto  device = dx->GetDevice();

		// --- InputLayout (DirectXCommon::InitializePipeline() と同一) ---
		D3D12_INPUT_ELEMENT_DESC inputElements[3]{};
		inputElements[0] = { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
		inputElements[1] = { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
		inputElements[2] = { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
		D3D12_INPUT_LAYOUT_DESC inputLayout{ inputElements, _countof(inputElements) };

		// --- シェーダ (DirectXCommonが使っているものと同じファイルを再コンパイル) ---
		auto vs = dx->CompileShader(L"resources/Shader/Object3D.VS.hlsl", L"vs_6_0");
		auto ps = dx->CompileShader(L"resources/Shader/Object3D.PS.hlsl", L"ps_6_0");

		D3D12_RASTERIZER_DESC rasterDesc{};
		rasterDesc.CullMode = D3D12_CULL_MODE_BACK;
		rasterDesc.FillMode = D3D12_FILL_MODE_SOLID;

		D3D12_DEPTH_STENCIL_DESC dsDesc{};
		dsDesc.DepthEnable = true;
		dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
		dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;

		D3D12_GRAPHICS_PIPELINE_STATE_DESC baseDesc{};
		baseDesc.pRootSignature = dx->GetObject3DPipeline().rootSignature.Get();
		baseDesc.InputLayout = inputLayout;
		baseDesc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
		baseDesc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
		baseDesc.RasterizerState = rasterDesc;
		baseDesc.NumRenderTargets = 1;
		baseDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB; // DirectXCommon::rtvFormat_ と同じ
		baseDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		baseDesc.SampleDesc.Count = 1;
		baseDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
		baseDesc.DepthStencilState = dsDesc;
		baseDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

		for (size_t i = 0; i < static_cast<size_t>(BlendMode::kCount); ++i) {

			D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = baseDesc;

			auto& rt = desc.BlendState.RenderTarget[0];
			rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

			switch (static_cast<BlendMode>(i)) {

			case BlendMode::kNone:

				rt.BlendEnable = FALSE;
				desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
				break;


			case BlendMode::kNormal:

				rt.BlendEnable = TRUE;
				rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
				rt.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
				rt.BlendOp = D3D12_BLEND_OP_ADD;
				rt.SrcBlendAlpha = D3D12_BLEND_ONE;
				rt.DestBlendAlpha = D3D12_BLEND_ZERO;
				rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
				desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
				break;


			case BlendMode::kAdd:

				rt.BlendEnable = TRUE;
				rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
				rt.DestBlend = D3D12_BLEND_ONE;
				rt.BlendOp = D3D12_BLEND_OP_ADD;
				rt.SrcBlendAlpha = D3D12_BLEND_ONE;
				rt.DestBlendAlpha = D3D12_BLEND_ZERO;
				rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
				desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
				break;


			case BlendMode::kSubtract:

				rt.BlendEnable = TRUE;
				rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
				rt.DestBlend = D3D12_BLEND_ONE;
				rt.BlendOp = D3D12_BLEND_OP_REV_SUBTRACT;
				rt.SrcBlendAlpha = D3D12_BLEND_ONE;
				rt.DestBlendAlpha = D3D12_BLEND_ZERO;
				rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
				desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
				break;


			case BlendMode::kMultiply:

				rt.BlendEnable = TRUE;
				rt.SrcBlend = D3D12_BLEND_ZERO;
				rt.DestBlend = D3D12_BLEND_SRC_COLOR;
				rt.BlendOp = D3D12_BLEND_OP_ADD;
				rt.SrcBlendAlpha = D3D12_BLEND_ONE;
				rt.DestBlendAlpha = D3D12_BLEND_ZERO;
				rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
				desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
				break;


			case BlendMode::kScreen:

				rt.BlendEnable = TRUE;
				rt.SrcBlend = D3D12_BLEND_INV_DEST_COLOR;
				rt.DestBlend = D3D12_BLEND_ONE;
				rt.BlendOp = D3D12_BLEND_OP_ADD;
				rt.SrcBlendAlpha = D3D12_BLEND_ONE;
				rt.DestBlendAlpha = D3D12_BLEND_ZERO;
				rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
				desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
				break;

			default:
				break;
			}

			HRESULT hr = device->CreateGraphicsPipelineState(
				&desc,
				IID_PPV_ARGS(&blendPipelineStates_[i])
			);

			assert(SUCCEEDED(hr));
		}
	}

	// ============================================================
	// Draw
	// ============================================================
	void Model::Draw(const WorldTransform& worldTransform, const Camera& camera, const Light& light) {
		DrawMeshes(worldTransform, camera, light, textureSrvHandleGPU_);
	}

	// ============================================================
	// Draw (テクスチャハンドル指定・立方体)
	// ============================================================
	void Model::Draw(const WorldTransform& worldTransform,
		const Camera& camera,
		uint32_t textureHandle,
		const Light& light,
		float halfExtent)
	{
		if (!blendPipelinesInitialized_) {
			InitializeBlendPipelines();
			blendPipelinesInitialized_ = true;
		}

		// --- 定数バッファが未生成なら作る (CreateObject() なしで使えるよう) ---
		// WVP用バッファの遅延生成は不要になった (World/ViewProjectionはWorldTransform/Camera側が保持)
		if (!materialResource_) {
			materialResource_ = DirectXCommon::GetInstance()->CreateBufferResource(sizeof(Material));
			materialResource_->SetName(L"ModelMaterialConstBuffer");
			materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));
			materialData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
			materialData_->enableLighting = true;
			materialData_->uvTransform = Matrix4x4::MakeIdentity();
		}

		// --- 立方体頂点バッファ (halfExtent が変わったら再生成) ---
		if (!cubeVertexResource_ || cubeHalfExtent_ != halfExtent) {
			const float h = halfExtent;

			// 各面: 左手座標系、時計回り (DirectX 既定)
			// pos(x,y,z,1), uv(u,v), normal(nx,ny,nz)
			const VertexData verts[36] = {
				// +Y (上面)
				{{ -h, h,  h, 1}, {0,0}, { 0, 1, 0}},
				{{  h, h,  h, 1}, {1,0}, { 0, 1, 0}},
				{{  h, h, -h, 1}, {1,1}, { 0, 1, 0}},
				{{ -h, h,  h, 1}, {0,0}, { 0, 1, 0}},
				{{  h, h, -h, 1}, {1,1}, { 0, 1, 0}},
				{{ -h, h, -h, 1}, {0,1}, { 0, 1, 0}},
				// -Y (下面)
				{{ -h,-h, -h, 1}, {0,0}, { 0,-1, 0}},
				{{  h,-h, -h, 1}, {1,0}, { 0,-1, 0}},
				{{  h,-h,  h, 1}, {1,1}, { 0,-1, 0}},
				{{ -h,-h, -h, 1}, {0,0}, { 0,-1, 0}},
				{{  h,-h,  h, 1}, {1,1}, { 0,-1, 0}},
				{{ -h,-h,  h, 1}, {0,1}, { 0,-1, 0}},
				// +Z (前面)
				{{ -h, -h, h, 1}, {0,1}, { 0, 0, 1}},
				{{  h, -h, h, 1}, {1,1}, { 0, 0, 1}},
				{{  h,  h, h, 1}, {1,0}, { 0, 0, 1}},
				{{ -h, -h, h, 1}, {0,1}, { 0, 0, 1}},
				{{  h,  h, h, 1}, {1,0}, { 0, 0, 1}},
				{{ -h,  h, h, 1}, {0,0}, { 0, 0, 1}},
				// -Z (後面)
				{{  h, -h,-h, 1}, {0,1}, { 0, 0,-1}},
				{{ -h, -h,-h, 1}, {1,1}, { 0, 0,-1}},
				{{ -h,  h,-h, 1}, {1,0}, { 0, 0,-1}},
				{{  h, -h,-h, 1}, {0,1}, { 0, 0,-1}},
				{{ -h,  h,-h, 1}, {1,0}, { 0, 0,-1}},
				{{  h,  h,-h, 1}, {0,0}, { 0, 0,-1}},
				// +X (右面)
				{{ h, -h,  h, 1}, {0,1}, { 1, 0, 0}},
				{{ h, -h, -h, 1}, {1,1}, { 1, 0, 0}},
				{{ h,  h, -h, 1}, {1,0}, { 1, 0, 0}},
				{{ h, -h,  h, 1}, {0,1}, { 1, 0, 0}},
				{{ h,  h, -h, 1}, {1,0}, { 1, 0, 0}},
				{{ h,  h,  h, 1}, {0,0}, { 1, 0, 0}},
				// -X (左面)
				{{-h, -h, -h, 1}, {0,1}, {-1, 0, 0}},
				{{-h, -h,  h, 1}, {1,1}, {-1, 0, 0}},
				{{-h,  h,  h, 1}, {1,0}, {-1, 0, 0}},
				{{-h, -h, -h, 1}, {0,1}, {-1, 0, 0}},
				{{-h,  h,  h, 1}, {1,0}, {-1, 0, 0}},
				{{-h,  h, -h, 1}, {0,0}, {-1, 0, 0}},
			};

			constexpr size_t kVertexCount = 36;
			const size_t size = sizeof(VertexData) * kVertexCount;

			cubeVertexResource_ = DirectXCommon::GetInstance()->CreateBufferResource(size);
			cubeVertexResource_->SetName(L"ModelVertexBuffer");
			VertexData* mapped = nullptr;
			cubeVertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
			std::memcpy(mapped, verts, size);

			cubeVertexBufferView_.BufferLocation = cubeVertexResource_->GetGPUVirtualAddress();
			cubeVertexBufferView_.SizeInBytes = UINT(size);
			cubeVertexBufferView_.StrideInBytes = sizeof(VertexData);

			cubeHalfExtent_ = halfExtent;
		}

		// --- 描画 ---
		auto* dx = DirectXCommon::GetInstance();
		auto  cmd = dx->GetCommandList();

		cmd->SetGraphicsRootSignature(dx->GetObject3DPipeline().rootSignature.Get());
		// ブレンドモード別のPSOに切り替える (RootSignatureは共通なので変更不要)
		cmd->SetPipelineState(blendPipelineStates_[static_cast<size_t>(blendMode_)].Get());

		D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle =
			TextureManager::GetInstance()->GetGPUSRVHandle(textureHandle);

		cmd->SetGraphicsRootConstantBufferView(0, materialResource_->GetGPUVirtualAddress());
		cmd->SetGraphicsRootConstantBufferView(1, worldTransform.GetConstBuffer()->GetGPUVirtualAddress());
		cmd->SetGraphicsRootDescriptorTable(2, gpuHandle);
		cmd->SetGraphicsRootConstantBufferView(3, light.GetConstBuffer()->GetGPUVirtualAddress());
		cmd->SetGraphicsRootConstantBufferView(4, camera.GetConstBuffer()->GetGPUVirtualAddress());

		cmd->IASetVertexBuffers(0, 1, &cubeVertexBufferView_);
		cmd->DrawInstanced(36, 1, 0, 0);

		// 既定のPSOに戻す
		cmd->SetPipelineState(dx->GetObject3DPipeline().pipelineState.Get());
	}

	void Model::DrawWithTexture(const WorldTransform& worldTransform,
		const Camera& camera, const Light& light, uint32_t textureHandle)
	{
		D3D12_GPU_DESCRIPTOR_HANDLE handle =
			TextureManager::GetInstance()->GetGPUSRVHandle(textureHandle);
		DrawMeshes(worldTransform, camera, light, handle);
	}

	void Model::DrawMeshes(const WorldTransform& worldTransform, const Camera& camera,
		const Light& light, D3D12_GPU_DESCRIPTOR_HANDLE srvHandle)
	{
		assert(materialResource_ && "CreateFromOBJ で作ったモデルで呼ぶこと");
		DrawMeshesInternal(worldTransform, camera, light, srvHandle, materialResource_->GetGPUVirtualAddress());
	}

	void Model::DrawWithMaterial(const WorldTransform& worldTransform, const Camera& camera,
		const Light& light, D3D12_GPU_VIRTUAL_ADDRESS materialAddress)
	{
		DrawMeshesInternal(worldTransform, camera, light, textureSrvHandleGPU_, materialAddress);
	}

	void Model::DrawWithMaterial(const WorldTransform& worldTransform, const Camera& camera,
		const Light& light, D3D12_GPU_VIRTUAL_ADDRESS materialAddress, uint32_t textureHandle)
	{
		D3D12_GPU_DESCRIPTOR_HANDLE handle =
			TextureManager::GetInstance()->GetGPUSRVHandle(textureHandle);
		DrawMeshesInternal(worldTransform, camera, light, handle, materialAddress);
	}

	void Model::DrawMeshesInternal(const WorldTransform& worldTransform, const Camera& camera,
		const Light& light, D3D12_GPU_DESCRIPTOR_HANDLE srvHandle, D3D12_GPU_VIRTUAL_ADDRESS materialAddress)
	{
		if (!blendPipelinesInitialized_) {
			InitializeBlendPipelines();
			blendPipelinesInitialized_ = true;
		}

		auto* dx = DirectXCommon::GetInstance();
		auto  cmd = dx->GetCommandList();

		cmd->SetGraphicsRootSignature(dx->GetObject3DPipeline().rootSignature.Get());
		cmd->SetPipelineState(blendPipelineStates_[static_cast<size_t>(blendMode_)].Get());

		cmd->SetGraphicsRootConstantBufferView(0, materialAddress);   // 色・UV 変換 (モデルのもの or オブジェクトのもの)
		cmd->SetGraphicsRootConstantBufferView(1, worldTransform.GetConstBuffer()->GetGPUVirtualAddress());
		cmd->SetGraphicsRootDescriptorTable(2, srvHandle);   // ← ここだけ差し替え
		cmd->SetGraphicsRootConstantBufferView(3, light.GetConstBuffer()->GetGPUVirtualAddress());
		cmd->SetGraphicsRootConstantBufferView(4, camera.GetConstBuffer()->GetGPUVirtualAddress());

		for (size_t i = 0; i < modelData_.meshes.size(); ++i) {
			cmd->IASetVertexBuffers(0, 1, &vertexBufferViews_[i]);
			cmd->DrawInstanced(UINT(modelData_.meshes[i].vertices.size()), 1, 0, 0);
		}

		cmd->SetPipelineState(dx->GetObject3DPipeline().pipelineState.Get());
	}

	ModelData Model::LoadObjFile(const std::string& directoryPath, const std::string& filename) {
		ModelData modelData;
		std::vector<Vector4> positions;
		std::vector<Vector3> normals;
		std::vector<Vector2> texcoords;
		std::string line;
		std::map<std::string, MaterialData> materials;
		std::string currentMaterialName;

		std::ifstream file(directoryPath + "/" + filename);
		assert(file.is_open());

		modelData.meshes.push_back(MeshData{});

		while (std::getline(file, line)) {
			std::string identifier;
			std::istringstream s(line);
			s >> identifier;

			if (identifier == "v") {
				Vector4 p; s >> p.x >> p.y >> p.z; p.w = 1.0f; p.x *= -1.0f;
				positions.push_back(p);
			} else if (identifier == "vt") {
				Vector2 tc; s >> tc.x >> tc.y; tc.y = 1.0f - tc.y;
				texcoords.push_back(tc);
			} else if (identifier == "vn") {
				Vector3 n; s >> n.x >> n.y >> n.z; n.x *= -1.0f;
				normals.push_back(n);
			} else if (identifier == "o" || identifier == "g") {
				if (!modelData.meshes.back().vertices.empty())
					modelData.meshes.push_back(MeshData{});
			} else if (identifier == "usemtl") {
				s >> currentMaterialName;
				if (materials.count(currentMaterialName))
					modelData.meshes.back().material = materials[currentMaterialName];
			} else if (identifier == "mtllib") {
				std::string matFile; s >> matFile;
				materials = LoadMaterialTemplateFile(directoryPath, matFile);
			} else if (identifier == "f") {
				VertexData triangle[3];
				for (int32_t fv = 0; fv < 3; ++fv) {
					std::string vdef; s >> vdef;
					std::istringstream v(vdef);
					uint32_t idx[3]{};
					for (int32_t el = 0; el < 3; ++el) {

						std::string i;

						if (std::getline(v, i, '/')) {

							if (!i.empty()) {
								idx[el] = std::stoi(i);
							} else {
								idx[el] = 0;
							}

						} else {
							idx[el] = 0;
						}
					}
					VertexData vertex{};

					vertex.position = positions[idx[0] - 1];

					if (idx[1] != 0) {
						vertex.texcoord = texcoords[idx[1] - 1];
					} else {
						vertex.texcoord = { 0.0f, 0.0f };
					}

					if (idx[2] != 0) {
						vertex.normal = normals[idx[2] - 1];
					} else {
						vertex.normal = { 0.0f, 1.0f, 0.0f };
					}

					triangle[fv] = vertex;
				}
				// 頂点順反転 (右手→左手座標系)
				modelData.meshes.back().vertices.push_back(triangle[2]);
				modelData.meshes.back().vertices.push_back(triangle[1]);
				modelData.meshes.back().vertices.push_back(triangle[0]);
			}
		}
		return modelData;
	}

	std::map<std::string, MaterialData> Model::LoadMaterialTemplateFile(
		const std::string& directoryPath, const std::string& filename)
	{
		std::map<std::string, MaterialData> materials;
		std::string currentName, line;
		std::ifstream file(directoryPath + "/" + filename);
		assert(file.is_open());

		while (std::getline(file, line)) {
			std::string id; std::istringstream s(line); s >> id;
			if (id == "newmtl") {
				s >> currentName;
				materials[currentName].color = { 1.0f,1.0f,1.0f,1.0f };
			} else if (id == "map_Kd") {
				materials[currentName].uvOffset = { 0.0f,0.0f };
				materials[currentName].uvScale = { 1.0f,1.0f };
				std::string token;
				while (s >> token) {
					if (token == "-o") { s >> materials[currentName].uvOffset.x >> materials[currentName].uvOffset.y; float d; s >> d; } else if (token == "-s") { s >> materials[currentName].uvScale.x >> materials[currentName].uvScale.y; float d; s >> d; } else materials[currentName].textureFilePath = directoryPath + "/" + token;
				}
			} else if (id == "Kd") {
				s >> materials[currentName].color.x >> materials[currentName].color.y >> materials[currentName].color.z;
				materials[currentName].color.w = 1.0f;
			}
		}
		return materials;
	}

	void Model::SetColor(const Vector4& color) {
		assert(materialData_); // CreateObject() 前に呼ぶと落ちる
		materialData_->color = color;
	}

	void Model::InitializeDummyTexture()
	{
		auto* dx = DirectXCommon::GetInstance();

		D3D12_HEAP_PROPERTIES defaultHeap{};
		defaultHeap.Type = D3D12_HEAP_TYPE_DEFAULT;

		D3D12_RESOURCE_DESC texDesc{};
		texDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
		texDesc.Width = 1;
		texDesc.Height = 1;
		texDesc.DepthOrArraySize = 1;
		texDesc.MipLevels = 1;
		texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		texDesc.SampleDesc.Count = 1;
		texDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;

		HRESULT hr = dx->GetDevice()->CreateCommittedResource(
			&defaultHeap,
			D3D12_HEAP_FLAG_NONE,
			&texDesc,
			D3D12_RESOURCE_STATE_COPY_DEST,   // コピー先として作成
			nullptr,
			IID_PPV_ARGS(&dummyTextureResource_));
		assert(SUCCEEDED(hr));

		// --- UPLOAD ヒープに白ピクセルデータを用意 ---
		// GetRequiredIntermediateSize で必要サイズを取得
		UINT64 uploadSize = 0;
		dx->GetDevice()->GetCopyableFootprints(&texDesc, 0, 1, 0, nullptr, nullptr, nullptr, &uploadSize);

		D3D12_HEAP_PROPERTIES uploadHeap{};
		uploadHeap.Type = D3D12_HEAP_TYPE_UPLOAD;

		D3D12_RESOURCE_DESC uploadDesc{};
		uploadDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
		uploadDesc.Width = uploadSize;
		uploadDesc.Height = 1;
		uploadDesc.DepthOrArraySize = 1;
		uploadDesc.MipLevels = 1;
		uploadDesc.SampleDesc.Count = 1;
		uploadDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

		Microsoft::WRL::ComPtr<ID3D12Resource> uploadResource;
		hr = dx->GetDevice()->CreateCommittedResource(
			&uploadHeap,
			D3D12_HEAP_FLAG_NONE,
			&uploadDesc,
			D3D12_RESOURCE_STATE_GENERIC_READ,
			nullptr,
			IID_PPV_ARGS(&uploadResource));
		assert(SUCCEEDED(hr));

		// 白ピクセル (R=255, G=255, B=255, A=255) を書き込む
		uint8_t whitePixel[4] = { 255, 255, 255, 255 };
		D3D12_SUBRESOURCE_DATA subresource{};
		subresource.pData = whitePixel;
		subresource.RowPitch = 4;
		subresource.SlicePitch = 4;

		// コマンドリストにコピーコマンドを積む
		auto cmd = dx->GetCommandList();
		UpdateSubresources(cmd.Get(), dummyTextureResource_.Get(), uploadResource.Get(),
			0, 0, 1, &subresource);

		// COPY_DEST → PIXEL_SHADER_RESOURCE にバリア
		D3D12_RESOURCE_BARRIER barrier{};
		barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barrier.Transition.pResource = dummyTextureResource_.Get();
		barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		cmd->ResourceBarrier(1, &barrier);

		// GPU に即時実行させて完了を待つ (uploadResource の生存を保証)
		dx->ExecuteCommandsImmediately();
		// uploadResource はここでスコープを抜けて自動解放される

		// --- SRV を登録 ---
		dummyTextureSrvHandleGPU_ = dx->AllocateSRV(
			dummyTextureResource_, DXGI_FORMAT_R8G8B8A8_UNORM);
	}

	void Model::SetUVTransform(
		const Vector2& scale,
		float rotate,
		const Vector2& translate)
	{
		uvScale_ = scale;
		uvRotate_ = rotate;
		uvTranslate_ = translate;

		Matrix4x4 uvMatrix =
			Matrix4x4::MakeAffinMatrix(
				{ scale.x, scale.y, 1.0f },
				{ 0.0f,0.0f,rotate },
				{ translate.x,translate.y,0.0f });

		materialData_->uvTransform = uvMatrix;
	}
}
