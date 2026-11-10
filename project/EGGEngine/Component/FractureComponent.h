#pragma once
// ============================================================
// Fracture : モデルを分割面で切って、破片にする (割れる箱・砕ける岩など)
//
//   ・分割面 (planes) はエディタで決める : Inspector の一覧で足す / 消す / 数値で動かす、
//     Game View で面の丸をクリック → ギズモで動かす・回す。面が 1 枚も無ければ、割ったときに自動で 3 枚 (ばらばらの向き)
//     previewSpread を 0 より大きくすると、編集中のシーンで破片を外へずらして見せる (切れ方の確認用)
//   ・割るきっかけ (どれでも)
//       breakEvent  : このイベントが来たら割る (Events::Raise("名前", このオブジェクト)。eventFromAnyone をオンにすると、だれが出しても)
//       breakNow    : true にしたら割る (スクリプトから Native::SetBool(obj, "Fracture", 0, "breakNow", true))
//       ExecuteAction("Fracture") / KeyInput などの動作として (値が 0.5 より大きいとき)
//   ・割ると、元のオブジェクトは見えなくなり (子も)、破片のオブジェクト ("<名前>_Piece") が同じ所に出る
//       mode = Scatter : 中心から外へ飛び散って回り、重力で落ちて床 (割れた時の足元の高さ) で跳ね、lifetime 秒たつと縮んで消える
//       mode = Stay    : その場に置くだけ (動きはスクリプトで。名前で探せる)。lifetime が 0 なら消えない
//       destroyAfter   : 破片が消えたら、元のオブジェクトも消す
//   ・切り口は cap でふさぐ。色は capColor (a が 0 なら元の面と同じ色)
//   ・割れたときにイベント "<owner の名前>.Broken" を出す (sender = 元のオブジェクト)
//
//   ※ボーン付き (アニメーションする) モデル・ボクセル化したモデルは割らない
//   ※切り口に穴がある形 (ドーナツを横に切るなど) は、穴もふさがってしまう
// ============================================================
#include <random>
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/Model/Fracture.h"

namespace EGGEngine {

    class FractureComponent final : public ActionComponent {
    public:
        void Reflect(PropertyVisitor& v) override;
        void Start() override;
        void Update(float dt) override;
        void OnEvent(const std::string& name, GameObject sender) override;
        void Execute(float value, float dt) override;
        // 割れた後は、元のオブジェクトが見えなくても破片を動かし続ける
        bool RunsWhenInactive() const override { return broken_; }

        // 割る (もう割れていれば何もしない)。割れたら true
        bool Break();
        bool IsBroken() const { return broken_; }

        // 保存されている値から、切り方の設定を読む (SceneObjectManager が、コンポーネントを作らずに読む)
        static Fracture::Settings ReadSettings(const nlohmann::json& params);
        static float ReadPreviewSpread(const nlohmann::json& params);
        static bool ReadEnabled(const nlohmann::json& params);
        // 面の一覧 (JSON) ⇔ 面
        static std::vector<Fracture::Plane> ReadPlanes(const nlohmann::json& planes);
        static nlohmann::json WritePlanes(const std::vector<Fracture::Plane>& planes);

    private:
        struct Shard {
            GameObject object;
            Vector3 velocity{ 0.0f, 0.0f, 0.0f };
            Vector3 spinAxis{ 0.0f, 1.0f, 0.0f };
            float spinSpeed = 0.0f;                 // ラジアン / 秒
            float radius = 0.1f;                    // 床に当てるときの、中心から下の端まで (ワールド)
            Vector3 baseScale{ 1.0f, 1.0f, 1.0f };
            bool resting = false;
        };

        // ---- 設定 ----
        bool enabled_ = true;
        nlohmann::json planes_ = nlohmann::json::array();   // [{ "point": [x,y,z], "normal": [x,y,z] }, ...] (オブジェクトのローカル)
        bool cap_ = true;
        Vector4 capColor_{ 0.0f, 0.0f, 0.0f, 0.0f };
        std::string mode_ = "Scatter";
        std::string breakEvent_;
        bool eventFromAnyone_ = false;
        bool breakNow_ = false;
        float explodeForce_ = 4.0f;             // 中心から外へ飛ばす速さ
        float upForce_ = 3.0f;                  // 上へ飛ばす速さ
        float randomness_ = 0.4f;               // 飛ぶ速さ・向きのばらつき (0〜1)
        float spin_ = 360.0f;                   // 回る速さ (度 / 秒)
        float gravity_ = 12.0f;
        float bounce_ = 0.3f;                   // 床で跳ねる強さ (0〜1)
        float lifetime_ = 2.5f;                 // 破片が残る秒数 (0 = ずっと)
        float shrinkTime_ = 0.4f;               // 最後に縮んで消える秒数
        bool destroyAfter_ = true;
        float previewSpread_ = 0.0f;            // 編集中のプレビュー (破片を外へずらす量。0 = 見せない)

        // ---- 実行時 ----
        bool broken_ = false;
        float age_ = 0.0f;
        float floorY_ = 0.0f;
        std::vector<Shard> shards_;
        std::mt19937 rng_{ std::random_device{}() };
        bool finished_ = false;
    };

} // namespace EGGEngine
