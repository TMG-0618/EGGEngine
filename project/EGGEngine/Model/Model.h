#pragma once
#include <array>
#include <string>
#include <vector>
#include <map>
#include <wrl.h>
#include <d3d12.h>
#include<memory>
#include "EGGEngine/Core/MyEngineTypes.h"
#include"EGGEngine/Math/Vector/Vector4/Vector4.h"
#include "EGGEngine/Light/Light.h"
#include "EGGEngine/Model/FbxLoader.h"
#include "EGGEngine/Renderer/PBR/PBRTypes.h"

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
///
/// 【ブレンドモード】
///   model->SetBlendMode(Model::BlendMode::kAdd); // 加算合成など
/// </summary>
namespace EGGEngine {

	class Camera;
	class WorldTransform;
	class SkinnedModelInstance;

	class Model {
	public:
		/// <summary>
		/// ブレンドモード。DirectXCommon の既定パイプライン(RootSignature/InputLayout/シェーダ)を
		/// そのまま使い、BlendState だけ差し替えたPSOをモデル側で保持する。
		/// </summary>
		enum class BlendMode {
			kNormal = 0, // 通常αブレンド。Src * SrcA + Dest * (1 - SrcA)
			kNone,       // ブレンドなし。	Src * 1 + Dest * 0
			kAdd,        // 加算。			Src * SrcA + Dest * 1
			kSubtract,   // 減算。			Dest * 1 - Src * SrcA
			kMultiply,   // 乗算。			Src * 0 + Dest * Src
			kScreen,     // スクリーン。	Src * (1 - Dest) + Dest * 1

			kCount,
		};

		// -----------------------------------------------
		// 静的ファクトリメソッド
		// -----------------------------------------------

		/// <summary>
		/// 汎用モデルを生成する。
		/// OBJは読み込まず、Draw(worldTransform, camera, textureHandle) で
		/// テクスチャを指定した立方体として描画できる。
		/// </summary>
		static std::unique_ptr<Model> Create();

		/// <summary>
		/// OBJファイルを読み込んでモデルを生成する。
		/// </summary>
		/// <param name="filename">OBJファイル名 (例: "myModel.obj")</param>
		static  std::unique_ptr<Model> CreateFromOBJ(const std::string& filename, const std::string& directoryPath = "resources");

		/// <summary>
		/// FBX ファイルを読み込んでモデルを生成する(形・UV・法線・マテリアルの色とテクスチャ)。
		/// 向き・大きさは OBJ と同じになる(Blender から OBJ / FBX のどちらで書き出しても同じ見た目)。
		/// ※ボーン付きのモデルは、ボーン・頂点の重み・アニメーションも読む (GetSkin)。
		///   動かすには SkinnedModelInstance + DrawSkinned を使う (シーンでは ModelAnimator コンポーネントを付けるだけ)。
		/// ※CreateFromOBJ / ModelManager::Load に .fbx を渡しても、自動でこちらの読み方になる。
		/// </summary>
		/// <param name="filename">FBXファイル名 (例: "player.fbx")</param>
		/// <param name="scale">大きさの倍率(1 = FBX の単位をメートルに直した大きさ)</param>
		static std::unique_ptr<Model> CreateFromFBX(const std::string& filename, const std::string& directoryPath = "resources", float scale = 1.0f);

		/// <summary>
		/// 頂点などのデータ (ModelData) からモデルを作る (プログラムで作った形。プリミティブなど)。
		/// sourcePath は FindBySource / GetSourcePath で使う名前 (ファイルでなくてよい)
		/// </summary>
		static std::unique_ptr<Model> CreateFromModelData(const ModelData& data, const std::string& sourcePath = "");

		/// <summary>FBX から読んだときの中身の概要(ボーン数・アニメーション名など。OBJ なら空)</summary>
		const FbxModelInfo& GetFbxInfo() const { return fbxInfo_; }

		// -----------------------------------------------
		// スケルトンアニメーション (ボーン付きの FBX)
		// -----------------------------------------------

