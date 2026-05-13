#include "Model.h"
#include "DirectXCommon.h"
#include <cassert>
#include <fstream>
#include <sstream>

DirectXCommon* Model::currentDxCommon_ = nullptr;

// ============================================================
// 静的メソッド
// ============================================================
void Model::PreDraw(DirectXCommon* dxCommon) {
	currentDxCommon_ = dxCommon;
	// パイプライン / ルートシグネチャは DirectXCommon::BeginFrame() で既にセット済み
}

void Model::PostDraw() {
	currentDxCommon_ = nullptr;
}

// ============================================================
// CreateObject
// ============================================================
void Model::CreateObject(DirectXCommon* dxCommon,
	const std::string& directoryPath,
	const std::string& filename)
{
	dxCommon_ = dxCommon;
	auto device = dxCommon_->GetDevice();

	// --- OBJ読み込み ---
	modelData_ = LoadObjFile(directoryPath, filename);

	// --- 頂点バッファ生成 ---
	for (auto& mesh : modelData_.meshes) {
		size_t size = sizeof(VertexData) * mesh.vertices.size();
		auto vb = dxCommon_->CreateBufferResource(size);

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
	materialResource_ = dxCommon_->CreateBufferResource(sizeof(Material));
	materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));
	materialData_->color = modelData_.meshes.back().material.color;
	materialData_->enableLighting = true;
	materialData_->uvTransform = Matrix4x4::MakeIdentity();

	// --- WVP定数バッファ ---
	wvpResource_ = dxCommon_->CreateBufferResource(sizeof(TransformationMatrix));
	wvpResource_->Map(0, nullptr, reinterpret_cast<void**>(&wvpData_));
	wvpData_->WVP = Matrix4x4::MakeIdentity();
	wvpData_->World = Matrix4x4::MakeIdentity();

	// --- 平行光源定数バッファ ---
	lightResource_ = dxCommon_->CreateBufferResource(sizeof(DirectionalLight));
	lightResource_->Map(0, nullptr, reinterpret_cast<void**>(&lightData_));
	*lightData_ = DirectionalLight{};

	// --- テクスチャ ---
	const std::string& texPath = modelData_.meshes.back().material.textureFilePath;
	if (!texPath.empty()) {
		DirectX::ScratchImage mipImages = dxCommon_->LoadTexture(texPath);
		const DirectX::TexMetadata& meta = mipImages.GetMetadata();
		textureResource_ = dxCommon_->CreateTextureResource(meta);
		// ローカル変数で受け取る。GPU転送完了まで生存させ、完了後はスコープを抜けて自動解放される
		auto intermediateResource = dxCommon_->UploadTextureData(textureResource_, mipImages);
		textureSrvHandleGPU_ = dxCommon_->CreateTextureSRV(textureResource_, meta);

		// コマンドをGPUに送り完了を待つ。
		// UploadTextureData() がコマンドリストにコピーコマンドを積んでいるため、
		// ここで即時実行しないと EndFrame() の Close() でエラーになる。
		dxCommon_->ExecuteCommandsImmediately();
		// ここで intermediateResource がスコープを抜け、ComPtr が自動解放される
	}
}

// ============================================================
// Draw
// ============================================================
void Model::Draw(const Transform& transform, const Camera& camera, const DirectionalLight& light) {
	assert(currentDxCommon_ && "Model::PreDraw() を先に呼んでください");

	// WVP行列更新
	Matrix4x4 worldMatrix = Matrix4x4::MakeAffinMatrix(
		transform.scale, transform.rotate, transform.translate);
	wvpData_->World = worldMatrix;
	wvpData_->WVP = Matrix4x4::Multiply(worldMatrix, camera.GetViewProjectionMatrix());

	// 光源更新
	*lightData_ = light;

	auto cmd = currentDxCommon_->GetCommandList();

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
// OBJ パーサ
// ============================================================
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