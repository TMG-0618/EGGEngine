#include "EGGEngine/AI/BehaviorTreeWorld.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/Scripting/ScriptComponent.h"
#include "EGGEngine/Scripting/ScriptEngine.h"

namespace EGGEngine {

    namespace {

        using AI::BTValue;

        // ---- C++ のコンポーネントの値 1 つを、名前で読む / 書く (Reflect) ----
        class ValueAccessVisitor final : public PropertyVisitor {
        public:
            ValueAccessVisitor(const std::string& target, bool write, BTValue& value) : target_(target), write_(write), value_(value) {}
            bool Found() const { return found_; }

            void Float(const char* name, float& v, float) override {
                if (!Hit(name)) return;
                if (write_) v = value_.AsNumber(); else value_ = BTValue::Number(v);
            }
            void Int(const char* name, int& v) override {
                if (!Hit(name)) return;
                if (write_) v = static_cast<int>(std::lround(value_.AsNumber())); else value_ = BTValue::Number(static_cast<float>(v));
            }
            void Bool(const char* name, bool& v) override {
                if (!Hit(name)) return;
                if (write_) v = value_.AsBool(); else value_ = BTValue::Bool(v);
            }
            void Key(const char* name, uint8_t& code) override {
                if (!Hit(name)) return;
                if (write_) code = static_cast<uint8_t>((std::clamp)(static_cast<int>(value_.AsNumber()), 0, 255));
                else value_ = BTValue::Number(static_cast<float>(code));
            }
            void Vec3(const char* name, Vector3& v, float) override {
                if (!Hit(name)) return;
                if (write_) { const AI::BTVec x = value_.AsVector(); v = Vector3(x.x, x.y, x.z); }
                else value_ = BTValue::Vector(v.x, v.y, v.z);
            }
            void Color(const char* name, Vector4& v) override {
                if (!Hit(name)) return;
                if (write_) { const AI::BTVec x = value_.AsVector(); v.x = x.x; v.y = x.y; v.z = x.z; }
                else value_ = BTValue::Vector(v.x, v.y, v.z);
            }
            void ObjectRef(const char* name, uint32_t& id) override {
                if (!Hit(name)) return;
                if (write_) id = value_.kind == BTValue::Kind::Object ? value_.object : static_cast<uint32_t>((std::max)(0.0f, value_.AsNumber()));
                else value_ = BTValue::Object(id);
            }
            void Choice(const char* name, std::string& v, const std::vector<std::string>&) override { Text(name, v); }
            void String(const char* name, std::string& v) override { Text(name, v); }
            void Asset(const char* name, std::string& v, const char*) override { Text(name, v); }
            void Text(const char* name, std::string& v) override {
                if (!Hit(name)) return;
                if (write_) v = value_.ToString(); else value_ = BTValue::String(v);
            }
            void Json(const char*, nlohmann::json&) override {}

        private:
            bool Hit(const char* name) {
                if (found_ || !name || target_ != name) return false;
                found_ = true;
                return true;
            }
            std::string target_;
            bool write_;
            BTValue& value_;
            bool found_ = false;
        };

        // ---- C++ のコンポーネントの値の一覧 ----
        class FieldListVisitor final : public PropertyVisitor {
        public:
            std::vector<BTSchema::FieldEntry> fields;
            void Float(const char* n, float&, float) override { Add(n, "float"); }
            void Int(const char* n, int&) override { Add(n, "int"); }
            void Bool(const char* n, bool&) override { Add(n, "bool"); }
            void Key(const char* n, uint8_t&) override { Add(n, "key"); }
            void Vec3(const char* n, Vector3&, float) override { Add(n, "Vector3"); }
            void Color(const char* n, Vector4&) override { Add(n, "Color"); }
            void ObjectRef(const char* n, uint32_t&) override { Add(n, "GameObject"); }
            void Choice(const char* n, std::string&, const std::vector<std::string>&) override { Add(n, "choice"); }
            void String(const char* n, std::string&) override { Add(n, "string"); }
            void Text(const char* n, std::string&) override { Add(n, "string"); }
            void Asset(const char* n, std::string&, const char*) override { Add(n, "asset"); }
            void Json(const char*, nlohmann::json&) override {}
        private:
            void Add(const char* name, const char* type) {
                if (!name) return;
                for (const auto& f : fields) if (f.name == name) return;
                BTSchema::FieldEntry e;
                e.name = name;
                e.type = type;
                fields.push_back(std::move(e));
            }
        };