		/// <summary>ボーン・頂点の重み・アニメーション。ボーンの無いモデルなら nullptr</summary>
		const SkinnedModelData* GetSkin() const { return skin_.get(); }
		bool HasSkeleton() const { return skin_ != nullptr; }
		/// <summary>アニメーション (クリップ) の名前の一覧 (Blender のアクション / FBX のテイク)。無ければ空</summary>
		std::vector<std::string> GetAnimationNames() const;
		/// <summary>読み込んだファイルのパス ("resources/player.fbx" など)</summary>
		const std::string& GetSourcePath() const { return sourcePath_; }
		/// <summary>そのパスから読み込まれた Model (無ければ nullptr)。コンポーネントがモデルのアニメーション名を調べるのに使う</summary>
		static Model* FindBySource(const std::string& path);
		/// <summary>読み込んだメッシュのデータ (頂点はバインドポーズ)</summary>
		const ModelData& GetModelData() const { return modelData_; }
		D3D12_GPU_DESCRIPTOR_HANDLE GetMeshTexture(size_t index) const;

		/// <summary>
		/// EGGEngine::Finalize() の直前に呼ぶ。
		/// static メンバリソース (dummyTexture, ブレンド用PSO) をデバイス破棄前に解放する。
		/// </summary>
		static void StaticFinalize();

		/// <summary>
		/// ブレンドモード別の PSO を返す(まだ無ければここで作る)。
		/// Object3D 用の RootSignature を使う他の描画(UI のスプライトなど)が、αブレンドで描くために使う。
		/// </summary>
		static ID3D12PipelineState* GetBlendPipelineState(BlendMode mode);

		/// <summary>
		/// マテリアルグラフ (MaterialGraphLibrary) 用 : 頂点シェーダー・ピクセルシェーダーから、PBR のルートシグネチャで
		/// ブレンドモード別の PSO を作る (PBR の PSO と同じ設定。hdr = true ならポストプロセスの HDR の描画先用)。
		/// デバイスしか使わないので、別スレッドから呼んでよい (PBRPipeline::GetRootSignature() は先に作っておくこと)
		/// </summary>
		static bool CreatePBRPipelineStates(D3D12_SHADER_BYTECODE vs, D3D12_SHADER_BYTECODE ps, bool hdr,
			std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, static_cast<size_t>(BlendMode::kCount)>& out, std::string& error);

		// -----------------------------------------------
		// 静的メソッド (描画前後の共通設定)
		// -----------------------------------------------

		~Model();

		static void PreDraw();
		static void PostDraw();

		// -----------------------------------------------
		// インスタンスメソッド
		// -----------------------------------------------

		/// <summary>OBJ / FBX ファイルを読み込み、GPUリソースを生成する (CreateFromOBJ / CreateFromFBX の内部実装)。拡張子で読み方を決める</summary>
		void CreateObject(const std::string& filename, const std::string& directoryPath, float fbxScale = 1.0f);

		/// <summary>
		/// モデルを描画する。
		/// </summary>
		/// <param name="worldTransform">このモデルのワールドトランスフォーム</param>
		/// <param name="camera">描画に使うカメラ</param>
		/// <param name="light">平行光源データ</param>
		void Draw(const WorldTransform& worldTransform,
			const Camera& camera,
			const Light& light);

		/// <summary>
		/// 指定したテクスチャハンドルを全面に貼り付けた立方体を描画する。
		/// CreateObject() の呼び出しは不要。初回呼び出し時に内部で頂点バッファを自動生成する。
		/// </summary>
		/// <param name="worldTransform">ワールドトランスフォーム</param>
		/// <param name="camera">描画に使うカメラ</param>
		/// <param name="textureSrvHandle">貼り付けるテクスチャのハンドル</param>
		/// <param name="halfExtent">立方体の半辺長 (デフォルト 0.5f → 1×1×1)</param>
		/// <param name="light">平行光源データ</param>
		void Draw(const WorldTransform& worldTransform,
			const Camera& camera,
			uint32_t textureHandle,
			const Light& light,
			float halfExtent = 0.5f);

		//テクスチャを張り替えられるDraw
		void DrawWithTexture(const WorldTransform& worldTransform,
			const Camera& camera,
			const Light& light,
			uint32_t textureHandle);

