#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include "EGGEngine/SceneData/SceneData.h"
#include "EGGEngine/SceneData/SceneMath.h"
#include "EGGEngine/Component/PropertyVisitor.h"

namespace EGGEngine {

    // ============================================================
    // GameObject : シーン上の1オブジェクトへの「持ち手(ハンドル)」
    //   実体のデータは SceneData 内の SceneObjectData。
    //   vector が再確保されても壊れないよう、ポインタでなく id で持ち、
    //   アクセスのたびに Find する。
    // ============================================================
    class GameObject {
    public:
        GameObject() = default;
        GameObject(SceneData* data, uint32_t id) : data_(data), id_(id) {}

        bool IsValid() const { return Data() != nullptr; }   // 削除されたら false
        uint32_t GetId() const { return id_; }

        // 同じシーンの別オブジェクトへの持ち手を作る(ターゲット指定などに使う)
        GameObject WithId(uint32_t id) const { return GameObject(data_, id); }

        const std::string& GetName() const { static const std::string kEmpty; auto* d = Data(); return d ? d->name : kEmpty; }
        const std::string& GetTag() const { static const std::string kEmpty; auto* d = Data(); return d ? d->tag : kEmpty; }

        // 有効フラグ。false の間は描画されず、(RunsWhenInactive でない)コンポーネントは動かず、トリガー判定も受けない
        bool IsActive() const { auto* d = Data(); return d && d->active; }
        void SetActive(bool active) { if (auto* d = Data()) d->active = active; }

        // ---- ローカル(親からの相対。親がいなければワールドと同じ) ----
        Vector3 GetPosition() const { auto* d = Data(); return d ? d->translate : Vector3{ 0.0f, 0.0f, 0.0f }; }
        Vector3 GetRotation() const { auto* d = Data(); return d ? d->rotate : Vector3{ 0.0f, 0.0f, 0.0f }; }   // 度
        Vector3 GetScale()    const { auto* d = Data(); return d ? d->scale : Vector3{ 1.0f, 1.0f, 1.0f }; }

        void SetPosition(const Vector3& v) { if (auto* d = Data()) d->translate = v; }
        void SetRotation(const Vector3& v) { if (auto* d = Data()) d->rotate = v; }
        void SetScale(const Vector3& v) { if (auto* d = Data()) d->scale = v; }

        void Translate(const Vector3& delta) {
            if (auto* d = Data()) { d->translate.x += delta.x; d->translate.y += delta.y; d->translate.z += delta.z; }
        }

        // ---- ワールド(親を辿った結果) ----
        Matrix4x4 GetWorldMatrix() const {
            auto* d = Data();
            return d ? ComputeWorldMatrix(*data_, *d) : Matrix4x4::MakeIdentity();
        }
        Vector3 GetWorldPosition() const {
            return Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, GetWorldMatrix());
        }
        // ワールド座標で位置を指定する(親がいれば、親からの相対位置に変換して保存する)
        void SetWorldPosition(const Vector3& worldPos) {
            auto* d = Data();
            if (!d) return;
            if (const SceneObjectData* parent = data_->Find(d->parentId)) {
                const Matrix4x4 inv = Matrix4x4::Inverse(ComputeWorldMatrix(*data_, *parent));
                d->translate = Matrix4x4::Transform(worldPos, inv);
            } else {
                d->translate = worldPos;
            }
        }

        // このオブジェクトに付いている「動作コンポーネント(ActionComponent)」の名前一覧。
        // 同じ型が複数ある場合は 2つ目以降に "#2", "#3" が付く。 例: "MoveAction", "MoveAction#2"
        // KeyInput の target 選択肢に使う。(実装は ComponentRegistry の後ろ)
        std::vector<std::string> GetActionLabels() const;

    private:
        SceneObjectData* Data() const { return data_ ? data_->Find(id_) : nullptr; }

