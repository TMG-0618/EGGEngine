#pragma once
#include <string>
#include <vector>
#include <map>
#include <wrl.h>
#include <d3d12.h>
#include "EGGEngine/Core/MyEngineTypes.h"
#include"EGGEngine/Math/Vector/Vector4/Vector4.h"

/// <summary>
/// 3Dモデル (OBJ) の読み込み・GPU リソース管理・描画クラス
///
/// 使い方:
///   Model model;
///   model.CreateObject(dxCommon, "resources", "myModel.obj");
///
///   // 毎フレーム
///   Model::PreDraw(dxCommon);
///   model.Draw(transform, camera, light);
///   Model::PostDraw();
/// </summary>
namespace EGGEngine {

	class Camera;
	class WorldTransform;

	class Model {
	public:
		// -----------------------------------------------
		// 静的メソッド (描画前後の共通設定)
		// -----------------------------------------------

		~Model();

		void PreDraw();
		void PostDraw();

		// -----------------------------------------------
		// インスタンスメソッド
		// -----------------------------------------------

		/// <summary>OBJファイルを読み込み、GPUリソースを生成する</summary>
		void CreateObject(const std::string& filename);

		/// <summary>
		/// モデルを描画する。
		/// </summary>
		/// <param name="worldTransform">このモデルのワールドトランスフォーム</param>
		/// <param name="camera">描画に使うカメラ</param>
		/// <param name="light">平行光源データ</param>
		void Draw(const WorldTransform& worldTransform,
			const Camera& camera,
			const DirectionalLight& light = {});

		//ゲッター/セッター
		ID3D12Resource* GetWVPResource() const { return wvpResource_.Get(); }
		TransformationMatrix* GetWVPData() const { return wvpData_; }
		D3D12_GPU_VIRTUAL_ADDRESS GetWVPGPUAddress() const { return wvpResource_->GetGPUVirtualAddress(); }
		const D3D12_VERTEX_BUFFER_VIEW& GetVertexBufferView(size_t index) const { return vertexBufferViews_[index]; }
		UINT GetVertexCount(size_t index) const { return UINT(modelData_.meshes[index].vertices.size()); }
		D3D12_GPU_DESCRIPTOR_HANDLE GetTextureSrvHandle() const { return textureSrvHandleGPU_; }
		void SetColor(const Vector4& color);

	private:
		// OBJ / MTLパーサ
		static ModelData         LoadObjFile(const std::string& directoryPath, const std::string& filename);
		static std::map<std::string, MaterialData>
			LoadMaterialTemplateFile(const std::string& directoryPath, const std::string& filename);

		ModelData modelData_;

		// メッシュ毎の頂点バッファ
		std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> vertexResources_;
		std::vector<D3D12_VERTEX_BUFFER_VIEW>               vertexBufferViews_;

		// マテリアル定数バッファ
		Microsoft::WRL::ComPtr<ID3D12Resource> materialResource_;
		Material* materialData_ = nullptr;

		// WVP 定数バッファ
		Microsoft::WRL::ComPtr<ID3D12Resource> wvpResource_;
		TransformationMatrix* wvpData_ = nullptr;

		// 平行光源定数バッファ
		Microsoft::WRL::ComPtr<ID3D12Resource> lightResource_;
		DirectionalLight* lightData_ = nullptr;

		// テクスチャ SRV の GPU ハンドル
		D3D12_GPU_DESCRIPTOR_HANDLE textureSrvHandleGPU_ = {};

		Microsoft::WRL::ComPtr<ID3D12Resource> textureResource_;

		static D3D12_GPU_DESCRIPTOR_HANDLE dummyTextureSrvHandleGPU_;
		static Microsoft::WRL::ComPtr<ID3D12Resource>  dummyTextureResource_;
		static bool dummyTextureInitialized_;
	};

}