		void DrawMeshes(const WorldTransform& worldTransform,
			const Camera& camera,
			const Light& light,
			D3D12_GPU_DESCRIPTOR_HANDLE srvHandle);

		/// <summary>
		/// アニメーションさせたポーズで描画する (instance.Update で頂点を動かしてから呼ぶ)。
		/// スキンの無いメッシュは、普通の Draw と同じ頂点で描く
		/// </summary>
		void DrawSkinned(const WorldTransform& worldTransform,
			const Camera& camera,
			const Light& light,
			const SkinnedModelInstance& instance);

		/// <summary>
		/// モデルのマテリアルの代わりに、外から渡したマテリアル (色・UV 変換などの定数バッファ) で描画する。
		/// 同じモデルを共有したまま、オブジェクトごとに色を変えるために使う (Object3d が使用)。
		/// </summary>
		/// <param name="materialAddress">Material 構造体が入った定数バッファの GPU アドレス</param>
		void DrawWithMaterial(const WorldTransform& worldTransform,
			const Camera& camera,
			const Light& light,
			D3D12_GPU_VIRTUAL_ADDRESS materialAddress);

		/// <summary>外から渡したマテリアルで、テクスチャも差し替えて描画する</summary>
		void DrawWithMaterial(const WorldTransform& worldTransform,
			const Camera& camera,
			const Light& light,
			D3D12_GPU_VIRTUAL_ADDRESS materialAddress,
			uint32_t textureHandle);

		/// <summary>
		/// PBR (物理ベース) のマテリアルで描画する (メタリック / ラフネス、ノーマルマップ、環境の映り込み)。
		/// 環境 (映り込み・環境光) は Environment (シーンの environment の設定) のものを使う。
		/// params.baseMap が空ならモデル自身のテクスチャ。skinned を渡すとアニメーションしたポーズで描く
		/// (シーンでは Material コンポーネントを付けるだけで、SceneObjectManager がこれで描く)
		/// </summary>
		void DrawPBR(const WorldTransform& worldTransform,
			const Camera& camera,
			const Light& light,
			const PBR::DrawParams& params,
			const SkinnedModelInstance* skinned = nullptr);

		/// <summary>
		/// 今まで通りの描き方に、平行光源の影 (ShadowMap) を受けて描く。影が無効なら Draw / DrawSkinned と同じ。
		/// (PBR の物は、マテリアルの receiveShadows で影を受ける)
		/// </summary>
		void DrawWithShadows(const WorldTransform& worldTransform,
			const Camera& camera,
			const Light& light,
			const SkinnedModelInstance* skinned = nullptr);

		/// <summary>
		/// 影を落とす物として、光から見た奥行きだけを描く (ShadowMap::BeginCasterPass 〜 EndCasterPass の間に呼ぶ)
		/// </summary>
		void DrawShadowCaster(const WorldTransform& worldTransform,
			D3D12_GPU_VIRTUAL_ADDRESS lightViewProjection,
			const SkinnedModelInstance* skinned = nullptr);

		/// <summary>
		/// 形だけを、渡したパイプライン (ShadowMap の影を落とす物と同じルートシグネチャ : VS b0 ワールド、b1 ビュー × プロジェクション) で描く。
		/// ポストエフェクトのマスク (付けたオブジェクトが映っている所) に使う。描画先・奥行きは呼ぶ側が決める
		/// </summary>
		void DrawSilhouette(const WorldTransform& worldTransform,
			D3D12_GPU_VIRTUAL_ADDRESS viewProjection,
			ID3D12PipelineState* pipeline,
			const SkinnedModelInstance* skinned = nullptr);

		/// <summary>
		/// DrawSilhouette と同じだが、ルートシグネチャを自分で渡す (0 = VS b0 ワールド、1 = VS b1 ビュー × プロジェクション、
		/// 2 = PS b0 pixelConstants (0 なら設定しない))。カメラの追う相手のシルエット (CameraSilhouette) に使う
		/// </summary>
		void DrawSilhouette(const WorldTransform& worldTransform,
			D3D12_GPU_VIRTUAL_ADDRESS viewProjection,
			ID3D12PipelineState* pipeline,
			const SkinnedModelInstance* skinned,
			ID3D12RootSignature* rootSignature,
			D3D12_GPU_VIRTUAL_ADDRESS pixelConstants);

