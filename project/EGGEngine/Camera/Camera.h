#pragma once
#include "EGGEngine/Core/MyEngineTypes.h"
#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"
#include <d3d12.h>
#include <type_traits>
#include <wrl.h>

namespace EGGEngine {

    // カメラと追う相手の間の物を透かす・粒子にする値 (CameraRig が決めて、モデルのピクセルシェーダーが見る。
    //   EngineResources/Shaders/CameraOcclusion.hlsli と同じ並び)。flags が 0 なら何もしない
    struct CameraOcclusionGpu {
        static constexpr uint32_t kMaxBoxes = 8;
        static constexpr uint32_t kCutout = 1u;     // 相手の周りを透かす
        static constexpr uint32_t kDissolve = 2u;   // boxes の中を粒子にする
        Vector3 target{ 0.0f, 0.0f, 0.0f };         // 追う相手 (見る所) のワールド座標
        uint32_t flags = 0;
        float cutoutRadius = 0.0f;                  // 相手のそばでの透かす半径 (m)
        float cutoutStrength = 0.0f;                // 0〜1
        float dissolveCell = 10.0f;                 // 粒の間隔 (画面のピクセル。1080p のとき)
        uint32_t boxCount = 0;
        Matrix4x4 boxes[kMaxBoxes]{};               // ワールド → 箱の中 (-1〜1)
        float amounts[kMaxBoxes]{};                 // 0〜1 (1 = 全部消える)
        float screenHeight = 1080.0f;               // 描いている画面の高さ (粒の間隔を合わせる)
        float padding[3]{};
    };

    // 雨で濡れた見た目の値 (Rain コンポーネントから SceneObjectManager が決めて、モデルのピクセルシェーダーが見る。
    //   EngineResources/Shaders/CameraOcclusion.hlsli の wet* と同じ並び。使い方は Weather.hlsli)。wetness が 0 なら何もしない
    struct WeatherGpu {
        float wetness = 0.0f;           // 0〜1 : 濡れ具合
        float rippleStrength = 0.0f;    // 波紋の強さ
        float rippleDensity = 0.0f;     // 0〜1 : 波紋の出る割合 (雨の強さ)
        float rippleSize = 0.35f;       // 波紋 1 つの大きさ (m)
        float darkening = 0.5f;         // 0〜1 : 濡れて暗くなる量
        float time = 0.0f;              // 秒 (波紋を動かす)
        float padding[2]{};
        float reflectionColor[4]{ 0.45f, 0.5f, 0.55f, 1.0f };   // 今まで通りの描き方の物に映す色 (a = 強さ)
    };
    static_assert(sizeof(WeatherGpu) == 48, "WeatherGpu は HLSL の並び (16 バイト単位) と同じ大きさにする");

    // 水たまり 1 つ (Puddle コンポーネント。Weather.hlsli の PuddleGpu と同じ並び)
    //   水たまりは、近くの上向きの面 (地形) に貼るように描く。形は水たまりのローカルの XZ の多角形 (制御点をなめらかにつないだ物)
    struct PuddleGpu {
        static constexpr uint32_t kMaxPoints = 32;
        Matrix4x4 worldToLocal;                 // ワールド → 水たまりのローカル (拡大・回転・位置の逆)
        float bounds[4]{};                      // ローカルの XZ の範囲 (minX, minZ, maxX, maxZ。ふちの湿りも含む)
        float edgeSoftness = 0.08f;             // ふちのぼかし (ローカルの長さ)
        float rimWidth = 0.25f;                 // まわりの湿った輪の幅
        float heightRange = 0.3f;               // 水たまりの面から上下これだけの面に貼る
        float pointCount = 0.0f;
        float up[3]{ 0.0f, 1.0f, 0.0f };        // 水面の向き (ワールド)
        float darkening = 0.65f;                // 0〜1 : 水の下の色が暗くなる量
        float waterColor[4]{ 0.3f, 0.27f, 0.22f, 0.25f };   // 水の色 (a = 濁り)
        float ripples = 1.0f;                   // 雨の波紋の強さ
        float padding[3]{};
        float points[kMaxPoints * 2]{};         // 形 (ローカルの x, z を順に)
    };
    static_assert(sizeof(PuddleGpu) == 400, "PuddleGpu は HLSL の並び (16 バイト単位) と同じ大きさにする");

    struct PuddleSetGpu {
        static constexpr uint32_t kMaxPuddles = 16;     // 一度に描ける水たまりの数 (カメラに近い順)
        uint32_t count = 0;
        uint32_t padding[3]{};
        PuddleGpu puddles[kMaxPuddles]{};
    };

    // 定数バッファ用データ構造体（カメラ専用）
    struct ConstBufferDataCamera {
        Matrix4x4 viewProjection; // ビュー×プロジェクション変換行列
        Vector3 worldPosition;    // カメラ (視点) のワールド座標。PS で鏡面反射の計算に使う
        float padding;
        CameraOcclusionGpu occlusion;
        WeatherGpu weather;
        PuddleSetGpu puddles;
    };
    static_assert(sizeof(ConstBufferDataCamera) == 7136, "ConstBufferDataCamera は CameraOcclusion.hlsli の struct Camera と同じ大きさにする");

