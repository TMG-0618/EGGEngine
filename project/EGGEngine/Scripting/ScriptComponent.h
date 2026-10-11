#pragma once
// ============================================================
// ScriptComponent
//   C# で書かれたコンポーネント1つ分の「C++ 側の代理」。
//   ComponentRegistry には C# のクラス名で登録され、普通のコンポーネントと同じように
//   保存・Inspector 表示(public フィールド)・Play 中の Start / Update などが行われる。
//
//   フィールドの値は C++ 側で持つ(編集中は C# のインスタンスを作らない)。
//   Play が始まると C# のインスタンスを作り、値を渡してから Start を呼ぶ。
// ============================================================
#include <cstdint>
#include <string>
#include <vector>
#include <externals/nlohmann/json.hpp>
#include "EGGEngine/Component/Component.h"

namespace EGGEngine {

    class ScriptComponent : public Component {
    public:
        explicit ScriptComponent(std::string className);
        ~ScriptComponent() override;

        void Start() override;
        void Update(float dt) override;
        void LateUpdate(float dt) override;
        void Reflect(PropertyVisitor& v) override;

        void OnTriggerEnter(GameObject other) override { InvokeContact(0, other); }
        void OnTriggerExit(GameObject other) override { InvokeContact(1, other); }
        void OnCollisionEnter(GameObject other) override { InvokeContact(2, other); }
        void OnCollisionExit(GameObject other) override { InvokeContact(3, other); }
        void OnEvent(const std::string& name, GameObject sender) override;

        const std::string& GetScriptClassName() const { return className_; }

    private:
        struct Field {
            std::string name;
            std::string type;
            nlohmann::json value;
        };

        bool HasLiveInstance() const;
        void PushFields();
        void InvokeContact(int32_t kind, GameObject other);

        std::string className_;
        std::vector<Field> fields_;
        int32_t handle_ = 0;
        uint32_t generation_ = 0;
        bool fieldsDirty_ = true;
    };

} // namespace EGGEngine