		//ゲッター/セッター
		const D3D12_VERTEX_BUFFER_VIEW& GetVertexBufferView(size_t index) const { return vertexBufferViews_[index]; }
		UINT GetVertexCount(size_t index) const { return UINT(modelData_.meshes[index].vertices.size()); }
		D3D12_GPU_DESCRIPTOR_HANDLE GetTextureSrvHandle() const { return textureSrvHandleGPU_; }
		bool SetTexture(const std::string& filePath);
		void SetTexture(uint32_t textureHandle);
		void ResetTexture();
		const std::string& GetTexturePath() const { return texturePath_; }
		void SetColor(const Vector4& color);
		/// <summary>ライトの影響を受けるか (false でテクスチャ × 色のまま。エフェクト向け)</summary>
		void SetLightingEnabled(bool enabled);
		/// <summary>光沢度 (フォンの鏡面反射の鋭さ。大きいほど小さく鋭いハイライト)。0 = シーンのライトの標準の光沢度を使う</summary>
		void SetShininess(float shininess);
		/// <summary>ライト・影を、この大きさ (ワールドの長さ) のドットのマスごとに当てる。0 で普通 (Voxelize が使う)</summary>
		void SetVoxelLightSize(float size);
		/// <summary>鏡面反射色 (ハイライトの色)。既定は白</summary>
		void SetSpecularColor(const Vector3& color);

		/// <summary>モデル自身のマテリアル (色・ライティング・UV 変換)。まだ作られていなければ nullptr</summary>
		const Material* GetMaterial() const { return materialData_; }

		/// <summary>ブレンドモードを設定する (デフォルトは kNormal)</summary>
		void SetBlendMode(BlendMode mode) { blendMode_ = mode; }
		BlendMode GetBlendMode() const { return blendMode_; }
		/// <summary>半透明で描かれるか (ブレンドモードが「なし」以外、または色の α が 1 より小さい)</summary>
		bool IsTransparent() const { return blendMode_ != BlendMode::kNone || (materialData_ && materialData_->color.w < 0.999f); }

		void SetUVTransform(
			const Vector2& scale,
			float rotate,
			const Vector2& translate);

		/// <summary>
		/// Root ノードの行列 (glTF などで読んだモデルの、シーン全体の一番上の行列)。
		/// 描画するときにワールド行列の前に掛ける (WVP = rootMatrix * worldMatrix * viewProjection)
		/// </summary>
		const Matrix4x4& GetRootMatrix() const { return rootMatrix_; }
		/// <summary>Root ノードの行列を差し替える (アニメーションなどで動かすとき)</summary>
		void SetRootMatrix(const Matrix4x4& matrix);
		/// <summary>読み込んだノードの階層構造 (assimp で読んだモデルのみ。OBJ は Root だけ)</summary>
		const Node& GetRootNode() const { return modelData_.rootNode; }

		const Vector3& GetBoundsMin() const { return boundsMin_; }
		const Vector3& GetBoundsMax() const { return boundsMax_; }

		/// <summary>
		/// モデルのローカル座標のレイと、モデルの面との一番手前の交点を求める。
		/// outNormal は頂点の法線をなめらかにつないだ向き (面の境目でも急に変わらない)
		/// </summary>
		bool RaycastLocal(const Vector3& origin, const Vector3& direction, Vector3& outPoint, Vector3& outNormal) const;

		/// <summary>モデルの面の上で、レイに一番近い点 (レイが面に当たらないときに使う)</summary>
		bool ClosestSurfacePointToRay(const Vector3& origin, const Vector3& direction, Vector3& outPoint, Vector3& outNormal) const;

