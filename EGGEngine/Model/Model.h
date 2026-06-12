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
/// 【テクスチャ差し替え用の汎用モデル】
///   Model* model = Model::Create();
///   // 毎フレーム (Draw に textureHandle を渡すと立方体に貼り付けて描画)
///   model->Draw(worldTransform, camera, textureHandle);
///
/// 【OBJモデル】
///   Model* model = Model::CreateFromOBJ("myModel.obj");
///   // 毎フレーム
///   Model::PreDraw();
///   model->Draw(worldTransform, camera, light);
///   Model::PostDraw();
/// </summary>
namespace EGGEngine {

	class Camera;
	class WorldTransform;

	class Model {
	public:
		// -----------------------------------------------
		// 静的ファクトリメソッド
		// -----------------------------------------------

		/// <summary>
		/// 汎用モデルを生成する。
		/// OBJは読み込まず、Draw(worldTransform, camera, textureHandle) で
		/// テクスチャを指定した立方体として描画できる。
		/// </summary>
		static Model* Create();

		/// <summary>
		/// OBJファイルを読み込んでモデルを生成する。
		/// </summary>
		/// <param name="filename">OBJファイル名 (例: "myModel.obj")</param>
		static Model* CreateFromOBJ(const std::string& filename);

		/// <summary>
		/// EGGEngine::Finalize() の直前に呼ぶ。
		/// static メンバリソース (dummyTexture) をデバイス破棄前に解放する。
		/// </summary>
		static void StaticFinalize();

		// -----------------------------------------------
		// 静的メソッド (描画前後の共通設定)
		// -----------------------------------------------

		~Model();

		static void PreDraw();
		static void PostDraw();

		// -----------------------------------------------
		// インスタンスメソッド
		// -----------------------------------------------

		/// <summary>OBJファイルを読み込み、GPUリソースを生成する (CreateFromOBJ の内部実装)</summary>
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

		/// <summary>
		/// 指定したテクスチャハンドルを全面に貼り付けた立方体を描画する。
		/// CreateObject() の呼び出しは不要。初回呼び出し時に内部で頂点バッファを自動生成する。
		/// </summary>
		/// <param name="worldTransform">ワールドトランスフォーム</param>
		/// <param name="camera">描画に使うカメラ</param>
		/// <param name="textureSrvHandle">貼り付けるテクスチャの SRV GPU ハンドル</param>
		/// <param name="halfExtent">立方体の半辺長 (デフォルト 0.5f → 1×1×1)</param>
		/// <param name="light">平行光源データ</param>
		void Draw(const WorldTransform& worldTransform,
			const Camera& camera,
			uint32_t textureHandle,
			float halfExtent = 0.5f,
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

		// テクスチャ指定 Draw 用の立方体頂点バッファ
		Microsoft::WRL::ComPtr<ID3D12Resource> cubeVertexResource_;
		D3D12_VERTEX_BUFFER_VIEW               cubeVertexBufferView_{};
		float                                  cubeHalfExtent_ = 0.0f; // 生成済み半辺長 (0 = 未生成)

		static D3D12_GPU_DESCRIPTOR_HANDLE dummyTextureSrvHandleGPU_;
		static Microsoft::WRL::ComPtr<ID3D12Resource>  dummyTextureResource_;
		static bool dummyTextureInitialized_;
	};

}