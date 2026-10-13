#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>
#include <wrl.h>
#include <d3d12.h>
#include "EGGEngine/Core/MyEngineTypes.h"

/// <summary>
/// 3D 空間に線を描くクラス (当たり判定の確認などのデバッグ表示用)。
/// DirectXCommon の LinePipeline を使って、ゲーム画面そのものに描く (ImGui の線ではない)。
///
///   ・太さはピクセル単位で指定する。カメラから遠くても近くても同じ太さに見える。
///     thickness <= 1 なら LinePipeline (LINE トポロジ) で 1px の線、
///     それより太い線は、同じ設定の太線用 PSO で「画面に向いた細長い四角形」として描く。
///   ・深度テストはしない (壁の向こうの当たり判定も見えるように、いつも一番手前に描く)。
///   ・Add～ で今フレーム描く線をためておき、シーンの描画が終わった後に
///     EGGEngine::Run が Flush() でまとめて描く (同じ色・同じ太さの線は 1 回の描画にまとめる)。
///
/// 使い方:
///   LineRenderer* lines = LineRenderer::GetInstance();
///   lines->SetCamera(*camera);                                   // 今フレームのカメラ (毎フレーム)
///   lines->AddLine(start, end, { 1, 0, 0, 1 });                  // 既定の太さ (kDefaultThickness px)
///   lines->AddBox(aabbMin, aabbMax, { 0, 1, 0, 1 }, 4.0f);       // 4px の AABB
///   lines->AddSphere(center, 1.0f, { 0, 0.6f, 1, 1 });
///   lines->AddCapsule(bottom, top, 0.5f, { 1, 1, 0, 1 });
///   // (Flush は EGGEngine::Run が呼ぶので不要)
///
/// SceneObjectManager を使うデータシーンでは、カメラの設定は SceneObjectManager::Draw がやる。
/// </summary>
namespace EGGEngine {

	class Camera;
	class Light;

	class LineRenderer {
	public:
		/// <summary>線の既定の太さ (ピクセル)</summary>
		static constexpr float kDefaultThickness = 3.0f;
		/// <summary>この太さ以下は LinePipeline の 1px の線で描く</summary>
		static constexpr float kThinLineThreshold = 1.0f;

		static LineRenderer* GetInstance();
		LineRenderer(const LineRenderer&) = delete;
		LineRenderer& operator=(const LineRenderer&) = delete;

		/// <summary>GPU バッファを作る。DirectXCommon / TextureManager が使えるようになった後に 1 回呼ぶ</summary>
		/// <param name="maxVertices">1 フレームに描ける頂点数 (太線 1 本 = 6 頂点、細線 1 本 = 2 頂点)</param>
		/// <param name="maxBatches">1 フレームの描画回数の上限 (色と太さの組み合わせの数)</param>
		void Initialize(size_t maxVertices = 131072, size_t maxBatches = 128);

		/// <summary>GPU バッファを解放する。DirectXCommon::Finalize() より前に呼ぶ</summary>
		void Finalize();

		// -----------------------------------------------
		// カメラ
		// -----------------------------------------------

		/// <summary>今フレームのカメラを設定する (ビュー×プロジェクション行列を覚える)</summary>
		void SetCamera(const Camera& camera);
		void SetViewProjection(const Matrix4x4& viewProjection);

		// -----------------------------------------------
		// 線をためる (座標はすべてワールド座標、色は RGBA 0～1、太さはピクセル)
		// -----------------------------------------------

		void AddLine(const Vector3& start, const Vector3& end, const Vector4& color, float thickness = kDefaultThickness);

		/// <summary>軸に沿った箱 (AABB) の 12 辺</summary>
		void AddBox(const Vector3& min, const Vector3& max, const Vector4& color, float thickness = kDefaultThickness);

		/// <summary>ローカル座標の箱 (center / size) を world 行列で変換した 12 辺 (回転した箱も描ける)</summary>
		void AddBox(const Matrix4x4& world, const Vector3& center, const Vector3& size, const Vector4& color, float thickness = kDefaultThickness);

		/// <summary>円 (center を中心に、axisU / axisV が張る平面上。axisU / axisV は直交する単位ベクトル)</summary>
		void AddCircle(const Vector3& center, const Vector3& axisU, const Vector3& axisV, float radius,
			const Vector4& color, float thickness = kDefaultThickness, int segments = 32);

		/// <summary>球 (XY・XZ・YZ の 3 つの大円)</summary>
		void AddSphere(const Vector3& center, float radius, const Vector4& color, float thickness = kDefaultThickness, int segments = 32);

		/// <summary>カプセル (線分 start～end から radius 以内の範囲)。両端の半球と、側面の 4 本の線</summary>
		void AddCapsule(const Vector3& start, const Vector3& end, float radius, const Vector4& color,
			float thickness = kDefaultThickness, int segments = 32);

		// -----------------------------------------------
		// 描画
		// -----------------------------------------------

		/// <summary>ためた線を描いて空にする。シーンの描画後、UI より前に EGGEngine::Run が呼ぶ</summary>
		void Flush();

		/// <summary>ためた線を描かずに捨てる</summary>
		void Clear() { lines_.clear(); }

		/// <summary>false にすると Add～ を無視する (全部の線をまとめて消したいとき)</summary>
		void SetEnabled(bool enabled) { enabled_ = enabled; }
		bool IsEnabled() const { return enabled_; }

	private:
		LineRenderer();
		~LineRenderer();

		struct LineCommand {
			Vector3 start;
			Vector3 end;
			Vector4 color;
			float thickness;
		};

		/// <summary>線 1 本分の頂点 (クリップ座標) を作る。描くものが無ければ 0、細線なら 2、太線なら 6 を返す</summary>
		size_t BuildVertices(const LineCommand& line, VertexData* out) const;

		/// <summary>円弧 (angleFrom～angleTo ラジアン) を線分に分けて足す</summary>
		void AddArc(const Vector3& center, const Vector3& axisU, const Vector3& axisV, float radius,
			float angleFrom, float angleTo, const Vector4& color, float thickness, int segments);

		std::vector<LineCommand> lines_;
		bool enabled_ = true;
		bool hasCamera_ = false;
		Matrix4x4 viewProjection_ = {};

		// ---- GPU リソース ----
		bool initialized_ = false;
		size_t maxVertices_ = 0;
		size_t maxBatches_ = 0;
		bool warnedOverflow_ = false;

		Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;     // 全部の線の頂点 (クリップ座標)
		VertexData* vertexData_ = nullptr;

		Microsoft::WRL::ComPtr<ID3D12Resource> materialResource_;   // 描画 1 回ごとの色 (256 バイト間隔)
		uint8_t* materialData_ = nullptr;

		// World と ViewProjection の両方に使う単位行列。
		// 頂点は CPU 側でクリップ座標まで変換してあるので、シェーダでは何も掛けない
		Microsoft::WRL::ComPtr<ID3D12Resource> identityResource_;

		std::unique_ptr<Light> light_;   // Object3D の RootSignature が要求するので用意するだけ (ライティングは切る)
		uint32_t whiteTexture_ = 0;      // 1x1 の白 (色はマテリアルの color だけで決まる)
	};

} // namespace EGGEngine
