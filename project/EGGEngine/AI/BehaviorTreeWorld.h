#pragma once
// ============================================================
// BehaviorTreeWorld : ビヘイビアツリーから見た「ゲームの世界」(AI::World の実装)
//   BehaviorTreeAgent が 1 つずつ持つ。GetObject / GetField / SetField がこれを通してシーンを読み書きする
//
//   値の読み書き (コンポーネント名 + 値の名前)
//     ・"Transform"           : 位置・回転・拡大率・向き・表示・名前・タグ (AI::TransformFields)
//     ・C++ のコンポーネント   : Reflect で公開している値 (Inspector に出る物)
//     ・AngelScript のクラス   : クラスの変数 (private / [HideInInspector] も) と get のプロパティ
//       (基底クラスの名前でも見つかる。Health を継承した BossHealth も "Health" で読める)
//
//   BTSchema : エディタの選択肢 (コンポーネントの一覧と、それぞれの値の一覧)
// ============================================================
#include <memory>
#include <string>
#include <vector>

#include "EGGEngine/AI/BehaviorTreeValue.h"
#include "EGGEngine/Component/Component.h"

namespace EGGEngine {

    class BehaviorTreeWorld final : public AI::World {
    public:
        explicit BehaviorTreeWorld(Component& agent) : agent_(agent) {}

        uint32_t Self() const override { return agent_.owner.GetId(); }
        uint32_t FindByName(const std::string& name) override;
        uint32_t FindByTag(const std::string& tag) override;
        uint32_t FindChild(uint32_t parent, const std::string& name) override;
        uint32_t Parent(uint32_t object) override;
        bool Read(uint32_t object, const std::string& component, int index, const std::string& field, AI::BTValue& out) override;
        bool Write(uint32_t object, const std::string& component, int index, const std::string& field, const AI::BTValue& value) override;

    private:
        Component* FindComponent(uint32_t object, const std::string& component, int index);
        Component& agent_;
    };

    // コンポーネント 1 つの値を名前で読む / 書く (C++ は Reflect、スクリプトは変数)
    bool ReadComponentValue(Component& component, const std::string& field, AI::BTValue& out);
    bool WriteComponentValue(Component& component, const std::string& field, const AI::BTValue& value);

    namespace BTSchema {
        struct FieldEntry {
            std::string name;
            std::string type;           // 表示用 ("float" "Vector3" など)
            std::string description;
            bool writable = true;
        };
        // "Transform" と、登録されている全部のコンポーネント (スクリプトも)
        std::vector<std::string> ComponentTypes();
        // component の値の一覧
        std::vector<FieldEntry> Fields(const std::string& component);
    }

} // namespace EGGEngine