        AI::BTVec Axis(const GameObject& go, int row) {
            const AI::BTVec fallback = row == 0 ? AI::BTVec{ 1, 0, 0 } : row == 1 ? AI::BTVec{ 0, 1, 0 } : AI::BTVec{ 0, 0, 1 };
            const Matrix4x4 m = go.GetWorldMatrix();
            AI::BTVec v{ m.m[row][0], m.m[row][1], m.m[row][2] };
            const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            if (length < 1e-6f) return fallback;
            return AI::BTVec{ v.x / length, v.y / length, v.z / length };
        }

        Vector3 ToVector3(const BTValue& v) {
            const AI::BTVec x = v.AsVector();
            return Vector3(x.x, x.y, x.z);
        }

        bool ReadTransform(GameObject go, const std::string& field, BTValue& out) {
            if (field == "exists") { out = BTValue::Bool(go.IsValid()); return true; }
            if (!go.IsValid()) return false;
            if (field == "position") { const Vector3 p = go.GetWorldPosition(); out = BTValue::Vector(p.x, p.y, p.z); return true; }
            if (field == "localPosition") { const Vector3 p = go.GetPosition(); out = BTValue::Vector(p.x, p.y, p.z); return true; }
            if (field == "rotation") { const Vector3 p = go.GetRotation(); out = BTValue::Vector(p.x, p.y, p.z); return true; }
            if (field == "scale") { const Vector3 p = go.GetScale(); out = BTValue::Vector(p.x, p.y, p.z); return true; }
            if (field == "right") { out = BTValue::Vector(Axis(go, 0)); return true; }
            if (field == "up") { out = BTValue::Vector(Axis(go, 1)); return true; }
            if (field == "forward") { out = BTValue::Vector(Axis(go, 2)); return true; }
            if (field == "active") { out = BTValue::Bool(go.IsActiveInHierarchy()); return true; }
            if (field == "name") { out = BTValue::String(go.GetName()); return true; }
            if (field == "tag") { out = BTValue::String(go.GetTag()); return true; }
            return false;
        }

        bool WriteTransform(GameObject go, const std::string& field, const BTValue& value) {
            if (!go.IsValid()) return false;
            if (field == "position") { go.SetWorldPosition(ToVector3(value)); return true; }
            if (field == "localPosition") { go.SetPosition(ToVector3(value)); return true; }
            if (field == "rotation") { go.SetRotation(ToVector3(value)); return true; }
            if (field == "scale") { go.SetScale(ToVector3(value)); return true; }
            if (field == "active") { go.SetActive(value.AsBool()); return true; }
            if (field == "tag") { go.SetTag(value.ToString()); return true; }
            return false;
        }

    } // namespace

    // ============================================================
    // コンポーネントの値
    // ============================================================
    bool ReadComponentValue(Component& component, const std::string& field, AI::BTValue& out) {
        if (auto* script = dynamic_cast<ScriptComponent*>(&component)) return script->ReadValue(field, out);
        ValueAccessVisitor v(field, false, out);
        component.Reflect(v);
        return v.Found();
    }

    bool WriteComponentValue(Component& component, const std::string& field, const AI::BTValue& value) {
        if (auto* script = dynamic_cast<ScriptComponent*>(&component)) return script->WriteValue(field, value);
        AI::BTValue copy = value;
        ValueAccessVisitor v(field, true, copy);
        component.Reflect(v);
        return v.Found();
    }

    // ============================================================
    // BehaviorTreeWorld
    // ============================================================
    uint32_t BehaviorTreeWorld::FindByName(const std::string& name) {
        if (name.empty()) return 0;
        const GameObject found = agent_.owner.FindWithName(name);
        return found.IsValid() ? found.GetId() : 0u;
    }