    class Camera {
    public:
        // -----------------------------------------------
        // public パラメータ
        // -----------------------------------------------
        Vector3 rotate = { 0.0f, 0.0f, 0.0f };
        Vector3 translate = { 0.0f, 0.0f, -10.0f };

        float fovY = 0.45f;
        float nearZ = 0.1f;
        float farZ = 100.0f;
        float aspectRatio = 16.0f / 9.0f;

        /// <summary>
        /// カメラの正面(視線のまっすぐ先)を、画面のどこに映すか。0〜1 で、左上が (0, 0)、右下が (1, 1)。初期値は真ん中。
        /// カメラの向きは変えずに、映る絵だけを上下左右にずらす(レンズシフト / 軸ずらし)。
        /// 例: { 0.32f, 0.5f } → カメラの正面に置いたフィールドが、正面から見た形のまま、画面の左寄り(左から 32%)に映る。
        ///     (カメラ自体を横にずらすと、フィールドを斜めから見ることになり、まっすぐの物が斜めに見えてしまう)
        /// UpdateMatrix で projectionMatrix に反映される。projectionMatrix を自分で作るときは ApplyScreenCenter を使う。
        /// </summary>
        Vector2 screenCenter = { 0.5f, 0.5f };

        /// <summary>
        /// 視力値。1.0f = 正常視力（ぼやけなし）。
        /// 1.0f から離れるほど blurSigma が大きくなる。
        /// 眼鏡を通して見ている場合は effectiveVision = visionValue + correctionValue で計算される。
        /// </summary>
        float visionValue = 1.0f;

        /// <summary>カメラと追う相手の間の物を透かす・粒子にする値 (Play 中に SceneObjectManager::ApplyActiveCamera が入れる)。TransferMatrix で送る</summary>
        CameraOcclusionGpu occlusion{};

        /// <summary>雨で濡れた見た目の値 (シーンのカメラだけ。DataScene が SceneObjectManager の値を入れる)。TransferMatrix で送る</summary>
        WeatherGpu weather{};

        /// <summary>水たまり (Puddle コンポーネント。シーンのカメラだけ。DataScene が SceneObjectManager の値を入れる)。TransferMatrix で送る</summary>
        PuddleSetGpu puddles{};

        // -----------------------------------------------
        // 行列
        // -----------------------------------------------
        Matrix4x4 viewMatrix = {};
        Matrix4x4 projectionMatrix = {};
        Matrix4x4 viewProjectionMatrix = {};

        // -----------------------------------------------
        // 関数
        // -----------------------------------------------
        Camera() = default;
        ~Camera() { if (constBuffer_) constBuffer_->Unmap(0, nullptr); }

        void Initialize();
        void UpdateMatrix();

        /// <summary>
        /// 射影行列に screenCenter のずらしをかける(透視・平行投影のどちらでも使える)。
        /// screenCenter が (0.5, 0.5) なら何も変わらない。
        /// </summary>
        static Matrix4x4 ApplyScreenCenter(const Matrix4x4& projection, const Vector2& screenCenter);
        void TransferMatrix();

        /// <summary>
        /// 定数バッファ生成
        /// </summary>
        void CreateConstBuffer();
        /// <summary>
        /// マッピングする
        /// </summary>
        void Map();

        const Matrix4x4& GetViewMatrix()           const { return viewMatrix; }
        const Matrix4x4& GetProjectionMatrix()     const { return projectionMatrix; }
        const Matrix4x4& GetViewProjectionMatrix() const { return viewProjectionMatrix; }
        /// <summary>カメラ (視点) のワールド座標。ビュー行列の逆行列から求める (デバッグカメラの行列を入れたときも正しい位置になる)</summary>
        Vector3 GetWorldPosition() const;
        /// <summary>
        /// 定数バッファの取得
        /// </summary>
        /// <returns>定数バッファ</returns>
        const Microsoft::WRL::ComPtr<ID3D12Resource>& GetConstBuffer() const { return constBuffer_; }

        void Reset() { constBuffer_.Reset(); constMap_ = nullptr; }

        /// <summary>
        /// visionValue から Gaussian Blur の sigma を計算して返す。
        /// |visionValue - 1.0f| をそのまま sigma として使う（線形マッピング）。
        /// 最大 sigma はクランプで制限する。
        /// </summary>
        /// <param name="correctionValue">
        /// 眼鏡の補正値（眼鏡越しでない場合は 0.0f を渡す）
        /// </param>
        float CalcBlurSigma(float correctionValue = 0.0f) const
        {
            float effective = visionValue + correctionValue;
            float blur = fabsf(effective - 1.0f);

            // sigma のスケール係数。値を大きくするほどぼやけが強調される。
            // sigma == 1.0 のとき画面上で視認できる程度のぼやけになるよう調整する。
            constexpr float kScale = 8.0f;
            constexpr float kMaxBlur = 16.0f;

            return fminf(blur * kScale, kMaxBlur);
        }

    private:
        // 定数バッファ（ViewProjection専用）
        Microsoft::WRL::ComPtr<ID3D12Resource> constBuffer_;
        // マッピング済みアドレス
        ConstBufferDataCamera* constMap_ = nullptr;
        // コピー禁止
        Camera(const Camera&) = delete;
        Camera& operator=(const Camera&) = delete;
    };

    static_assert(!std::is_copy_assignable_v<Camera>);

}