	private:
		/// <summary>描画の本体。マテリアルの定数バッファとテクスチャを指定して全メッシュを描く</summary>
		void DrawMeshesInternal(const WorldTransform& worldTransform,
			const Camera& camera,
			const Light& light,
			D3D12_GPU_DESCRIPTOR_HANDLE srvHandle,
			D3D12_GPU_VIRTUAL_ADDRESS materialAddress,
			const SkinnedModelInstance* skinned = nullptr,
			const PBR::DrawParams* pbr = nullptr,
			bool receiveShadows = false,
			bool useMeshMaterials = false);

		/// <summary>読み込んだ modelData_ から、頂点バッファ・マテリアル・テクスチャを作る</summary>
		void CreateResources();

		// OBJ / MTLパーサ
		static ModelData         LoadObjFile(const std::string& directoryPath, const std::string& filename);
		static std::map<std::string, MaterialData>
			LoadMaterialTemplateFile(const std::string& directoryPath, const std::string& filename);

		static void InitializeDummyTexture();

		/// <summary>BlendMode::kCount 種類のPSOを初回だけまとめて生成する</summary>
		static void InitializeBlendPipelines();
		/// <summary>PBR 用 (シェーダとルートシグネチャが PBR のもの) のPSOを、ブレンドモードの数だけ生成する</summary>
		static void InitializePBRPipelines();
		/// <summary>影を受ける今まで通りの描き方 (Object3dShadow.PS) のPSOを、ブレンドモードの数だけ生成する</summary>
		static void InitializeShadowReceiverPipelines();
		/// <summary>今まで通りの描き方を、ポストプロセスの HDR の描画先に描く PSO を生成する</summary>
		static void InitializeHDRBlendPipelines();

		ModelData modelData_;
		struct MeshMaterialResource {
			Microsoft::WRL::ComPtr<ID3D12Resource> resource;
			Material* data = nullptr;
			D3D12_GPU_DESCRIPTOR_HANDLE texture{};
		};

		// メッシュ毎の頂点バッファ
		std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> vertexResources_;
		std::vector<D3D12_VERTEX_BUFFER_VIEW>               vertexBufferViews_;
		std::vector<MeshMaterialResource> meshMaterials_;

		// マテリアル定数バッファ
		Microsoft::WRL::ComPtr<ID3D12Resource> materialResource_;
		Material* materialData_ = nullptr;

		// テクスチャ SRV の GPU ハンドル
		D3D12_GPU_DESCRIPTOR_HANDLE textureSrvHandleGPU_ = {};
		D3D12_GPU_DESCRIPTOR_HANDLE defaultTextureSrvHandleGPU_ = {};
		std::string texturePath_;
		std::string defaultTexturePath_;
		bool materialOverride_ = false;

		Microsoft::WRL::ComPtr<ID3D12Resource> textureResource_;

		// テクスチャ指定 Draw 用の立方体頂点バッファ
		Microsoft::WRL::ComPtr<ID3D12Resource> cubeVertexResource_;
		D3D12_VERTEX_BUFFER_VIEW               cubeVertexBufferView_{};
		float                                  cubeHalfExtent_ = 0.0f; // 生成済み半辺長 (0 = 未生成)

		static D3D12_GPU_DESCRIPTOR_HANDLE dummyTextureSrvHandleGPU_;
		static Microsoft::WRL::ComPtr<ID3D12Resource>  dummyTextureResource_;
		static bool dummyTextureInitialized_;

		// ブレンドモード別PSO (全Modelインスタンスで共有、初回Draw()時に生成)
		static bool blendPipelinesInitialized_;
		static std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, static_cast<size_t>(BlendMode::kCount)> blendPipelineStates_;
		using PipelineArray = std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, static_cast<size_t>(BlendMode::kCount)>;
		// [0] = シーンの画面 (sRGB) に描くとき、[1] = ポストプロセスの HDR の描画先に描くとき
		static bool pbrPipelinesInitialized_;
		static PipelineArray pbrPipelineStates_[2];
		static bool shadowReceiverPipelinesInitialized_;
		static PipelineArray shadowReceiverPipelineStates_[2];
		static bool hdrBlendPipelinesInitialized_;
		static PipelineArray hdrBlendPipelineStates_;

		BlendMode blendMode_ = BlendMode::kNone;

