#include "Model.h"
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

	Model::~Model() {
		// Map済みリソースを Unmap してから解放する
		// (Unmap なしで解放するとリークチェッカーが反応する場合がある)
		if (wvpResource_)      wvpResource_->Unmap(0, nullptr);
		if (materialResource_) materialResource_->Unmap(0, nullptr);
		if (lightResource_)    lightResource_->Unmap(0, nullptr);
		if (cubeVertexResource_) cubeVertexResource_->Unmap(0, nullptr);

		// 頂点バッファも Unmap
		for (auto& vb : vertexResources_) {
			if (vb) vb->Unmap(0, nullptr);
		}
	}

	// ============================================================
	// 静的ファクトリメソッド
	// ============================================================
	Model* Model::Create() {
		Model* model = new Model();
		// 定数バッファだけ事前に確保しておく (Draw 内の遅延生成でも動くが明示的に用意)
		auto* dx = DirectXCommon::GetInstance();

		model->wvpResource_ = dx->CreateBufferResource(sizeof(TransformationMatrix));
		model->wvpResource_->Map(0, nullptr, reinterpret_cast<void**>(&model->wvpData_));
		model->wvpData_->WVP = Matrix4x4::MakeIdentity();
		model->wvpData_->World = Matrix4x4::MakeIdentity();

		model->materialResource_ = dx->CreateBufferResource(sizeof(Material));
		model->materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&model->materialData_));
		model->materialData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
		model->materialData_->enableLighting = true;
		model->materialData_->uvTransform = Matrix4x4::MakeIdentity();

		model->lightResource_ = dx->CreateBufferResource(sizeof(DirectionalLight));
		model->lightResource_->Map(0, nullptr, reinterpret_cast<void**>(&model->lightData_));
		*model->lightData_ = DirectionalLight{};

		return model;
	}

	Model* Model::CreateFromOBJ(const std::string& filename) {
		Model* model = new Model();
		model->CreateObject(filename);
		return model;
	}

	void Model::StaticFinalize() {
		dummyTextureResource_.Reset();
		dummyTextureSrvHandleGPU_ = {};
		dummyTextureInitialized_ = false;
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
	void Model::CreateObject(const std::string& filename)
	{
		modelData_ = LoadObjFile("resources", filename);

		// --- 頂点バッファ生成 ---
		for (auto& mesh : modelData_.meshes) {
			size_t size = sizeof(VertexData) * mesh.vertices.size();
			auto vb = DirectXCommon::GetInstance()->CreateBufferResource(size);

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
		materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));
		materialData_->color = modelData_.meshes.back().material.color;
		materialData_->enableLighting = true;
		materialData_->uvTransform = Matrix4x4::MakeIdentity();

		// --- WVP定数バッファ ---
		wvpResource_ = DirectXCommon::GetInstance()->CreateBufferResource(sizeof(TransformationMatrix));
		wvpResource_->Map(0, nullptr, reinterpret_cast<void**>(&wvpData_));
		wvpData_->WVP = Matrix4x4::MakeIdentity();
		wvpData_->World = Matrix4x4::MakeIdentity();

		// --- 平行光源定数バッファ ---
		lightResource_ = DirectXCommon::GetInstance()->CreateBufferResource(sizeof(DirectionalLight));
		lightResource_->Map(0, nullptr, reinterpret_cast<void**>(&lightData_));
		*lightData_ = DirectionalLight{};

		// --- テクスチャ ---
		const std::string& texPath = modelData_.meshes.back().material.textureFilePath;
		if (!texPath.empty()) {
			uint32_t handle = TextureManager::Load(texPath);
			textureSrvHandleGPU_ = TextureManager::GetInstance()->GetGPUSRVHandle(handle);
		}

		if (texPath.empty()) {
			// テクスチャなしの場合はダミーを使う (既存ロジック流用)
			if (!dummyTextureInitialized_) {
				auto* dx = DirectXCommon::GetInstance();

				D3D12_HEAP_PROPERTIES heapProps{};
				heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

				D3D12_RESOURCE_DESC desc{};
				desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
				desc.Width = 1;
				desc.Height = 1;
				desc.DepthOrArraySize = 1;
				desc.MipLevels = 1;
				desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
				desc.SampleDesc.Count = 1;

				dx->GetDevice()->CreateCommittedResource(
					&heapProps,
					D3D12_HEAP_FLAG_NONE,
					&desc,
					D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
					nullptr,
					IID_PPV_ARGS(&dummyTextureResource_));

				dummyTextureSrvHandleGPU_ = dx->AllocateSRV(
					dummyTextureResource_, DXGI_FORMAT_R8G8B8A8_UNORM);

				dummyTextureInitialized_ = true;
			}
			textureSrvHandleGPU_ = dummyTextureSrvHandleGPU_;
		}
	}



	// ============================================================
	// Draw
	// ============================================================
	void Model::Draw(const WorldTransform& worldTransform, const Camera& camera, const DirectionalLight& light) {

		auto cmd = DirectXCommon::GetInstance()->GetCommandList();

		wvpData_->World = worldTransform.matWorld_;
		wvpData_->WVP = Matrix4x4::Multiply(worldTransform.matWorld_, camera.GetViewProjectionMatrix());

		// 光源更新
		*lightData_ = light;

		// 定数バッファをセット
		cmd->SetGraphicsRootConstantBufferView(0, materialResource_->GetGPUVirtualAddress());
		cmd->SetGraphicsRootConstantBufferView(1, wvpResource_->GetGPUVirtualAddress());
		cmd->SetGraphicsRootDescriptorTable(2, textureSrvHandleGPU_);
		cmd->SetGraphicsRootConstantBufferView(3, lightResource_->GetGPUVirtualAddress());

		// メッシュ毎に描画
		for (size_t i = 0; i < modelData_.meshes.size(); ++i) {
			cmd->IASetVertexBuffers(0, 1, &vertexBufferViews_[i]);
			cmd->DrawInstanced(UINT(modelData_.meshes[i].vertices.size()), 1, 0, 0);
		}
	}

	// ============================================================
	// Draw (テクスチャハンドル指定・立方体)
	// ============================================================
	void Model::Draw(const WorldTransform& worldTransform,
		const Camera& camera,
		uint32_t textureHandle,
		float halfExtent,
		const DirectionalLight& light)
	{
		// --- 定数バッファが未生成なら作る (CreateObject() なしで使えるよう) ---
		if (!wvpResource_) {
			wvpResource_ = DirectXCommon::GetInstance()->CreateBufferResource(sizeof(TransformationMatrix));
			wvpResource_->Map(0, nullptr, reinterpret_cast<void**>(&wvpData_));
			wvpData_->WVP = Matrix4x4::MakeIdentity();
			wvpData_->World = Matrix4x4::MakeIdentity();
		}
		if (!materialResource_) {
			materialResource_ = DirectXCommon::GetInstance()->CreateBufferResource(sizeof(Material));
			materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));
			materialData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
			materialData_->enableLighting = true;
			materialData_->uvTransform = Matrix4x4::MakeIdentity();
		}
		if (!lightResource_) {
			lightResource_ = DirectXCommon::GetInstance()->CreateBufferResource(sizeof(DirectionalLight));
			lightResource_->Map(0, nullptr, reinterpret_cast<void**>(&lightData_));
			*lightData_ = DirectionalLight{};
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
			VertexData* mapped = nullptr;
			cubeVertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
			std::memcpy(mapped, verts, size);

			cubeVertexBufferView_.BufferLocation = cubeVertexResource_->GetGPUVirtualAddress();
			cubeVertexBufferView_.SizeInBytes = UINT(size);
			cubeVertexBufferView_.StrideInBytes = sizeof(VertexData);

			cubeHalfExtent_ = halfExtent;
		}

		// --- 定数バッファ更新 ---
		wvpData_->World = worldTransform.matWorld_;
		wvpData_->WVP = Matrix4x4::Multiply(worldTransform.matWorld_, camera.GetViewProjectionMatrix());
		*lightData_ = light;

		// --- 描画 ---
		auto  cmd = DirectXCommon::GetInstance()->GetCommandList();

		D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle =
			TextureManager::GetInstance()->GetGPUSRVHandle(textureHandle);

		cmd->SetGraphicsRootConstantBufferView(0, materialResource_->GetGPUVirtualAddress());
		cmd->SetGraphicsRootConstantBufferView(1, wvpResource_->GetGPUVirtualAddress());
		cmd->SetGraphicsRootDescriptorTable(2, gpuHandle);
		cmd->SetGraphicsRootConstantBufferView(3, lightResource_->GetGPUVirtualAddress());

		cmd->IASetVertexBuffers(0, 1, &cubeVertexBufferView_);
		cmd->DrawInstanced(36, 1, 0, 0);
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
						std::string i; std::getline(v, i, '/');
						idx[el] = std::stoi(i);
					}
					triangle[fv] = { positions[idx[0] - 1], texcoords[idx[1] - 1], normals[idx[2] - 1] };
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
}