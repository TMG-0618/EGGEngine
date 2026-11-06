#pragma once
// ============================================================
// カメラの仕組み (CameraRig / CameraArea)
//
//   CameraRig  : ゲーム用カメラ (CameraComponent と同じオブジェクト) に付ける。
//                追う相手・ふだんのカメラパターン・隠れたときの見せ方 (シルエット / 周りを透かす / 粒子化 / 内側へ入る) を決める
//   CameraArea : エンプティなどに付ける「この範囲に入ったら、カメラをこうする」。
//                範囲 (直方体 / 球 / 円柱)・優先度・パターン (追従 / 完全固定 / 位置固定で向きだけ追う / レール)・引き・画角・切り替わる時間
//                座標はエリアの中心が (0, 0, 0)、エリアの向きに合わせる (拡縮は無視)
//
//   パターン
//     Follow : 相手の位置 + followOffset × 引き (distanceScale) から相手を見る
//     Fixed  : 決めた位置・向きのまま動かない
//     LookAt : 位置は決めたまま、向きだけ相手を追う
//     Rail   : レール (ピンを通る曲線) の上の、相手に一番近い所から相手を見る
//
//   スクリプトからは CameraRigControl (Camera:: の関数) で切り替える
// ============================================================
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    namespace CameraRigMath {
        // ピンを通る曲線 (Catmull-Rom)。t は 0 〜 ピンの数 - 1 (整数の所がピン)
        Vector3 EvalRail(const std::vector<Vector3>& pins, float t);
        // 曲線を細かい点にする (1 区間 perSegment 個)
        std::vector<Vector3> SampleRail(const std::vector<Vector3>& pins, int perSegment = 16);
        // 曲線の上で point に一番近い所の t
        float ClosestOnRail(const std::vector<Vector3>& pins, const Vector3& point, int perSegment = 24);
        // ピンの JSON ([[x,y,z], ...]) ⇔ 点の並び
        std::vector<Vector3> ReadPins(const nlohmann::json& j);
        nlohmann::json WritePins(const std::vector<Vector3>& pins);
        // 向き (前の方向) → 回転 (度。X = 下向きが正、Y = ヨー、Z = 0)
        Vector3 RotationFromForward(const Vector3& forward);
        Vector3 ForwardFromRotation(const Vector3& rotationDegrees);
    }

    // カメラの姿勢 (どこから、どこを見て、どの画角で)
    struct CameraPose {
        Vector3 position{ 0.0f, 0.0f, 0.0f };
        Vector3 forward{ 0.0f, 0.0f, 1.0f };
        float fov = 0.0f;           // 度。0 = カメラの値のまま
    };

    // ------------------------------------------------------------
    // CameraArea
    // ------------------------------------------------------------
    class CameraArea : public Component {
    public:
        ~CameraArea() override;
        void Start() override;
        void Reflect(PropertyVisitor& v) override;
        bool RunsWhenInactive() const override { return false; }

        // 形
        const std::string& GetShape() const { return shape_; }
        // world 座標の点がエリアの中か
        bool Contains(const Vector3& worldPoint) const;
        int GetPriority() const { return priority_; }
        float GetBlendTime() const { return blendTime_; }
        const std::string& GetPattern() const { return pattern_; }

        // このエリアのカメラの姿勢。lookPoint = 相手の見る所 (相手の位置 + lookAtOffset)。snap = レールの上の位置を、遅れなしで合わせる
        CameraPose Evaluate(const Vector3& lookPoint, float dt, bool snap);

        // エリアのローカル (中心が 0、エリアの向き) → ワールド
        Matrix4x4 AreaMatrix() const;

        // Play 中のエリア一覧 (CameraRig が見る)
        static const std::vector<CameraArea*>& All();

    private:
        std::string shape_ = "Box";             // Box / Sphere / Cylinder
        Vector3 size_{ 10.0f, 6.0f, 10.0f };    // Box の大きさ (全体)
        float radius_ = 5.0f;                   // Sphere / Cylinder の半径
        float height_ = 6.0f;                   // Cylinder の高さ
        int priority_ = 0;                      // 重なっていたら大きい方
        std::string pattern_ = "Follow";
        float blendTime_ = 0.6f;                // このエリアに切り替わるのにかける秒数
        float fov_ = 0.0f;                      // 画角 (度)。0 = カメラの値のまま
        // Follow
        Vector3 followOffset_{ 0.0f, 4.0f, -8.0f };
        float distanceScale_ = 1.0f;            // 引き (1 = そのまま、2 = 2 倍離れる)
        // Fixed / LookAt
        Vector3 cameraPosition_{ 0.0f, 3.0f, -6.0f };   // エリアの中の座標
        Vector3 cameraRotation_{ 15.0f, 0.0f, 0.0f };   // Fixed の向き (度、エリアの向きから)
        // Rail
        nlohmann::json rail_ = nlohmann::json::array();
        float railSmoothing_ = 0.25f;           // レールの上を動く遅れ (秒)
        Vector3 railLookOffset_{ 0.0f, 0.0f, 0.0f };

        // 実行時
        float railT_ = -1.0f;
        std::vector<Vector3> railPins_;
    };

    // ------------------------------------------------------------
    // スクリプトから切り替える値 (Camera:: の関数が書く。CameraRig が毎フレーム見る)
    // ------------------------------------------------------------
    struct CameraRigControl {
        // パターンを強制する ("" = エリア / CameraRig の設定のまま)
        std::string pattern;
        bool hasFixedPose = false;
        Vector3 fixedPosition{ 0.0f, 0.0f, 0.0f };
        Vector3 fixedRotation{ 0.0f, 0.0f, 0.0f };
        bool hasLookAtPosition = false;
        Vector3 lookAtPosition{ 0.0f, 0.0f, 0.0f };
        // 上書き (-1 / 負 = そのまま)
        uint32_t target = 0;                // 0 = そのまま
        bool hasFollowOffset = false;
        Vector3 followOffset{ 0.0f, 0.0f, 0.0f };
        float distanceScale = -1.0f;
        float fov = -1.0f;
        float blendTime = -1.0f;
        int areasEnabled = -1;              // 0 / 1
        int silhouette = -1, cutout = -1, dissolve = -1, pushIn = -1;
        bool hasSilhouetteColor = false;
        Vector4 silhouetteColor{ 0.0f, 0.0f, 0.0f, 0.0f };
        uint32_t version = 0;               // 変わったら増やす (パターンが変わったら、なめらかに切り替える)

        static CameraRigControl& Get();
        // 全部「そのまま」に戻す (Play の終わりにも呼ぶ)
        void Reset() { const uint32_t next = version + 1; *this = CameraRigControl{}; version = next; }
    };

    // ------------------------------------------------------------
    // 隠れたときの見せ方の、このフレームの値 (CameraRig が書いて、描画が読む)
    // ------------------------------------------------------------
    struct CameraOcclusionFrame {
        bool active = false;
        uint32_t cameraObject = 0;      // この値を出したカメラ (今のゲーム用カメラのときだけ使う)
        uint32_t targetId = 0;
        Vector3 target{ 0.0f, 0.0f, 0.0f };
        bool silhouette = false;
        Vector4 silhouetteColor{ 0.35f, 0.75f, 1.0f, 0.65f };
        float cutoutRadius = 0.0f;      // 0 = 透かさない
        float cutoutStrength = 0.0f;    // 0〜1 (隠れていないときは 0 へ)
        struct Box { Matrix4x4 worldToBox; float amount; };
        static constexpr size_t kMaxDissolve = 8;
        std::vector<Box> dissolve;      // 粒子化している物 (最大 kMaxDissolve)
        float dissolveCell = 10.0f;     // 粒の間隔 (画面のピクセル)

        static CameraOcclusionFrame& Get();
    };

    // ------------------------------------------------------------
    // CameraRig
    // ------------------------------------------------------------
    class CameraRig : public Component {
    public:
        void Start() override;
        void LateUpdate(float dt) override;
        void Reflect(PropertyVisitor& v) override;
        ~CameraRig() override;

    private:
        CameraPose DefaultPose(const std::string& pattern, const Vector3& lookPoint, const Vector3& followOffset, float distanceScale) const;
        void UpdateOcclusion(const Vector3& lookPoint, uint32_t targetId, Vector3& eye, float dt);

        // 設定
        uint32_t targetId_ = 0;
        Vector3 lookAtOffset_{ 0.0f, 1.2f, 0.0f };
        std::string pattern_ = "Follow";        // エリアの外のパターン
        Vector3 followOffset_{ 0.0f, 4.0f, -8.0f };
        float distanceScale_ = 1.0f;
        float followDelay_ = 0.15f;             // 追いかける遅れ (秒)
        float blendTime_ = 0.6f;                // エリアの外へ出たとき切り替わる秒数
        bool useAreas_ = true;
        // 隠れたとき
        bool silhouette_ = false;
        Vector4 silhouetteColor_{ 0.35f, 0.75f, 1.0f, 0.65f };
        bool cutout_ = false;
        float cutoutRadius_ = 1.2f;
        bool dissolve_ = false;
        float dissolveDistance_ = 4.0f;         // この距離より近づくほど粒の隙間が増える
        float dissolveDotSize_ = 10.0f;         // 粒の間隔 (画面のピクセル。1080p のとき)
        bool pushIn_ = false;                   // カメラが物に埋まったら、相手側へ抜ける
        std::string occluderTag_;               // 空 = 全部の物。決めたらそのタグの物だけ
        bool debugDraw_ = false;                // 調べている線と、隠している物の箱を Game View に描く

        // 実行時
        bool snap_ = true;
        bool started_ = false;                  // Play で Start した (Inspector の一時的な物は false)
        Vector3 startPosition_{ 0.0f, 0.0f, 0.0f };    // Play を始めたときのカメラの位置・向き (エリアの外の Fixed / LookAt で使う)
        Vector3 startRotation_{ 0.0f, 0.0f, 0.0f };
        const void* source_ = nullptr;          // 今のパターンを決めている物 (エリア / this)
        std::string sourcePattern_;
        uint32_t controlVersion_ = 0;
        CameraPose current_;
        CameraPose blendFrom_;
        float blendDuration_ = 0.0f;
        float blendElapsed_ = 0.0f;
        Vector3 smoothedLook_{ 0.0f, 0.0f, 0.0f };
        Vector3 smoothedFollow_{ 0.0f, 0.0f, 0.0f };
        std::map<uint32_t, float> dissolveAmounts_;
        std::map<uint32_t, Matrix4x4> lastBoxes_;      // 消えていく途中の物の箱 (もう隠していなくても、0 になるまで使う)
        float cutoutStrength_ = 0.0f;
        float pushedIn_ = 0.0f;                 // 内側へ入った量 (戻るとき滑らかに)
    };

} // namespace EGGEngine
