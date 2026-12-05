#include "Model.h"
#include "EGGEngine/Model/AssimpLoader.h"
#include "EGGEngine/SceneManager/EngineScreens.h"
#include "d3dx12.h"   // UpdateSubresources など(DirectXCommon.h からは外したので直接インクルード)
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/TextureManager/TextureManager.h"
#include "EGGEngine/Renderer/PBR/Environment.h"
#include "EGGEngine/Renderer/PBR/PBRPipeline.h"
#include "EGGEngine/Renderer/Shadow/ShadowMap.h"
#include "EGGEngine/Renderer/Post/PostProcess.h"
#include"EGGEngine/Camera/Camera.h"
#include"EGGEngine/WorldTransform/WorldTransform.h"
#include <cassert>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>

namespace EGGEngine {

	D3D12_GPU_DESCRIPTOR_HANDLE Model::dummyTextureSrvHandleGPU_ = {};
	Microsoft::WRL::ComPtr<ID3D12Resource> Model::dummyTextureResource_;
	bool Model::dummyTextureInitialized_ = false;

	bool Model::blendPipelinesInitialized_ = false;
	std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, static_cast<size_t>(Model::BlendMode::kCount)> Model::blendPipelineStates_;
	bool Model::pbrPipelinesInitialized_ = false;
	Model::PipelineArray Model::pbrPipelineStates_[2];
	bool Model::shadowReceiverPipelinesInitialized_ = false;
	Model::PipelineArray Model::shadowReceiverPipelineStates_[2];
	bool Model::hdrBlendPipelinesInitialized_ = false;
	Model::PipelineArray Model::hdrBlendPipelineStates_;

	namespace {
		// ブレンドモードごとの BlendState と、奥行きを書くか (半透明は書かない)。通常の PSO と PBR の PSO で共通
		void ApplyBlendMode(Model::BlendMode mode, D3D12_GRAPHICS_PIPELINE_STATE_DESC& desc) {
			auto& rt = desc.BlendState.RenderTarget[0];
			rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

			switch (mode) {

			case Model::BlendMode::kNone:

				rt.BlendEnable = FALSE;
				desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
				break;


			case Model::BlendMode::kNormal:

				rt.BlendEnable = TRUE;
				rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
				rt.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
				rt.BlendOp = D3D12_BLEND_OP_ADD;
				rt.SrcBlendAlpha = D3D12_BLEND_ONE;
				rt.DestBlendAlpha = D3D12_BLEND_ZERO;
				rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
				desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
				break;


			case Model::BlendMode::kAdd:

				rt.BlendEnable = TRUE;
				rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
				rt.DestBlend = D3D12_BLEND_ONE;
				rt.BlendOp = D3D12_BLEND_OP_ADD;
				rt.SrcBlendAlpha = D3D12_BLEND_ONE;
				rt.DestBlendAlpha = D3D12_BLEND_ZERO;
				rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
				desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
				break;


			case Model::BlendMode::kSubtract:

				rt.BlendEnable = TRUE;
				rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
				rt.DestBlend = D3D12_BLEND_ONE;
				rt.BlendOp = D3D12_BLEND_OP_REV_SUBTRACT;
				rt.SrcBlendAlpha = D3D12_BLEND_ONE;
				rt.DestBlendAlpha = D3D12_BLEND_ZERO;
				rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
				desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
				break;


			case Model::BlendMode::kMultiply:

				rt.BlendEnable = TRUE;
				rt.SrcBlend = D3D12_BLEND_ZERO;
				rt.DestBlend = D3D12_BLEND_SRC_COLOR;
				rt.BlendOp = D3D12_BLEND_OP_ADD;
				rt.SrcBlendAlpha = D3D12_BLEND_ONE;
				rt.DestBlendAlpha = D3D12_BLEND_ZERO;
				rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
				desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
				break;


			case Model::BlendMode::kScreen:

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

			// 描画先の α (不透明度) は「重ねる」計算にする : α = 自分の α + 下の α × (1 - 自分の α)
			//   (以前は自分の α で上書きしていたので、半透明の物を描くと描画先の α が下がり、
			//    エディタの Game View (描画先を α 付きで表示する) で、その部分だけ後ろが透けて暗く見えていた)
			if (rt.BlendEnable) {
				rt.SrcBlendAlpha = D3D12_BLEND_ONE;
				rt.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
				rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
			}
		}

		// 読み込んだファイルのパス → Model (FindBySource 用)。大文字小文字・区切り文字の違いは同じパスとみなす
		std::unordered_map<std::string, Model*>& SourceRegistry() {
			static std::unordered_map<std::string, Model*> registry;
			return registry;
		}

		std::string NormalizeSourcePath(const std::string& path) {
			std::string key = std::filesystem::path(path).lexically_normal().generic_string();
			for (char& c : key) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
			return key;
		}
	}

	Model* Model::FindBySource(const std::string& path) {
		if (path.empty()) return nullptr;
		auto& registry = SourceRegistry();
		auto it = registry.find(NormalizeSourcePath(path));
		return it != registry.end() ? it->second : nullptr;
	}

	std::vector<std::string> Model::GetAnimationNames() const {
		std::vector<std::string> names;
		if (skin_) for (const auto& clip : skin_->clips) names.push_back(clip.name);
		return names;
	}

	Model::~Model() {
		// FindBySource の登録を外す (同じパスで後から読まれた別の Model が登録されていたらそのまま)
		if (!sourcePath_.empty()) {
			auto& registry = SourceRegistry();
			auto it = registry.find(NormalizeSourcePath(sourcePath_));
			if (it != registry.end() && it->second == this) registry.erase(it);
		}

		// Map済みリソースを Unmap してから解放する
		// (Unmap なしで解放するとリークチェッカーが反応する場合がある)
		if (materialResource_) materialResource_->Unmap(0, nullptr);
		for (auto& meshMaterial : meshMaterials_) if (meshMaterial.resource) meshMaterial.resource->Unmap(0, nullptr);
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
		std::unique_ptr<Model> model = std::make_unique<Model>();
		// 定数バッファだけ事前に確保しておく (Draw 内の遅延生成でも動くが明示的に用意)
		auto* dx = DirectXCommon::GetInstance();

		model->materialResource_ = dx->CreateBufferResource(sizeof(Material));
		model->materialResource_->SetName(L"ModelMaterialConstBuffer");
		model->materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&model->materialData_));
		model->materialData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
		model->materialData_->enableLighting = true;
		model->materialData_->uvTransform = Matrix4x4::MakeIdentity();
		model->materialData_->shininess = 0.0f;                         // 0 = ライトの標準の光沢度を使う
		model->materialData_->specularColor = { 1.0f, 1.0f, 1.0f };