    uint32_t BehaviorTreeWorld::FindByTag(const std::string& tag) {
        if (tag.empty()) return 0;
        const GameObject found = agent_.owner.FindWithTag(tag);
        return found.IsValid() ? found.GetId() : 0u;
    }

    uint32_t BehaviorTreeWorld::FindChild(uint32_t parent, const std::string& name) {
        if (name.empty() || parent == 0) return 0;
        const GameObject found = agent_.owner.WithId(parent).FindInChildren(name);
        return found.IsValid() ? found.GetId() : 0u;
    }

    uint32_t BehaviorTreeWorld::Parent(uint32_t object) {
        return object ? agent_.owner.WithId(object).GetParentId() : 0u;
    }

    Component* BehaviorTreeWorld::FindComponent(uint32_t object, const std::string& component, int index) {
        if (!agent_.events || object == 0) return nullptr;
        const std::vector<Component*>* list = agent_.events->GetComponents(object);
        if (!list) return nullptr;
        int count = 0;
        // 名前が同じ物を先に (無ければ、そのクラスを継承したスクリプト)
        for (Component* c : *list) {
            if (c && c->typeName == component && count++ == index) return c;
        }
        count = 0;
        for (Component* c : *list) {
            auto* script = dynamic_cast<ScriptComponent*>(c);
            if (script && script->typeName != component && script->IsA(component) && count++ == index) return c;
        }
        return nullptr;
    }

    bool BehaviorTreeWorld::Read(uint32_t object, const std::string& component, int index, const std::string& field, AI::BTValue& out) {
        if (component == AI::kTransformComponent) return ReadTransform(agent_.owner.WithId(object), field, out);
        Component* c = FindComponent(object, component, index);
        return c && ReadComponentValue(*c, field, out);
    }

    bool BehaviorTreeWorld::Write(uint32_t object, const std::string& component, int index, const std::string& field, const AI::BTValue& value) {
        if (component == AI::kTransformComponent) return WriteTransform(agent_.owner.WithId(object), field, value);
        Component* c = FindComponent(object, component, index);
        return c && WriteComponentValue(*c, field, value);
    }

    // ============================================================
    // エディタの選択肢
    // ============================================================
    namespace BTSchema {

        std::vector<std::string> ComponentTypes() {
            std::vector<std::string> types{ AI::kTransformComponent };
            for (const auto& t : ComponentRegistry::Get().Types()) {
                if (t != AI::kTransformComponent) types.push_back(t);
            }
            return types;
        }

        std::vector<FieldEntry> Fields(const std::string& component) {
            std::vector<FieldEntry> list;
            if (component == AI::kTransformComponent) {
                for (const auto& f : AI::TransformFields()) list.push_back({ f.name, f.kind, f.description, f.writable });
                return list;
            }
            ScriptEngine* engine = ScriptEngine::GetInstance();
            if (engine->IsScriptType(component)) {
                // スクリプトはコンパイルし直すと変わるので、毎回作り直す (コンパイルの番号で覚えておく)
                static std::map<std::string, std::pair<uint32_t, std::vector<FieldEntry>>> cache;
                auto& slot = cache[component];
                if (slot.first != engine->Generation() || slot.second.empty()) {
                    slot.first = engine->Generation();
                    slot.second.clear();
                    for (const auto& p : engine->ListProperties(component)) {
                        FieldEntry e;
                        e.name = p.name;
                        e.type = p.type;
                        e.writable = p.writable;
                        if (p.isPrivate) e.description = "private";
                        slot.second.push_back(std::move(e));
                    }
                }
                return slot.second;
            }
            // C++ のコンポーネント : 1 つ作って Reflect で調べる (型ごとに 1 回だけ)
            static std::map<std::string, std::vector<FieldEntry>> cache;
            auto it = cache.find(component);
            if (it != cache.end()) return it->second;
            std::unique_ptr<Component> sample = ComponentRegistry::Get().Create(component);
            if (sample) {
                FieldListVisitor v;
                sample->Reflect(v);
                list = std::move(v.fields);
            }
            cache[component] = list;
            return list;
        }

    } // namespace BTSchema

} // namespace EGGEngine
