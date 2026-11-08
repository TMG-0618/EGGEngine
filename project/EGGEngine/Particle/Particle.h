#pragma once
#include <vector>
#include <string>
#include <wrl.h>
#include <d3d12.h>
#include "EGGEngine/Core/MyEngineTypes.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"
#include"EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"
#include "EGGEngine/Light/Light.h"
#include<memory>

/// <summary>
/// Instancing描画によるパーティクル群を扱うクラス。
/// 1つのParticleインスタンスが「同じ見た目(頂点形状・テクスチャ)を持つ
/// 複数のパーティクル(最大maxInstance個)」をまとめて描画する。
///
/// 使い方:
///   Particle* particle = Particle::Create(kNumMaxInstance, "resources/circle.png");
///   particle->SetInstanceCount(10);
///   particle->GetTransform(0).translate = { 0.0f, 1.0f, 0.0f };
///   // 毎フレーム
///   particle->Update(camera);
///   particle->Draw();
/// </summary>
namespace EGGEngine {

	class Camera;

	class Particle {
	public:
		/// <summary>1パーティクル分のTransform (WorldTransformの簡易版)</summary>
		struct Transform {
			Vector3 scale = { 1.0f, 1.0f, 1.0f };
			Vector3 rotate = { 0.0f, 0.0f, 0.0f };
			Vector3 translate = { 0.0f, 0.0f, 0.0f };
		};

		// -----------------------------------------------
		// 静的ファクトリメソッド
		// -----------------------------------------------

		/// <summary>
		/// パーティクル群を生成する。
		/// </summary>
		/// <param name="maxInstance">同時に描画できる最大インスタンス数</param>
		/// <param name="textureFilePath">貼り付けるテクスチャ (空ならダミーの白テクスチャ)</param>
		static std::unique_ptr<Particle> Create(uint32_t maxInstance, const std::string& textureFilePath = "");

		/// <summary>
		/// EGGEngine::Finalize() の直前に呼ぶ。
		/// static メンバリソース (dummyTexture) をデバイス破棄前に解放する。
		/// </summary>
		static void StaticFinalize();

		~Particle();

		// -----------------------------------------------
		// インスタンスメソッド
		// -----------------------------------------------

		/// <summary>
		/// 有効なインスタンス数を設定する。maxInstanceを超えることはできない。
		/// </summary>
		void SetInstanceCount(uint32_t count);
		uint32_t GetInstanceCount() const { return numInstance_; }
		uint32_t GetMaxInstanceCount() const { return maxInstance_; }

		/// <summary>index番目のパーティクルのTransformを取得する (書き換え可能)</summary>
		Transform& GetTransform(uint32_t index);

		/// <summary>
		/// 全パーティクルの経過時間・位置・色(フェード)を更新し、GPUバッファに書き込む。
		/// </summary>
		/// <param name="deltaTime">1フレームあたりの経過秒数</param>
		void Update(const Camera& camera, float deltaTime);

		/// <summary>Particle用RootSignature/PSOをセットして描画する</summary>
		void Draw();

		/// <summary>
		/// 空いている(寿命が尽きている、または未使用の)枠を1つ探して、
		/// 指定パラメータでパーティクルを1つ生成する。
		/// 空きが無い場合は何もせず false を返す。
		/// </summary>
		/// <param name="position">初期位置</param>
		/// <param name="velocity">速度 (units/sec)</param>
		/// <param name="lifeTime">寿命(秒)</param>
		/// <param name="color">初期色(RGBA)</param>
		/// <param name="scale">初期スケール</param>
		bool Emit(const Vector3& position,
			const Vector3& velocity,
			float lifeTime,
			const Vector4& color,
			const Vector3& scale = { 1.0f, 1.0f, 1.0f });

		void SetColor(const Vector4& color);
		void SetInstanceColor(uint32_t index, const Vector4& color);

		/// <summary>index番目のパーティクルの速度を設定する</summary>
		void SetVelocity(uint32_t index, const Vector3& velocity);

		/// <summary>index番目のパーティクルの寿命(秒)を設定する。currentTimeは0にリセットされる</summary>
		void SetLifeTime(uint32_t index, float lifeTime);

		/// <summary>index番目のパーティクルが生存中か(寿命内か)</summary>
		bool IsAlive(uint32_t index) const;

		// public に追加
		/// <summary>
		/// ビルボードを有効にするか (デフォルトtrue)。
		/// trueの場合、Update()に渡されたcamera (もしくはSetBillboardTargetCameraで
		/// 指定されたcamera) の回転を追従して常にカメラを向く。
		/// </summary>
		void SetBillboardEnabled(bool enable) { billboardEnabled_ = enable; }

		/// <summary>
		/// 色の重ね方。既定は加算 (光る火花など)。暗い色 (黒っぽい煙など) は加算だと見えないので、
		/// そのときは通常の半透明 (false) にする
		/// </summary>
		void SetAdditiveBlend(bool additive) { additiveBlend_ = additive; }
		bool IsAdditiveBlend() const { return additiveBlend_; }