		return model;
	}

	std::unique_ptr<Model> Model::CreateFromOBJ(const std::string& filename, const std::string& directoryPath) {
		std::unique_ptr<Model> model = std::make_unique<Model>();
		model->CreateObject(filename, directoryPath);
		return model;
	}

	std::unique_ptr<Model> Model::CreateFromFBX(const std::string& filename, const std::string& directoryPath, float scale) {
		std::unique_ptr<Model> model = std::make_unique<Model>();
		model->CreateObject(filename, directoryPath, scale);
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

		// PBR (PSO・ルートシグネチャ・環境のキューブマップ)
		for (auto& set : pbrPipelineStates_) for (auto& pso : set) pso.Reset();
		pbrPipelinesInitialized_ = false;
		Environment::Get().Finalize();
		PBRPipeline::Finalize();

		// 影
		for (auto& set : shadowReceiverPipelineStates_) for (auto& pso : set) pso.Reset();
		shadowReceiverPipelinesInitialized_ = false;
		ShadowMap::Get().Finalize();

		// ポストプロセス (HDR の描画先)
		for (auto& pso : hdrBlendPipelineStates_) pso.Reset();
		hdrBlendPipelinesInitialized_ = false;
		PostProcess::Get().Finalize();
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
	void Model::CreateObject(const std::string& filename, const std::string& directoryPath, float fbxScale)
	{
		EngineScreens::Tick(filename.c_str());     // 起動画面 / ローディング画面の読み込み中なら、画面を描き直す
		sourcePath_ = directoryPath.empty() ? filename : directoryPath + "/" + filename;
		SourceRegistry()[NormalizeSourcePath(sourcePath_)] = this;

		if (IsFbxFile(filename)) {
			// FBX: 読み込みは FbxLoader(ufbx)。失敗しても止めずに、何も描かないモデルにする
			FbxLoadSettings settings;
			settings.scale = fbxScale;
			std::string error;
			auto skin = std::make_unique<SkinnedModelData>();
			if (!LoadFbxModelData(directoryPath, filename, modelData_, settings, &fbxInfo_, &error, skin.get())) {
				std::printf("[Model] %s\n", error.c_str());
				OutputDebugStringA(("[Model] " + error + "\n").c_str());
			} else {
				// ボーンがあって、メッシュの数がそろっているときだけスキンとして使う
				if (!skin->bones.empty() && skin->meshes.size() == modelData_.meshes.size()) {
					skin_ = std::move(skin);
					const std::string message = "[Model] " + filename + ": bones " + std::to_string(skin_->bones.size()) +
						" / animations " + std::to_string(skin_->clips.size()) + "\n";
					std::printf("%s", message.c_str());
					OutputDebugStringA(message.c_str());
				}
				for (const auto& skipped : fbxInfo_.skippedTextures) {
					// 見つからない / 読めない形式のテクスチャは使わない(png か jpg にして FBX と同じフォルダへ)
					const std::string message = "[Model] " + filename + ": texture not used (missing or unsupported format): " + skipped + "\n";
					std::printf("%s", message.c_str());
					OutputDebugStringA(message.c_str());
				}
			}
			if (modelData_.meshes.empty()) modelData_.meshes.push_back(MeshData{});
		} else {
			// OBJ / glTF (.gltf / .glb) は assimp で読む (座標系・UV・頂点順は今までの自前の OBJ 読み込みと同じにそろえてある)。
			// OBJ が assimp で読めなかったときだけ、今までの自前の OBJ 読み込みを使う
			std::string error;
			if (!LoadModelDataWithAssimp(directoryPath, filename, modelData_, &error)) {
				const bool isObj = IsAssimpModelFile(filename) && filename.size() >= 4 &&
					(filename.substr(filename.size() - 4) == ".obj" || filename.substr(filename.size() - 4) == ".OBJ");
				const std::string message = "[Model] " + error + (isObj ? " (fallback to the built-in OBJ loader)\n" : "\n");
				std::printf("%s", message.c_str());
				OutputDebugStringA(message.c_str());
				if (isObj) modelData_ = LoadObjFile(directoryPath, filename);
			}
			if (modelData_.meshes.empty()) modelData_.meshes.push_back(MeshData{});
		}

		CreateResources();
	}

	std::unique_ptr<Model> Model::CreateFromModelData(const ModelData& data, const std::string& sourcePath) {
		std::unique_ptr<Model> model = std::make_unique<Model>();
		model->sourcePath_ = sourcePath;
		if (!sourcePath.empty()) SourceRegistry()[NormalizeSourcePath(sourcePath)] = model.get();
		model->modelData_ = data;
		if (model->modelData_.meshes.empty()) model->modelData_.meshes.push_back(MeshData{});
		model->CreateResources();
		return model;
	}

	// 読み込んだ modelData_ から、頂点バッファ・マテリアル・テクスチャを作る
	void Model::CreateResources()
	{
		// Root ノードの行列 (glTF など)。描画するときにワールド行列の前に掛ける
		SetRootMatrix(modelData_.rootNode.localMatrix);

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
			// 頂点が 0 個 (ファイルが見つからない・読めなかった) でも落ちないよう、バッファは最低 1 頂点ぶん作る (描くのは 0 頂点)
			auto vb = DirectXCommon::GetInstance()->CreateBufferResource((std::max)(size, sizeof(VertexData)));
			vb->SetName(L"ModelVertexBuffer");

			VertexData* mapped = nullptr;
			vb->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
			if (size > 0) std::memcpy(mapped, mesh.vertices.data(), size);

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
		// 色・テクスチャはモデル全体で 1 つ(メッシュごとには持たない)。
		// テクスチャのあるメッシュがあれば、その中の最後のもの。無ければ最後のメッシュ
		const MeshData* materialSource = &modelData_.meshes.back();
		for (const auto& mesh : modelData_.meshes) {
			if (!mesh.material.textureFilePath.empty()) materialSource = &mesh;
		}
		materialData_->color = materialSource->material.color;
		materialData_->enableLighting = true;
		materialData_->uvTransform = Matrix4x4::MakeIdentity();
		materialData_->shininess = 0.0f;                         // 0 = ライトの標準の光沢度を使う
		materialData_->specularColor = { 1.0f, 1.0f, 1.0f };

		// --- テクスチャ ---
		const std::string& texPath = materialSource->material.textureFilePath;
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
		defaultTextureSrvHandleGPU_ = textureSrvHandleGPU_;
		texturePath_ = defaultTexturePath_ = texPath;

		// Each imported mesh has independent MTL/FBX material data. Prepare one
		// material constant buffer and base texture descriptor per mesh.
		if (!dummyTextureInitialized_) {
			InitializeDummyTexture();
			dummyTextureInitialized_ = true;
		}
		meshMaterials_.clear();
		meshMaterials_.reserve(modelData_.meshes.size());
		for (const MeshData& mesh : modelData_.meshes) {
			MeshMaterialResource entry;
			entry.resource = DirectXCommon::GetInstance()->CreateBufferResource((sizeof(Material) + 255) & ~size_t(255));
			entry.resource->SetName(L"ModelMeshMaterialConstBuffer");
			entry.resource->Map(0, nullptr, reinterpret_cast<void**>(&entry.data));
			entry.data->color = mesh.material.color;
			entry.data->enableLighting = true;
			entry.data->uvTransform = Matrix4x4::MakeAffinMatrix(
				{ mesh.material.uvScale.x, mesh.material.uvScale.y, 1.0f }, { 0.0f, 0.0f, 0.0f },
				{ mesh.material.uvOffset.x, mesh.material.uvOffset.y, 0.0f });
			entry.data->shininess = materialData_->shininess;
			entry.data->specularColor = materialData_->specularColor;
			if (!mesh.material.textureFilePath.empty()) {
				std::error_code ec;
				if (std::filesystem::is_regular_file(mesh.material.textureFilePath, ec)) {
					const uint32_t handle = TextureManager::Load(mesh.material.textureFilePath);
					entry.texture = TextureManager::GetInstance()->GetGPUSRVHandle(handle);
				} else entry.texture = dummyTextureSrvHandleGPU_;
			} else entry.texture = dummyTextureSrvHandleGPU_;
			meshMaterials_.push_back(std::move(entry));
		}
		materialOverride_ = false;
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
		auto vs = dx->CompileShader(L"EngineResources/Shaders/Object3D.VS.hlsl", L"vs_6_0");
		auto ps = dx->CompileShader(L"EngineResources/Shaders/Object3D.PS.hlsl", L"ps_6_0");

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

			ApplyBlendMode(static_cast<BlendMode>(i), desc);

			HRESULT hr = device->CreateGraphicsPipelineState(
				&desc,
				IID_PPV_ARGS(&blendPipelineStates_[i])
			);

			assert(SUCCEEDED(hr));
		}
	}

	// ============================================================
	// InitializePBRPipelines
	// PBR のシェーダ (Object3D.VS + PBR.PS) とルートシグネチャで、ブレンドモード別の PSO を作る
	// ============================================================
	namespace {
		// Object3D.VS + 指定のピクセルシェーダ・ルートシグネチャ・描画先の形式で、ブレンドモード別の PSO を作る
		//   (PBR・影を受ける版・HDR の描画先 (ポストプロセス) 用。ラスタライザ・奥行きの設定は通常の PSO と同じ)
		void CreateModelPipelineSet(ID3D12RootSignature* rootSignature, const wchar_t* pixelShader, DXGI_FORMAT rtvFormat,
			std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, static_cast<size_t>(Model::BlendMode::kCount)>& out)
		{
			auto* dx = DirectXCommon::GetInstance();
			auto  device = dx->GetDevice();

			D3D12_INPUT_ELEMENT_DESC inputElements[3]{};
			inputElements[0] = { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
			inputElements[1] = { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
			inputElements[2] = { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
			D3D12_INPUT_LAYOUT_DESC inputLayout{ inputElements, _countof(inputElements) };

			auto vs = dx->CompileShader(L"EngineResources/Shaders/Object3D.VS.hlsl", L"vs_6_0");
			auto ps = dx->CompileShader(pixelShader, L"ps_6_0");

			D3D12_RASTERIZER_DESC rasterDesc{};
			rasterDesc.CullMode = D3D12_CULL_MODE_BACK;
			rasterDesc.FillMode = D3D12_FILL_MODE_SOLID;

			D3D12_DEPTH_STENCIL_DESC dsDesc{};
			dsDesc.DepthEnable = true;
			dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
			dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;

			D3D12_GRAPHICS_PIPELINE_STATE_DESC baseDesc{};
			baseDesc.pRootSignature = rootSignature;
			baseDesc.InputLayout = inputLayout;
			baseDesc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
			baseDesc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
			baseDesc.RasterizerState = rasterDesc;
			baseDesc.NumRenderTargets = 1;
			baseDesc.RTVFormats[0] = rtvFormat;
			baseDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
			baseDesc.SampleDesc.Count = 1;
			baseDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
			baseDesc.DepthStencilState = dsDesc;
			baseDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

			for (size_t i = 0; i < static_cast<size_t>(Model::BlendMode::kCount); ++i) {
				D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = baseDesc;
				ApplyBlendMode(static_cast<Model::BlendMode>(i), desc);
				HRESULT hr = device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&out[i]));
				assert(SUCCEEDED(hr));
				(void)hr;
			}
		}
	} // namespace

	// ============================================================
	// PBR / 影を受ける版 / HDR (ポストプロセス) 用の PSO
	//   [0] = シーンの画面 (sRGB)、[1] = HDR の描画先
	// ============================================================
	void Model::InitializeShadowReceiverPipelines()
	{
		CreateModelPipelineSet(ShadowMap::Get().GetReceiverRootSignature(), L"EngineResources/Shaders/Object3dShadow.PS.hlsl",
			DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, shadowReceiverPipelineStates_[0]);
		CreateModelPipelineSet(ShadowMap::Get().GetReceiverRootSignature(), L"EngineResources/Shaders/Object3dShadow.PS.hlsl",
			PostProcess::kHDRFormat, shadowReceiverPipelineStates_[1]);
	}

	bool Model::CreatePBRPipelineStates(D3D12_SHADER_BYTECODE vs, D3D12_SHADER_BYTECODE ps, bool hdr,
		std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, static_cast<size_t>(BlendMode::kCount)>& out, std::string& error)
	{
		static_assert(static_cast<int>(BlendMode::kCount) <= PBR::CustomPipelines::kMaxBlendModes, "PBR::CustomPipelines の大きさを増やすこと");
		auto device = DirectXCommon::GetInstance()->GetDevice();
		ID3D12RootSignature* rootSignature = PBRPipeline::GetRootSignature();
		if (!device || !rootSignature || !vs.pShaderBytecode || !ps.pShaderBytecode) { error = "PSO を作る準備ができていません"; return false; }

		// CreateModelPipelineSet と同じ設定 (シェーダーだけ渡された物)
		D3D12_INPUT_ELEMENT_DESC inputElements[3]{};
		inputElements[0] = { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
		inputElements[1] = { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
		inputElements[2] = { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };

		D3D12_GRAPHICS_PIPELINE_STATE_DESC baseDesc{};
		baseDesc.pRootSignature = rootSignature;
		baseDesc.InputLayout = { inputElements, _countof(inputElements) };
		baseDesc.VS = vs;
		baseDesc.PS = ps;
		baseDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
		baseDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
		baseDesc.NumRenderTargets = 1;
		baseDesc.RTVFormats[0] = hdr ? PostProcess::kHDRFormat : DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		baseDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		baseDesc.SampleDesc.Count = 1;
		baseDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
		baseDesc.DepthStencilState.DepthEnable = true;
		baseDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
		baseDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
		baseDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

		for (size_t i = 0; i < static_cast<size_t>(BlendMode::kCount); ++i) {
			D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = baseDesc;
			ApplyBlendMode(static_cast<BlendMode>(i), desc);
			const HRESULT hr = device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&out[i]));
			if (FAILED(hr)) {
				char text[64];
				std::snprintf(text, sizeof(text), "PSO を作れませんでした (0x%08X)", static_cast<unsigned>(hr));
				error = text;
				return false;
			}
		}
		return true;
	}

	void Model::InitializePBRPipelines()
	{
		CreateModelPipelineSet(PBRPipeline::GetRootSignature(), L"EngineResources/Shaders/PBR.PS.hlsl",
			DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, pbrPipelineStates_[0]);
		CreateModelPipelineSet(PBRPipeline::GetRootSignature(), L"EngineResources/Shaders/PBR.PS.hlsl",
			PostProcess::kHDRFormat, pbrPipelineStates_[1]);
	}

	void Model::InitializeHDRBlendPipelines()
	{
		// 今まで通りの描き方 (Object3D) を、HDR の描画先に描く版
		CreateModelPipelineSet(DirectXCommon::GetInstance()->GetObject3DPipeline().rootSignature.Get(),
			L"EngineResources/Shaders/Object3D.PS.hlsl", PostProcess::kHDRFormat, hdrBlendPipelineStates_);
	}

	// ============================================================
	// Draw
	// ============================================================
	void Model::Draw(const WorldTransform& worldTransform, const Camera& camera, const Light& light) {
		DrawMeshesInternal(worldTransform, camera, light, textureSrvHandleGPU_, materialResource_->GetGPUVirtualAddress(),
			nullptr, nullptr, false, !materialOverride_);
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
			materialData_->shininess = 0.0f;                         // 0 = ライトの標準の光沢度を使う
			materialData_->specularColor = { 1.0f, 1.0f, 1.0f };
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
		cmd->SetGraphicsRootConstantBufferView(5, camera.GetConstBuffer()->GetGPUVirtualAddress());   // PS b2: Camera (鏡面反射用のカメラ位置)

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

	void Model::DrawPBR(const WorldTransform& worldTransform, const Camera& camera,
		const Light& light, const PBR::DrawParams& params, const SkinnedModelInstance* skinned)
	{
		assert(materialResource_ && "CreateFromOBJ / CreateFromFBX で作ったモデルで呼ぶこと");
		assert(params.material != 0 && "PBR::MaterialConstants の定数バッファを渡すこと");
		assert((!skinned || skinned->GetModel() == this) && "この Model から作った SkinnedModelInstance を渡すこと");
		if (!Environment::Get().IsReady() || !ShadowMap::Get().IsReady()) {
			// 環境 (映り込み) がまだ無い : 今まで通りの描き方 (環境は更新中に作る。描画中には作れない)
			DrawMeshesInternal(worldTransform, camera, light, textureSrvHandleGPU_, materialResource_->GetGPUVirtualAddress(), skinned, nullptr, false, true);
			return;
		}
		DrawMeshesInternal(worldTransform, camera, light, textureSrvHandleGPU_, params.material, skinned, &params);
	}

	void Model::DrawWithShadows(const WorldTransform& worldTransform, const Camera& camera,
		const Light& light, const SkinnedModelInstance* skinned)
	{
		assert(materialResource_ && "CreateFromOBJ / CreateFromFBX で作ったモデルで呼ぶこと");
		assert((!skinned || skinned->GetModel() == this) && "この Model から作った SkinnedModelInstance を渡すこと");
		DrawMeshesInternal(worldTransform, camera, light, textureSrvHandleGPU_, materialResource_->GetGPUVirtualAddress(),
			skinned, nullptr, ShadowMap::Get().IsEnabled(), true);
	}

	void Model::DrawShadowCaster(const WorldTransform& worldTransform, D3D12_GPU_VIRTUAL_ADDRESS lightViewProjection,
		const SkinnedModelInstance* skinned)
	{
		assert((!skinned || skinned->GetModel() == this) && "この Model から作った SkinnedModelInstance を渡すこと");
		auto* dx = DirectXCommon::GetInstance();
		auto  cmd = dx->GetCommandList();
		ShadowMap& shadowMap = ShadowMap::Get();
		cmd->SetGraphicsRootSignature(shadowMap.GetCasterRootSignature());
		cmd->SetPipelineState(shadowMap.GetCasterPipelineState());
		cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		cmd->SetGraphicsRootConstantBufferView(0, PrepareWorldBuffer(worldTransform));
		cmd->SetGraphicsRootConstantBufferView(1, lightViewProjection);
		for (size_t i = 0; i < modelData_.meshes.size(); ++i) {
			const D3D12_VERTEX_BUFFER_VIEW* view = skinned ? skinned->GetView(i) : nullptr;
			cmd->IASetVertexBuffers(0, 1, view ? view : &vertexBufferViews_[i]);
			cmd->DrawInstanced(UINT(modelData_.meshes[i].vertices.size()), 1, 0, 0);
		}
	}

	void Model::DrawSilhouette(const WorldTransform& worldTransform, D3D12_GPU_VIRTUAL_ADDRESS viewProjection,
		ID3D12PipelineState* pipeline, const SkinnedModelInstance* skinned)
	{
		DrawSilhouette(worldTransform, viewProjection, pipeline, skinned, nullptr, 0);
	}

	void Model::DrawSilhouette(const WorldTransform& worldTransform, D3D12_GPU_VIRTUAL_ADDRESS viewProjection,
		ID3D12PipelineState* pipeline, const SkinnedModelInstance* skinned,
		ID3D12RootSignature* rootSignature, D3D12_GPU_VIRTUAL_ADDRESS pixelConstants)
	{
		assert((!skinned || skinned->GetModel() == this) && "この Model から作った SkinnedModelInstance を渡すこと");
		if (!pipeline || viewProjection == 0) return;
		auto  cmd = DirectXCommon::GetInstance()->GetCommandList();
		cmd->SetGraphicsRootSignature(rootSignature ? rootSignature : ShadowMap::Get().GetCasterRootSignature());
		cmd->SetPipelineState(pipeline);
		cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		cmd->SetGraphicsRootConstantBufferView(0, PrepareWorldBuffer(worldTransform));
		cmd->SetGraphicsRootConstantBufferView(1, viewProjection);
		if (rootSignature && pixelConstants != 0) cmd->SetGraphicsRootConstantBufferView(2, pixelConstants);
		for (size_t i = 0; i < modelData_.meshes.size(); ++i) {
			const D3D12_VERTEX_BUFFER_VIEW* view = skinned ? skinned->GetView(i) : nullptr;
			cmd->IASetVertexBuffers(0, 1, view ? view : &vertexBufferViews_[i]);
			cmd->DrawInstanced(UINT(modelData_.meshes[i].vertices.size()), 1, 0, 0);
		}
	}

	void Model::DrawSkinned(const WorldTransform& worldTransform, const Camera& camera,
		const Light& light, const SkinnedModelInstance& instance)
	{
		assert(materialResource_ && "CreateFromOBJ / CreateFromFBX で作ったモデルで呼ぶこと");
		assert(instance.GetModel() == this && "この Model から作った SkinnedModelInstance を渡すこと");
		DrawMeshesInternal(worldTransform, camera, light, textureSrvHandleGPU_, materialResource_->GetGPUVirtualAddress(), &instance, nullptr, false, true);
	}

	void Model::DrawMeshesInternal(const WorldTransform& worldTransform, const Camera& camera,
		const Light& light, D3D12_GPU_DESCRIPTOR_HANDLE srvHandle, D3D12_GPU_VIRTUAL_ADDRESS materialAddress,
		const SkinnedModelInstance* skinned, const PBR::DrawParams* pbr, bool receiveShadows, bool useMeshMaterials)
	{
		// メッシュごとの材質 (色・テクスチャ) を使うのは、材質が 2 つ以上あるモデルだけ。
		// 1 つだけのモデル (プリミティブなど) は、モデル全体の材質 (SetColor・UV のくり返し・テクスチャ) をそのまま使う
		const bool multiMaterial = meshMaterials_.size() > 1;
		if (!blendPipelinesInitialized_) {
			InitializeBlendPipelines();
			blendPipelinesInitialized_ = true;
		}

		auto* dx = DirectXCommon::GetInstance();
		auto  cmd = dx->GetCommandList();
		// ポストプロセスの HDR の描画先に描いている途中なら、HDR 用の PSO (描画先の形式が違う)
		const bool hdr = PostProcess::IsHDRPass();
		// ブレンドなし (初期値) でも、色の α を 1 より下げていたら半透明 (通常の α ブレンド) で描く
		//   (SetColor で α を下げてフェード・点滅させる物が、ブレンドモードを変えなくても半透明になるように。
		//    以前はブレンドなしのまま描いていたので、α が効かず、描画先の α だけが下がっていた)
		BlendMode effectiveBlend = blendMode_;
		if (effectiveBlend == BlendMode::kNone && materialData_ && materialData_->color.w < 0.999f) effectiveBlend = BlendMode::kNormal;
		if (effectiveBlend == BlendMode::kNone && pbr && pbr->translucent) effectiveBlend = BlendMode::kNormal;   // Material の α
		const size_t blend = static_cast<size_t>(effectiveBlend);

		if (pbr) {
			// ---- PBR : 専用のルートシグネチャ・シェーダ。0〜5 番は通常と同じ並び ----
			if (!pbrPipelinesInitialized_) {
				InitializePBRPipelines();
				pbrPipelinesInitialized_ = true;
			}
			Environment& environment = Environment::Get();
			const D3D12_GPU_DESCRIPTOR_HANDLE white = environment.GetWhiteTexture();
			auto orWhite = [&](D3D12_GPU_DESCRIPTOR_HANDLE handle) { return handle.ptr != 0 ? handle : white; };
			cmd->SetGraphicsRootSignature(PBRPipeline::GetRootSignature());
			// マテリアルグラフ : グラフのシェーダー (できていれば) と、グラフの値 (b6)・画像 (t1〜t4)
			ID3D12PipelineState* custom = pbr->custom && pbr->customConstants != 0 ? pbr->custom->pipelines[hdr ? 1 : 0][blend] : nullptr;
			cmd->SetPipelineState(custom ? custom : pbrPipelineStates_[hdr ? 1 : 0][blend].Get());
			cmd->SetGraphicsRootDescriptorTable(PBR::kRootBaseMap, pbr->baseMap.ptr != 0 ? pbr->baseMap : srvHandle);
			if (custom) {
				cmd->SetGraphicsRootDescriptorTable(PBR::kRootNormalMap, orWhite(pbr->customMaps[0]));
				cmd->SetGraphicsRootDescriptorTable(PBR::kRootMetallicRoughnessMap, orWhite(pbr->customMaps[1]));
				cmd->SetGraphicsRootDescriptorTable(PBR::kRootOcclusionMap, orWhite(pbr->customMaps[2]));
				cmd->SetGraphicsRootDescriptorTable(PBR::kRootEmissionMap, orWhite(pbr->customMaps[3]));
				cmd->SetGraphicsRootConstantBufferView(PBR::kRootGraph, pbr->customConstants);
			} else {
				cmd->SetGraphicsRootDescriptorTable(PBR::kRootNormalMap, orWhite(pbr->normalMap));
				cmd->SetGraphicsRootDescriptorTable(PBR::kRootMetallicRoughnessMap, orWhite(pbr->metallicRoughnessMap));
				cmd->SetGraphicsRootDescriptorTable(PBR::kRootOcclusionMap, orWhite(pbr->occlusionMap));
				cmd->SetGraphicsRootDescriptorTable(PBR::kRootEmissionMap, orWhite(pbr->emissionMap));
			}
			cmd->SetGraphicsRootDescriptorTable(PBR::kRootEnvironmentMap, environment.GetEnvironmentMap());
			cmd->SetGraphicsRootConstantBufferView(PBR::kRootEnvironment, environment.GetConstantsAddress());
			cmd->SetGraphicsRootDescriptorTable(PBR::kRootShadowMap, ShadowMap::Get().GetShadowMapSRV());
			cmd->SetGraphicsRootConstantBufferView(PBR::kRootShadow, ShadowMap::Get().GetConstantsAddress());
			cmd->SetGraphicsRootDescriptorTable(PBR::kRootSpotShadowMaps, ShadowMap::Get().GetSpotShadowSRV());
			cmd->SetGraphicsRootDescriptorTable(PBR::kRootPointShadowMaps, ShadowMap::Get().GetPointShadowSRV());
			cmd->SetGraphicsRootConstantBufferView(PBR::kRootLocalShadow, ShadowMap::Get().GetLocalConstantsAddress());
		} else if (receiveShadows) {
			// ---- 今まで通りの描き方 + 影 (Object3D と同じ並び + 6 : シャドウマップ、7 : 影の設定) ----
			if (!shadowReceiverPipelinesInitialized_) {
				InitializeShadowReceiverPipelines();
				shadowReceiverPipelinesInitialized_ = true;
			}
			cmd->SetGraphicsRootSignature(ShadowMap::Get().GetReceiverRootSignature());
			cmd->SetPipelineState(shadowReceiverPipelineStates_[hdr ? 1 : 0][blend].Get());
			cmd->SetGraphicsRootDescriptorTable(2, srvHandle);
			cmd->SetGraphicsRootDescriptorTable(6, ShadowMap::Get().GetShadowMapSRV());
			cmd->SetGraphicsRootConstantBufferView(7, ShadowMap::Get().GetConstantsAddress());
			cmd->SetGraphicsRootDescriptorTable(8, ShadowMap::Get().GetSpotShadowSRV());
			cmd->SetGraphicsRootDescriptorTable(9, ShadowMap::Get().GetPointShadowSRV());
			cmd->SetGraphicsRootConstantBufferView(10, ShadowMap::Get().GetLocalConstantsAddress());
		} else {
			if (hdr && !hdrBlendPipelinesInitialized_) {
				InitializeHDRBlendPipelines();
				hdrBlendPipelinesInitialized_ = true;
			}
			cmd->SetGraphicsRootSignature(dx->GetObject3DPipeline().rootSignature.Get());
			cmd->SetPipelineState(hdr ? hdrBlendPipelineStates_[blend].Get() : blendPipelineStates_[blend].Get());
			cmd->SetGraphicsRootDescriptorTable(2, srvHandle);   // ← ここだけ差し替え
		}

		cmd->SetGraphicsRootConstantBufferView(0, materialAddress);   // 色・UV 変換 (モデルのもの or オブジェクトのもの。PBR は PBR::MaterialConstants)
		// ワールド行列 (Root ノードの行列があれば rootMatrix × ワールド行列)
		cmd->SetGraphicsRootConstantBufferView(1, PrepareWorldBuffer(worldTransform));
		cmd->SetGraphicsRootConstantBufferView(3, light.GetConstBuffer()->GetGPUVirtualAddress());
		cmd->SetGraphicsRootConstantBufferView(4, camera.GetConstBuffer()->GetGPUVirtualAddress());
		cmd->SetGraphicsRootConstantBufferView(5, camera.GetConstBuffer()->GetGPUVirtualAddress());   // PS b2: Camera (鏡面反射用のカメラ位置)

		for (size_t i = 0; i < modelData_.meshes.size(); ++i) {
			if (pbr) {
				const D3D12_GPU_VIRTUAL_ADDRESS meshMaterial = i < pbr->meshMaterials.size() && pbr->meshMaterials[i] != 0
					? pbr->meshMaterials[i] : pbr->material;
				cmd->SetGraphicsRootConstantBufferView(PBR::kRootMaterial, meshMaterial);
				D3D12_GPU_DESCRIPTOR_HANDLE baseMap = pbr->baseMap;
				if (baseMap.ptr == 0 && i < pbr->meshBaseMaps.size()) baseMap = pbr->meshBaseMaps[i];
				if (baseMap.ptr == 0 && multiMaterial && !materialOverride_) baseMap = meshMaterials_[i].texture;
				if (baseMap.ptr == 0) baseMap = srvHandle;
				cmd->SetGraphicsRootDescriptorTable(PBR::kRootBaseMap, baseMap);
			} else if (useMeshMaterials && multiMaterial) {
				cmd->SetGraphicsRootConstantBufferView(0, meshMaterials_[i].resource->GetGPUVirtualAddress());
				cmd->SetGraphicsRootDescriptorTable(2, meshMaterials_[i].texture);
			}
			// アニメーション中は、オブジェクトごとの動かした頂点バッファを使う (スキンの無いメッシュはモデルのまま)
			const D3D12_VERTEX_BUFFER_VIEW* view = skinned ? skinned->GetView(i) : nullptr;
			cmd->IASetVertexBuffers(0, 1, view ? view : &vertexBufferViews_[i]);
			cmd->DrawInstanced(UINT(modelData_.meshes[i].vertices.size()), 1, 0, 0);
		}

		// 元に戻す (PBR のときはルートシグネチャも。この後の描画には Object3D の設定を前提にしているものがある)
		if (pbr || receiveShadows) cmd->SetGraphicsRootSignature(dx->GetObject3DPipeline().rootSignature.Get());
		cmd->SetPipelineState(dx->GetObject3DPipeline().pipelineState.Get());
	}

	// ============================================================
	// SkinnedModelInstance (CPU スキニングの書き込み先)
	// ============================================================
	SkinnedModelInstance::SkinnedModelInstance(const Model& model) : model_(&model) {
		const ModelData& data = model.GetModelData();
		const SkinnedModelData* skin = model.GetSkin();
		meshes_.resize(data.meshes.size());
		if (!skin) return;
		auto* dx = DirectXCommon::GetInstance();
		for (size_t i = 0; i < data.meshes.size(); ++i) {
			if (!skin->IsMeshSkinned(i) || data.meshes[i].vertices.empty()) continue;
			MeshBuffer& buffer = meshes_[i];
			const size_t size = sizeof(VertexData) * data.meshes[i].vertices.size();
			buffer.resource = dx->CreateBufferResource(size);
			buffer.resource->SetName(L"SkinnedVertexBuffer");
			buffer.resource->Map(0, nullptr, reinterpret_cast<void**>(&buffer.mapped));
			std::memcpy(buffer.mapped, data.meshes[i].vertices.data(), size);   // 最初はバインドポーズ
			buffer.view.BufferLocation = buffer.resource->GetGPUVirtualAddress();
			buffer.view.SizeInBytes = UINT(size);
			buffer.view.StrideInBytes = sizeof(VertexData);
		}
		boneWorld_ = skin->bindWorld;
	}

	SkinnedModelInstance::~SkinnedModelInstance() {
		for (auto& buffer : meshes_) {
			if (buffer.resource) buffer.resource->Unmap(0, nullptr);
		}
	}

	const D3D12_VERTEX_BUFFER_VIEW* SkinnedModelInstance::GetView(size_t meshIndex) const {
		if (meshIndex >= meshes_.size() || !meshes_[meshIndex].resource) return nullptr;
		return &meshes_[meshIndex].view;
	}

	void SkinnedModelInstance::Update(int clip, float time) {
		const SkinnedModelData* skin = model_ ? model_->GetSkin() : nullptr;
		if (!skin) return;
		// 前と同じポーズなら計算し直さない (一時停止中や、1 フレームに何回も描くとき)
		if (clip == lastClip_ && time == lastTime_) return;
		// GPU はフレームの終わりに待っているので、前のフレームの描画はもう終わっている → 同じバッファに上書きしてよい。
		// (同じフレームの中で違うポーズに書き換えると、先に積んだ描画も新しいポーズになる。1 体 1 ポーズ / フレーム)
		lastClip_ = clip;
		lastTime_ = time;

		skin->SampleBoneWorld(clip, time, boneWorld_);
		const ModelData& data = model_->GetModelData();
		for (size_t i = 0; i < meshes_.size() && i < data.meshes.size(); ++i) {
			MeshBuffer& buffer = meshes_[i];
			if (!buffer.mapped) continue;
			skin->ComputeSkinMatrices(i, boneWorld_, skinMatrices_);
			SkinVertices(data.meshes[i].vertices, skin->meshes[i].weights, skinMatrices_, buffer.mapped);
		}
	}

	void SkinnedModelInstance::SetBoneWorld(const std::vector<Matrix4x4>& boneWorld) {
		const SkinnedModelData* skin = model_ ? model_->GetSkin() : nullptr;
		if (!skin || boneWorld.size() < skin->bones.size()) return;
		lastClip_ = -2;     // 次に Update が呼ばれたら、クリップのポーズで計算し直す
		lastTime_ = -1.0f;
		boneWorld_ = boneWorld;
		const ModelData& data = model_->GetModelData();
		for (size_t i = 0; i < meshes_.size() && i < data.meshes.size(); ++i) {
			MeshBuffer& buffer = meshes_[i];
			if (!buffer.mapped) continue;
			skin->ComputeSkinMatrices(i, boneWorld_, skinMatrices_);
			SkinVertices(data.meshes[i].vertices, skin->meshes[i].weights, skinMatrices_, buffer.mapped);
		}
	}

	// ============================================================
	// Root ノードの行列
	// ============================================================
	void Model::SetRootMatrix(const Matrix4x4& matrix) {
		rootMatrix_ = matrix;
		hasRootMatrix_ = false;
		for (int r = 0; r < 4 && !hasRootMatrix_; ++r) for (int c = 0; c < 4; ++c) {
			if (std::fabs(matrix.m[r][c] - (r == c ? 1.0f : 0.0f)) > 1e-6f) { hasRootMatrix_ = true; break; }
		}
	}

	D3D12_GPU_VIRTUAL_ADDRESS Model::PrepareWorldBuffer(const WorldTransform& worldTransform) {
		// Root の行列が無ければ、WorldTransform の定数バッファをそのまま使う
		if (!hasRootMatrix_) return worldTransform.GetConstBuffer()->GetGPUVirtualAddress();

		// フレームが変わったら、前のフレームの分は GPU が使い終わっているので最初から使い直す
		auto* dx = DirectXCommon::GetInstance();
		if (rootTransformFrame_ != dx->GetFrameCount()) {
			rootTransformFrame_ = dx->GetFrameCount();
			rootTransformCursor_ = 0;
		}
		if (rootTransformCursor_ >= rootTransformBuffers_.size()) {
			RootTransformBuffer buffer;
			buffer.resource = dx->CreateBufferResource(sizeof(Matrix4x4) * 2);
			buffer.resource->SetName(L"ModelRootTransformBuffer");
			buffer.resource->Map(0, nullptr, reinterpret_cast<void**>(&buffer.data));
			rootTransformBuffers_.push_back(std::move(buffer));
		}
		RootTransformBuffer& buffer = rootTransformBuffers_[rootTransformCursor_++];

		// World = rootNode.localMatrix * worldMatrix (行ベクトル形式なので Root が左)
		const Matrix4x4 world = Matrix4x4::Multiply(rootMatrix_, worldTransform.matWorld_);
		buffer.data[0] = world;
		buffer.data[1] = WorldTransform::ComputeInverseTranspose(world);
		return buffer.resource->GetGPUVirtualAddress();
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
			} else if (id == "Ke") {
				s >> materials[currentName].emissive.x >> materials[currentName].emissive.y >> materials[currentName].emissive.z;
			} else if (id == "Ns") {
				s >> materials[currentName].specularExponent;
			} else if (id == "Ka") {
				s >> materials[currentName].ambient;
			} else if (id == "illum") {
				s >> materials[currentName].illum;
			}
		}
		return materials;
	}

	// ============================================================
	// 面とのレイ判定 (ジョイントのアンカーを面の上で動かすのに使う)
	// ============================================================
	namespace {
		Vector3 ToVector3(const Vector4& v) { return Vector3{ v.x, v.y, v.z }; }

		// 三角形 abc の中の点 p の重心座標 (u, v, w は a, b, c の重み)
		void Barycentric(const Vector3& p, const Vector3& a, const Vector3& b, const Vector3& c, float& u, float& v, float& w) {
			const Vector3 v0 = b - a, v1 = c - a, v2 = p - a;
			const float d00 = Vector3::Dot(v0, v0), d01 = Vector3::Dot(v0, v1), d11 = Vector3::Dot(v1, v1);
			const float d20 = Vector3::Dot(v2, v0), d21 = Vector3::Dot(v2, v1);
			const float denom = d00 * d11 - d01 * d01;
			if (std::fabs(denom) < 1e-12f) { u = 1.0f; v = w = 0.0f; return; }
			v = (d11 * d20 - d01 * d21) / denom;
			w = (d00 * d21 - d01 * d20) / denom;
			u = 1.0f - v - w;
		}

		// 三角形の上で、点 p に一番近い点 (Real-Time Collision Detection 5.1.5)
		Vector3 ClosestPointOnTriangle(const Vector3& p, const Vector3& a, const Vector3& b, const Vector3& c) {
			const Vector3 ab = b - a, ac = c - a, ap = p - a;
			const float d1 = Vector3::Dot(ab, ap), d2 = Vector3::Dot(ac, ap);
			if (d1 <= 0.0f && d2 <= 0.0f) return a;
			const Vector3 bp = p - b;
			const float d3 = Vector3::Dot(ab, bp), d4 = Vector3::Dot(ac, bp);
			if (d3 >= 0.0f && d4 <= d3) return b;
			const float vc = d1 * d4 - d3 * d2;
			if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) return a + ab * (d1 / (d1 - d3));
			const Vector3 cp = p - c;
			const float d5 = Vector3::Dot(ab, cp), d6 = Vector3::Dot(ac, cp);
			if (d6 >= 0.0f && d5 <= d6) return c;
			const float vb = d5 * d2 - d1 * d6;
			if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) return a + ac * (d2 / (d2 - d6));
			const float va = d3 * d6 - d5 * d4;
			if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
			const float denom = 1.0f / (va + vb + vc);
			return a + ab * (vb * denom) + ac * (vc * denom);
		}

		// 三角形の中の点での、頂点の法線をなめらかにつないだ向き
		Vector3 SmoothNormal(const Vector3& p, const VertexData& a, const VertexData& b, const VertexData& c) {
			float u, v, w;
			Barycentric(p, ToVector3(a.position), ToVector3(b.position), ToVector3(c.position), u, v, w);
			Vector3 n = a.normal * u + b.normal * v + c.normal * w;
			if (Vector3::Length(n) < 1e-6f) {
				n = Vector3::Cross(ToVector3(b.position) - ToVector3(a.position), ToVector3(c.position) - ToVector3(a.position));
			}
			const float length = Vector3::Length(n);
			return length > 1e-6f ? n / length : Vector3{ 0.0f, 1.0f, 0.0f };
		}
	}

	bool Model::RaycastLocal(const Vector3& origin, const Vector3& direction, Vector3& outPoint, Vector3& outNormal) const {
		float best = FLT_MAX;
		bool hit = false;
		for (const auto& mesh : modelData_.meshes) {
			for (size_t i = 0; i + 2 < mesh.vertices.size(); i += 3) {
				const VertexData& va = mesh.vertices[i];
				const VertexData& vb = mesh.vertices[i + 1];
				const VertexData& vc = mesh.vertices[i + 2];
				const Vector3 a = ToVector3(va.position), b = ToVector3(vb.position), c = ToVector3(vc.position);
				// Moller-Trumbore (裏面も当てる)
				const Vector3 e1 = b - a, e2 = c - a;
				const Vector3 pv = Vector3::Cross(direction, e2);
				const float det = Vector3::Dot(e1, pv);
				if (std::fabs(det) < 1e-12f) continue;
				const float inv = 1.0f / det;
				const Vector3 tv = origin - a;
				const float u = Vector3::Dot(tv, pv) * inv;
				if (u < 0.0f || u > 1.0f) continue;
				const Vector3 qv = Vector3::Cross(tv, e1);
				const float v = Vector3::Dot(direction, qv) * inv;
				if (v < 0.0f || u + v > 1.0f) continue;
				const float t = Vector3::Dot(e2, qv) * inv;
				if (t <= 0.0f || t >= best) continue;
				best = t;
				outPoint = origin + direction * t;
				outNormal = SmoothNormal(outPoint, va, vb, vc);
				hit = true;
			}
		}
		return hit;
	}

	bool Model::ClosestSurfacePointToRay(const Vector3& origin, const Vector3& direction, Vector3& outPoint, Vector3& outNormal) const {
		const float lengthSq = Vector3::Dot(direction, direction);
		if (lengthSq < 1e-12f) return false;
		float best = FLT_MAX;
		bool found = false;
		for (const auto& mesh : modelData_.meshes) {
			for (size_t i = 0; i + 2 < mesh.vertices.size(); i += 3) {
				const VertexData& va = mesh.vertices[i];
				const VertexData& vb = mesh.vertices[i + 1];
				const VertexData& vc = mesh.vertices[i + 2];
				const Vector3 a = ToVector3(va.position), b = ToVector3(vb.position), c = ToVector3(vc.position);
				// 三角形の中心に一番近いレイ上の点 → その点に一番近い三角形の上の点 → レイとの距離
				const Vector3 center = (a + b + c) / 3.0f;
				const float t = (std::max)(Vector3::Dot(center - origin, direction) / lengthSq, 0.0f);
				const Vector3 onTriangle = ClosestPointOnTriangle(origin + direction * t, a, b, c);
				const float s = (std::max)(Vector3::Dot(onTriangle - origin, direction) / lengthSq, 0.0f);
				const Vector3 offset = onTriangle - (origin + direction * s);
				const float distanceSq = Vector3::Dot(offset, offset);
				if (distanceSq >= best) continue;
				best = distanceSq;
				outPoint = onTriangle;
				outNormal = SmoothNormal(onTriangle, va, vb, vc);
				found = true;
			}
		}
		return found;
	}

	D3D12_GPU_DESCRIPTOR_HANDLE Model::GetMeshTexture(size_t index) const {
		return index < meshMaterials_.size() ? meshMaterials_[index].texture : D3D12_GPU_DESCRIPTOR_HANDLE{};
	}

	bool Model::SetTexture(const std::string& filePath) {
		if (filePath.empty()) { ResetTexture(); return true; }
		std::error_code ec;
		if (!std::filesystem::is_regular_file(filePath, ec)) return false;
		const uint32_t handle = TextureManager::Load(filePath);
		textureSrvHandleGPU_ = TextureManager::GetInstance()->GetGPUSRVHandle(handle);
		texturePath_ = filePath;
		materialOverride_ = true;
		return true;
	}

	void Model::SetTexture(uint32_t textureHandle) {
		textureSrvHandleGPU_ = TextureManager::GetInstance()->GetGPUSRVHandle(textureHandle);
		texturePath_.clear();
		materialOverride_ = true;
	}

	void Model::ResetTexture() {
		textureSrvHandleGPU_ = defaultTextureSrvHandleGPU_;
		texturePath_ = defaultTexturePath_;
		materialOverride_ = false;
	}

	void Model::SetLightingEnabled(bool enabled) {
		if (materialData_) materialData_->enableLighting = enabled ? 1 : 0;
		for (auto& mesh : meshMaterials_) if (mesh.data) mesh.data->enableLighting = enabled ? 1 : 0;
	}

	void Model::SetColor(const Vector4& color) {
		assert(materialData_); // CreateObject() 前に呼ぶと落ちる
		materialData_->color = color;
		for (auto& mesh : meshMaterials_) if (mesh.data) mesh.data->color = color;
	}

	void Model::SetShininess(float shininess) {
		assert(materialData_);
		materialData_->shininess = shininess < 0.0f ? 0.0f : shininess;
		for (auto& mesh : meshMaterials_) if (mesh.data) mesh.data->shininess = materialData_->shininess;
	}

	void Model::SetVoxelLightSize(float size) {
		assert(materialData_);
		materialData_->voxelLightSize = size < 0.0f ? 0.0f : size;
		for (auto& mesh : meshMaterials_) if (mesh.data) mesh.data->voxelLightSize = materialData_->voxelLightSize;
	}

	void Model::SetSpecularColor(const Vector3& color) {
		assert(materialData_);
		materialData_->specularColor = color;
		for (auto& mesh : meshMaterials_) if (mesh.data) mesh.data->specularColor = color;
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
