#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "EGGEngine/SceneData/SceneData.h"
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

        const std::string& GetName() const { static const std::string kEmpty; auto* d = Data(); return d ? d->name : kEmpty; }

        Vector3 GetPosition() const { auto* d = Data(); return d ? d->translate : Vector3{ 0.0f, 0.0f, 0.0f }; }
        Vector3 GetRotation() const { auto* d = Data(); return d ? d->rotate : Vector3{ 0.0f, 0.0f, 0.0f }; }   // 度
        Vector3 GetScale()    const { auto* d = Data(); return d ? d->scale : Vector3{ 1.0f, 1.0f, 1.0f }; }

        void SetPosition(const Vector3& v) { if (auto* d = Data()) d->translate = v; }
        void SetRotation(const Vector3& v) { if (auto* d = Data()) d->rotate = v; }
        void SetScale(const Vector3& v) { if (auto* d = Data()) d->scale = v; }

        void Translate(const Vector3& delta) {
            if (auto* d = Data()) { d->translate.x += delta.x; d->translate.y += delta.y; d->translate.z += delta.z; }
        }

    private:
        SceneObjectData* Data() const { return data_ ? data_->Find(id_) : nullptr; }

        SceneData* data_ = nullptr;
        uint32_t id_ = 0;
    };

    // ============================================================
    // Component : 動きの部品。Unity の MonoBehaviour 相当
    // ============================================================
    class Component {
    public:
        virtual ~Component() = default;

        virtual void Start() {}                 // Play 開始時に1回
        virtual void Update(float /*dt*/) {}    // Play 中、毎フレーム(dt は秒)

        // パラメータ一覧の公開(保存・読み込み・Inspector 表示に使われる)
        virtual void Reflect(PropertyVisitor& v) = 0;

        GameObject owner;                       // このコンポーネントが付いているオブジェクト
    };

    // ============================================================
    // ComponentRegistry : 「名前 → 生成関数」の登録簿
    //   JSON の "type": "PlayerController" から実体を作る / Add Component の一覧に使う
    // ============================================================
    class ComponentRegistry {
    public:
        static ComponentRegistry& Get() { static ComponentRegistry r; return r; }

        template <class T>
        void Register(const std::string& type) {
            if (factories_.count(type)) return;   // 二重登録は無視
            factories_[type] = []() -> std::unique_ptr<Component> { return std::make_unique<T>(); };
            order_.push_back(type);
        }

        std::unique_ptr<Component> Create(const std::string& type) const {
            auto it = factories_.find(type);
            if (it == factories_.end()) return nullptr;
            return it->second();
        }

        const std::vector<std::string>& Types() const { return order_; }

    private:
        std::map<std::string, std::function<std::unique_ptr<Component>()>> factories_;
        std::vector<std::string> order_;
    };

} // namespace EGGEngine