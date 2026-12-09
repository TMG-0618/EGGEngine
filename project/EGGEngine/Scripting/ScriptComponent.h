#pragma once
// ============================================================
// ScriptComponent
//   AngelScript で書かれたコンポーネント 1 つ分の「C++ 側の代理」。
//   ComponentRegistry にはスクリプトのクラス名で登録され、普通のコンポーネントと同じように
//   保存・Inspector 表示 (外から見える変数)・Play 中の Start / Update などが行われる。
//
//   変数の値は C++ 側で持つ (編集中はスクリプトのインスタンスを作らない)。
//   Play が始まるとインスタンスを作り、値を入れてから Start を呼ぶ
//   (別のコンポーネントの GetComponent で先に要るときは、その場で作る。Start はいつも通り呼ばれる)
// ============================================================
#include <cstdint>
#include <string>
#include <vector>
#include <externals/nlohmann/json.hpp>
#include "EGGEngine/Component/Component.h"
#include "EGGEngine/AI/BehaviorTreeValue.h"

class asIScriptObject;

namespace EGGEngine {

    struct ScriptTypeInfo;

    class ScriptComponent : public Component {
    public:
        explicit ScriptComponent(std::string className);
        ~ScriptComponent() override;

        void Start() override;
        void Update(float dt) override;
        void LateUpdate(float dt) override;
        void Reflect(PropertyVisitor& v) override;
        // ポーズ中 (mode = Pause の UIScreen が開いている間) も動かすか。
        //   スクリプトに bool runWhenPaused = true; を書くと、ポーズメニューの中の演出などに使える
        bool RunsWhenPaused() const override;

        void OnTriggerEnter(GameObject other) override { InvokeContact(0, other); }
        void OnTriggerExit(GameObject other) override { InvokeContact(1, other); }
        void OnCollisionEnter(GameObject other) override { InvokeContact(2, other); }
        void OnCollisionExit(GameObject other) override { InvokeContact(3, other); }
        void OnEvent(const std::string& name, GameObject sender) override;

        const std::string& GetScriptClassName() const { return className_; }
        // typeName のクラス (またはそれを継承したクラス) か
        bool IsA(const std::string& typeName) const;
        // スクリプトのインスタンス (Play 中だけ。無ければ作る)。参照は増やさない
        asIScriptObject* EnsureObject();
        // インスタンスを OnDestroy を呼ばずに手放す (エンジンの終了時)
        void DropObject();

        // 変数を名前で読む / 書く (ビヘイビアツリーの GetField / SetField)。
        //   Play 中はスクリプトのインスタンスの値 (private も、get のプロパティも)、編集中は Inspector の値
        bool ReadValue(const std::string& name, AI::BTValue& out);
        bool WriteValue(const std::string& name, const AI::BTValue& value);

    private:
        struct Field {
            std::string name;
            std::string type;
            nlohmann::json value;
        };

        const ScriptTypeInfo* Type() const;
        bool HasLiveObject() const;
        void PushFields();
        void InvokeContact(int kind, GameObject other);

        std::string className_;
        std::vector<Field> fields_;
        asIScriptObject* object_ = nullptr;
        uint32_t generation_ = 0;
        bool started_ = false;
        bool fieldsDirty_ = true;
    };

} // namespace EGGEngine