        SceneData* data_ = nullptr;
        uint32_t id_ = 0;
    };

    // ============================================================
    // IEventSink : シーンの機能への窓口(SceneObjectManager が実装する)
    //   コンポーネントは Play 中、これを通してイベント送信・カメラ切り替えを行う
    // ============================================================
    class IEventSink {
    public:
        virtual ~IEventSink() = default;
        // 名前つきの通知を、全コンポーネントとゲーム側コード(SetEventHandler)へ配る
        virtual void RaiseEvent(const std::string& name, GameObject sender) = 0;
        // ゲーム中に使うカメラを、カメラ番号(CameraComponent::cameraIndex)で切り替える
        virtual void SetActiveCamera(int cameraIndex) = 0;
    };

    // ============================================================
    // Component : 動きの部品。Unity の MonoBehaviour 相当
    // ============================================================
    class Component {
    public:
        virtual ~Component() = default;

        virtual void Start() {}                     // Play 開始時に1回(siblings はこの時点で使える)
        virtual void Update(float /*dt*/) {}        // Play 中、毎フレーム(dt は秒)
        virtual void LateUpdate(float /*dt*/) {}    // 全コンポーネントの Update が終わった後(追従カメラなど)

        // パラメータ一覧の公開(保存・読み込み・Inspector 表示に使われる)
        virtual void Reflect(PropertyVisitor& v) = 0;

        // ---- トリガー / イベントのフック(必要なものだけ override する) ----
        virtual void OnTriggerEnter(GameObject /*other*/) {}    // トリガーコライダーに重なった瞬間
        virtual void OnTriggerExit(GameObject /*other*/) {}     // 重なりが解けた瞬間
        virtual void OnCollisionEnter(GameObject /*other*/) {}  // 非トリガーコライダー同士が接触した瞬間
        virtual void OnCollisionExit(GameObject /*other*/) {}   // 非トリガーコライダー同士の接触が解けた瞬間
        virtual void OnEvent(const std::string& /*name*/, GameObject /*sender*/) {}   // 誰かが Raise したイベント
        virtual bool RunsWhenInactive() const { return false; } // true: 無効(非表示)中も Update / イベント受信を続ける

        void Raise(const std::string& name) { if (events && !name.empty()) events->RaiseEvent(name, owner); }
        IEventSink* events = nullptr;           // Play 中に SceneObjectManager が設定する

        GameObject owner;                       // このコンポーネントが付いているオブジェクト
        std::string typeName;                   // 登録名("MoveAction" など)
        std::vector<Component*> siblings;       // 同じオブジェクトに付いている全コンポーネント(Play 中のみ)
    };

    // ============================================================
    // ActionComponent : 「値(-1〜+1)を受け取って何かをする」部品の基底
    //   入力(KeyInput など)から Execute が呼ばれる。自分では入力を読まない。
    //   → 移動・回転・ジャンプ…の「何をするか」だけをここに書く
    // ============================================================
    class ActionComponent : public Component {
    public:
        // value : 入力の強さ(キーなら -1 / 0 / +1、スティックなら連続値)
        // dt    : 秒。毎フレーム呼ばれる動作は value * speed * dt のように使う
        virtual void Execute(float value, float dt) = 0;
    };

    // ============================================================
    // ComponentRegistry : 「名前 → 生成関数」の登録簿
    // ============================================================
    class ComponentRegistry {
    public:
        static ComponentRegistry& Get() { static ComponentRegistry r; return r; }

        template <class T>
        void Register(const std::string& type) {
            if (factories_.count(type)) return;   // 二重登録は無視
            factories_[type] = []() -> std::unique_ptr<Component> { return std::make_unique<T>(); };
            isAction_[type] = std::is_base_of_v<ActionComponent, T>;
            order_.push_back(type);
        }

        std::unique_ptr<Component> Create(const std::string& type) const {
            auto it = factories_.find(type);
            if (it == factories_.end()) return nullptr;
            return it->second();
        }

        bool IsAction(const std::string& type) const {
            auto it = isAction_.find(type);
            return it != isAction_.end() && it->second;
        }

        const std::vector<std::string>& Types() const { return order_; }

    private:
        std::map<std::string, std::function<std::unique_ptr<Component>()>> factories_;
        std::map<std::string, bool> isAction_;
        std::vector<std::string> order_;
    };

    inline std::vector<std::string> GameObject::GetActionLabels() const {
        std::vector<std::string> labels;
        const SceneObjectData* d = Data();
        if (!d) return labels;
        std::map<std::string, int> count;
        for (const auto& c : d->components) {
            if (!ComponentRegistry::Get().IsAction(c.type)) continue;
            const int n = ++count[c.type];
            labels.push_back(n == 1 ? c.type : c.type + "#" + std::to_string(n));
        }
        return labels;
    }

} // namespace EGGEngine