		Vector2 uvTranslate_ = { 0.0f,0.0f };
		Vector2 uvScale_ = { 1.0f,1.0f };
		float uvRotate_ = 0.0f;
		FbxModelInfo fbxInfo_;
		std::unique_ptr<SkinnedModelData> skin_;    // ボーン付きのときだけ
		std::string sourcePath_;                    // 読み込んだファイル (FindBySource 用)

		Vector3 boundsMin_{ 0,0,0 }, boundsMax_{ 0,0,0 };

		// ---- Root ノードの行列 (描画時にワールド行列の前に掛ける) ----
		Matrix4x4 rootMatrix_ = Matrix4x4::MakeIdentity();
		bool hasRootMatrix_ = false;    // 単位行列でないとき true (単位行列なら WorldTransform の定数バッファをそのまま使う)
		// rootMatrix × ワールド行列 を入れる定数バッファ。1 フレームに同じモデルを何回描いてもいいように、描くたびに 1 つずつ使う
		struct RootTransformBuffer {
			Microsoft::WRL::ComPtr<ID3D12Resource> resource;
			Matrix4x4* data = nullptr;  // [0] = World, [1] = World の逆転置行列
		};
		std::vector<RootTransformBuffer> rootTransformBuffers_;
		size_t rootTransformCursor_ = 0;
		uint64_t rootTransformFrame_ = UINT64_MAX;
		D3D12_GPU_VIRTUAL_ADDRESS PrepareWorldBuffer(const WorldTransform& worldTransform);
	};

	/// <summary>
	/// ボーン付きモデルを、オブジェクトごとに違うポーズで描くための頂点バッファ (CPU スキニングの書き込み先)。
	///   SkinnedModelInstance skin(*model);
	///   // 毎フレーム
	///   skin.Update(clipIndex, time);                 // その時間のポーズに頂点を動かす
	///   model->DrawSkinned(worldTransform, camera, light, skin);
	/// ※同じ Model を使うオブジェクトが何体いても、1 体につき 1 つ作る
	/// </summary>
	class SkinnedModelInstance {
	public:
		explicit SkinnedModelInstance(const Model& model);
		~SkinnedModelInstance();
		SkinnedModelInstance(const SkinnedModelInstance&) = delete;
		SkinnedModelInstance& operator=(const SkinnedModelInstance&) = delete;

		const Model* GetModel() const { return model_; }

		/// <summary>clip 番目のアニメーションの time 秒のポーズにする (clip = -1 でバインドポーズ)。前と同じポーズなら何もしない</summary>
		void Update(int clip, float time);

		/// <summary>
		/// ボーンのワールド行列 (モデルのローカル空間。番号は GetSkin()->bones と同じ) を外から渡して、そのポーズに頂点を動かす。
		/// 格ゲーのキャラ (FightCharacter) のように、クリップではなくプログラムで作ったポーズで動かすときに使う
		/// </summary>
		void SetBoneWorld(const std::vector<Matrix4x4>& boneWorld);

		/// <summary>メッシュ meshIndex の動かした頂点バッファ (スキンの無いメッシュは nullptr)</summary>
		const D3D12_VERTEX_BUFFER_VIEW* GetView(size_t meshIndex) const;

		/// <summary>今のポーズのボーンのワールド行列 (モデルのローカル空間。ボーンの番号は GetSkin()->bones と同じ)。剣を手に持たせるなどに使う</summary>
		const std::vector<Matrix4x4>& GetBoneWorld() const { return boneWorld_; }

	private:
		struct MeshBuffer {
			Microsoft::WRL::ComPtr<ID3D12Resource> resource;
			VertexData* mapped = nullptr;
			D3D12_VERTEX_BUFFER_VIEW view{};
		};
		const Model* model_ = nullptr;
		std::vector<MeshBuffer> meshes_;    // Model のメッシュと同じ順番 (スキンの無いメッシュは resource が空)
		std::vector<Matrix4x4> boneWorld_;
		std::vector<Matrix4x4> skinMatrices_;
		int lastClip_ = -2;
		float lastTime_ = -1.0f;
	};

}