		/// <summary>
		/// テクスチャの明るさを透明度として使う (circle.png のように、黒背景に白い丸で透明度が無い画像用)。
		/// 加算では黒 = 足されないので丸く見えるが、通常の半透明では四角く見えてしまうので、そのときに true にする。
		/// true のとき色はテクスチャの色ではなく、パーティクルの色そのものになる
		/// </summary>
		void SetAlphaFromTextureBrightness(bool enable) { if (materialData_) materialData_->enableLighting = enable ? 1 : 0; }
		bool IsBillboardEnabled() const { return billboardEnabled_; }

		/// <summary>
		/// ビルボードの基準にするカメラを明示的に固定したい場合に呼ぶ。
		/// 通常は不要 (Update()に渡すcameraがそのまま使われる)。
		/// nullptrを渡すとUpdate()のcamera引数を使う挙動に戻る。
		/// </summary>
		void SetBillboardTargetCamera(const Camera* camera) { billboardTargetCamera_ = camera; }

		//=======================================
		// いろんな生成パターン
		//=======================================

		/// <summary>
		/// 描画だけに使う入口 : 外 (ParticleSystem など) で動かしたパーティクルを、そのまま描画用のバッファに書き込む。
		/// このクラス自身の寿命・速度の計算 (Update / Emit) は使わない。呼んだ後に Draw() で描く
		/// </summary>
		struct Instance {
			Vector3 position;   // ワールド座標
			float size;         // 大きさ (1 辺)
			float rotation;     // 板の上での回転 (ラジアン)
			Vector4 color;      // 色 (A で透明度)
		};
		void SetInstances(const Camera& camera, const Instance* instances, uint32_t count);

		void SpawnExplosionParticle(const Vector3& emitterPos, const Vector3& emitterSize,
			const Vector3& explosionVelocityMin, const Vector3& explosionVelocityMax,
			float lifeTimeMin, float lifeTimeMax,
			const int particleCount,
			const Vector4& colorMin, const Vector4& colorMax,
			const Vector3& scaleMin = {1.0f,1.0f,1.0f}, const Vector3& scaleMax = {1.0f,1.0f,1.0f});

	private:
		// Create() の中でだけ作れる鍵 (private なので、外からは作れない)
		struct PassKey { explicit PassKey() = default; };

	public:
		// std::make_unique で作れるように public にしてあるが、PassKey が要るので Create() 以外からは作れない
		explicit Particle(PassKey) {}

	private:

		void CreateVertexBuffer();
		void CreateStructuredBuffers();
		static void InitializeDummyTexture();
		Matrix4x4 ComputeBillboardRotationMatrix(const Camera& camera) const;

		// --- 頂点 (原点中心の1x1平面、XY平面上、6頂点=2三角形) ---
		Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
		D3D12_VERTEX_BUFFER_VIEW               vertexBufferView_{};
		static constexpr uint32_t kVertexCount = 6;

		// --- Material (全インスタンス共通、PS b0) ---
		Microsoft::WRL::ComPtr<ID3D12Resource> materialResource_;
		Material* materialData_ = nullptr;

		// --- gWorld: StructuredBuffer<World> (VS t0, Rootディスクリプタ) ---
		Microsoft::WRL::ComPtr<ID3D12Resource> worldResource_;
		ParticleWorld* worldData_ = nullptr; // maxInstance_ 個ぶん確保

		// --- gViewProjection: StructuredBuffer<ViewProjection> (VS t1, Rootディスクリプタ) ---
		Microsoft::WRL::ComPtr<ID3D12Resource> viewProjectionResource_;
		ParticleViewProjection* viewProjectionData_ = nullptr; // maxInstance_ 個ぶん確保

		// --- テクスチャ (PS t0, ディスクリプタテーブル) ---
		D3D12_GPU_DESCRIPTOR_HANDLE textureSrvHandleGPU_ = {};

		// --- CPU側のパーティクル情報 ---
		std::vector<Transform> transforms_;

		std::vector<Vector3> velocities_;   // パーティクル毎の速度 (units/sec)
		std::vector<float>   lifeTimes_;    // パーティクル毎の寿命 (秒)
		std::vector<float>   currentTimes_; // パーティクル毎の経過時間 (秒)

		uint32_t maxInstance_ = 0;
		uint32_t numInstance_ = 0;

		static D3D12_GPU_DESCRIPTOR_HANDLE dummyTextureSrvHandleGPU_;
		static Microsoft::WRL::ComPtr<ID3D12Resource> dummyTextureResource_;
		static bool dummyTextureInitialized_;

		Microsoft::WRL::ComPtr<ID3D12Resource> colorResource_;
		ParticleColorData* colorData_ = nullptr; // maxInstance_ 個ぶん確保

		bool billboardEnabled_ = true; // Particleはデフォルトでビルボードにしておく
		bool additiveBlend_ = true;    // 加算で描く (false = 通常の半透明)
		const Camera* billboardTargetCamera_ = nullptr; // 明示指定があればこちらを優先

		uint32_t nextSearchIndex_ = 0; // Emit()の検索開始位置 (毎回0からだと若い番号に偏るのを避ける)
	};

}