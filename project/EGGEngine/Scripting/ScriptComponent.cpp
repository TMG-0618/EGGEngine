#include "ScriptComponent.h"

#include <algorithm>
#include <angelscript.h>
#include "EGGEngine/Scripting/ScriptEngine.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    namespace {

        float NumberOr(const nlohmann::json& j, float fallback) {
            return j.is_number() ? j.get<float>() : fallback;
        }

        float ArrayAt(const nlohmann::json& j, size_t i, float fallback) {
            return j.is_array() && i < j.size() && j[i].is_number() ? j[i].get<float>() : fallback;
        }

    } // namespace

    ScriptComponent::ScriptComponent(std::string className) : className_(std::move(className)) {
        // 変数の一覧と初期値は、スクリプトの型情報から作る
        if (const ScriptTypeInfo* info = Type()) {
            for (const auto& f : info->fields) fields_.push_back({ f.name, f.type, f.defaultValue });
        }
        ScriptEngine::GetInstance()->AddLive(this);
    }

    ScriptComponent::~ScriptComponent() {
        ScriptEngine* engine = ScriptEngine::GetInstance();
        engine->RemoveLive(this);
        if (!object_) return;
        if (HasLiveObject() && started_) {
            ScriptEngine::CallScope scope(owner, events);
            if (const ScriptTypeInfo* info = Type()) engine->Call(object_, info->onDestroy, "OnDestroy");
        }
        engine->ReleaseObject(object_);
        object_ = nullptr;
    }

    void ScriptComponent::DropObject() {
        if (object_) ScriptEngine::GetInstance()->ReleaseObject(object_);
        object_ = nullptr;
    }

    const ScriptTypeInfo* ScriptComponent::Type() const {
        return ScriptEngine::GetInstance()->FindType(className_);
    }

    bool ScriptComponent::HasLiveObject() const {
        // コンパイルし直した後は、前の版のインスタンスは使わない
        return object_ != nullptr && generation_ == ScriptEngine::GetInstance()->Generation();
    }

    bool ScriptComponent::IsA(const std::string& typeName) const {
        if (typeName == className_) return true;
        const ScriptTypeInfo* info = Type();
        if (!info || !info->type) return false;
        for (asITypeInfo* t = info->type->GetBaseType(); t; t = t->GetBaseType()) {
            if (typeName == t->GetName()) return true;
        }
        return false;
    }

    asIScriptObject* ScriptComponent::EnsureObject() {
        if (HasLiveObject()) return object_;
        if (!events) return nullptr;            // 編集中 (Inspector 用に作られたとき) は作らない
        const ScriptTypeInfo* info = Type();
        if (!info) return nullptr;
        ScriptEngine* engine = ScriptEngine::GetInstance();
        if (object_) engine->ReleaseObject(object_);
        ScriptEngine::CallScope scope(owner, events);
        object_ = engine->CreateObject(*info, owner.GetId());
        generation_ = engine->Generation();
        started_ = false;
        PushFields();
        return object_;
    }

    void ScriptComponent::Start() {
        const bool hadObject = HasLiveObject();
        if (!EnsureObject() || started_) return;
        if (hadObject) PushFields();
        started_ = true;
        ScriptEngine::CallScope scope(owner, events);
        if (const ScriptTypeInfo* info = Type()) ScriptEngine::GetInstance()->Call(object_, info->start, (className_ + "::Start").c_str());
    }

    void ScriptComponent::Update(float dt) {
        if (!HasLiveObject() || !started_) return;
        ScriptEngine* engine = ScriptEngine::GetInstance();
        engine->BeginFrameOnce(dt);
        ScriptEngine::CallScope scope(owner, events);
        if (fieldsDirty_) PushFields();     // Play 中に Inspector で変えた値を反映する
        if (const ScriptTypeInfo* info = Type()) engine->CallFloat(object_, info->update, dt, "Update");
    }

    void ScriptComponent::LateUpdate(float dt) {
        if (!HasLiveObject() || !started_) return;
        ScriptEngine::CallScope scope(owner, events);
        if (const ScriptTypeInfo* info = Type()) ScriptEngine::GetInstance()->CallFloat(object_, info->lateUpdate, dt, "LateUpdate");
    }

    void ScriptComponent::OnEvent(const std::string& name, GameObject sender) {
        if (!HasLiveObject() || !started_) return;
        ScriptEngine::CallScope scope(owner, events);
        if (const ScriptTypeInfo* info = Type()) ScriptEngine::GetInstance()->CallEvent(object_, info->onEvent, name, sender.GetId());
    }

    void ScriptComponent::InvokeContact(int kind, GameObject other) {
        if (!HasLiveObject() || !started_) return;
        static const char* kNames[] = { "OnTriggerEnter", "OnTriggerExit", "OnCollisionEnter", "OnCollisionExit" };
        ScriptEngine::CallScope scope(owner, events);
        if (const ScriptTypeInfo* info = Type()) {
            ScriptEngine::GetInstance()->CallObject(object_, info->contact[kind], other.GetId(), kNames[kind]);
        }
    }

    bool ScriptComponent::ReadValue(const std::string& name, AI::BTValue& out) {
        if (events) {
            if (asIScriptObject* object = EnsureObject()) {
                ScriptEngine::CallScope scope(owner, events);
                return ScriptEngine::GetInstance()->ReadProperty(object, name, out);
            }
        }
        // 編集中 : Inspector の値
        for (const Field& f : fields_) {
            if (f.name != name) continue;
            const nlohmann::json& j = f.value;
            if (f.type == "float" || f.type == "int" || f.type == "KeyCode") out = AI::BTValue::Number(NumberOr(j, 0.0f));
            else if (f.type == "bool") out = AI::BTValue::Bool(j.is_boolean() && j.get<bool>());
            else if (f.type == "string" || f.type == "enum") out = AI::BTValue::String(j.is_string() ? j.get<std::string>() : std::string());
            else if (f.type == "Vector3" || f.type == "Vector2" || f.type == "Color") out = AI::BTValue::Vector(ArrayAt(j, 0, 0.0f), ArrayAt(j, 1, 0.0f), ArrayAt(j, 2, 0.0f));
            else if (f.type == "GameObject") out = AI::BTValue::Object(j.is_number() ? j.get<uint32_t>() : 0u);
            else return false;
            return true;
        }
        return false;
    }

    bool ScriptComponent::WriteValue(const std::string& name, const AI::BTValue& value) {
        if (!events) return false;
        asIScriptObject* object = EnsureObject();
        if (!object) return false;
        ScriptEngine::CallScope scope(owner, events);
        return ScriptEngine::GetInstance()->WriteProperty(object, name, value);
    }

    void ScriptComponent::PushFields() {
        fieldsDirty_ = false;
        const ScriptTypeInfo* info = Type();
        if (!HasLiveObject() || !info) return;
        ScriptEngine* engine = ScriptEngine::GetInstance();
        for (const Field& f : fields_) {
            for (const ScriptFieldInfo& def : info->fields) {
                if (def.name == f.name && def.type == f.type) { engine->ApplyField(object_, def, f.value); break; }
            }
        }
    }

    bool ScriptComponent::RunsWhenPaused() const {
        for (const Field& f : fields_) {
            if (f.name == "runWhenPaused") return f.value.is_boolean() && f.value.get<bool>();
        }
        return false;
    }

    void ScriptComponent::Reflect(PropertyVisitor& v) {
        const ScriptTypeInfo* info = Type();
        bool changed = false;
        for (auto& f : fields_) {
            const nlohmann::json before = f.value;
            const ScriptFieldInfo* def = nullptr;
            if (info) {
                for (const ScriptFieldInfo& d : info->fields) if (d.name == f.name) { def = &d; break; }
            }
            if (def && !def->header.empty()) v.Label(def->header.c_str());
            const char* n = f.name.c_str();
            if (f.type == "float") {
                float value = NumberOr(f.value, 0.0f);
                v.Float(n, value, 0.1f);
                f.value = value;
            } else if (f.type == "int") {
                int value = f.value.is_number() ? f.value.get<int>() : 0;
                v.Int(n, value);
                f.value = value;
            } else if (f.type == "bool") {
                bool value = f.value.is_boolean() ? f.value.get<bool>() : false;
                v.Bool(n, value);
                f.value = value;
            } else if (f.type == "string") {
                std::string value = f.value.is_string() ? f.value.get<std::string>() : std::string();
                if (def && !def->assetExtensions.empty()) v.Asset(n, value, def->assetExtensions.c_str());
                else if (def && def->multiline) v.Text(n, value);
                else v.String(n, value);
                f.value = value;
            } else if (f.type == "Vector3") {
                Vector3 value(ArrayAt(f.value, 0, 0.0f), ArrayAt(f.value, 1, 0.0f), ArrayAt(f.value, 2, 0.0f));
                v.Vec3(n, value, 0.1f);
                f.value = nlohmann::json::array({ value.x, value.y, value.z });
            } else if (f.type == "Vector2") {
                // Inspector は 3 つ並びの欄を使う (z は使わない)
                Vector3 value(ArrayAt(f.value, 0, 0.0f), ArrayAt(f.value, 1, 0.0f), 0.0f);
                v.Vec3(n, value, 0.1f);
                f.value = nlohmann::json::array({ value.x, value.y });
            } else if (f.type == "GameObject") {
                uint32_t value = f.value.is_number_unsigned() || f.value.is_number_integer() ? f.value.get<uint32_t>() : 0u;
                v.ObjectRef(n, value);
                f.value = value;
            } else if (f.type == "KeyCode") {
                const int raw = f.value.is_number() ? f.value.get<int>() : 0;
                uint8_t code = static_cast<uint8_t>((std::clamp)(raw, 0, 255));
                v.Key(n, code);
                f.value = static_cast<int>(code);
            } else if (f.type == "Color") {
                Vector4 value{ ArrayAt(f.value, 0, 1.0f), ArrayAt(f.value, 1, 1.0f), ArrayAt(f.value, 2, 1.0f), ArrayAt(f.value, 3, 1.0f) };
                v.Color(n, value);
                f.value = nlohmann::json::array({ value.x, value.y, value.z, value.w });
            } else if (f.type == "enum") {
                std::string value = f.value.is_string() ? f.value.get<std::string>() : std::string();
                if (def) {
                    if (std::find(def->options.begin(), def->options.end(), value) == def->options.end() && !def->options.empty()) {
                        value = def->options.front();
                    }
                    v.Choice(n, value, def->options);
                } else {
                    v.String(n, value);
                }
                f.value = value;
            }
            if (f.value != before) changed = true;
        }
        // 読み込み / Inspector で値が変わったら、次の Update でスクリプトへ渡し直す
        // (値を見るだけのとき (保存など) は渡さない。スクリプトが Play 中に変えた値を戻してしまわないように)
        if (changed) fieldsDirty_ = true;
    }

} // namespace EGGEngine
