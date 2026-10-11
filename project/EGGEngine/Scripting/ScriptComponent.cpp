#include "ScriptComponent.h"

#include <algorithm>
#include "EGGEngine/Scripting/ScriptEngine.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    namespace {

        float NumberOr(const nlohmann::json& j, float fallback) {
            return j.is_number() ? j.get<float>() : fallback;
        }

        Vector3 ToVector3(const nlohmann::json& j) {
            if (j.is_array() && j.size() == 3 && j[0].is_number() && j[1].is_number() && j[2].is_number()) {
                return Vector3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
            }
            return Vector3(0.0f, 0.0f, 0.0f);
        }

        Vector4 ToVector4(const nlohmann::json& j) {
            if (j.is_array() && j.size() == 4) {
                for (const auto& e : j) {
                    if (!e.is_number()) return Vector4{ 1.0f, 1.0f, 1.0f, 1.0f };
                }
                return Vector4{ j[0].get<float>(), j[1].get<float>(), j[2].get<float>(), j[3].get<float>() };
            }
            return Vector4{ 1.0f, 1.0f, 1.0f, 1.0f };
        }

    } // namespace

    ScriptComponent::ScriptComponent(std::string className) : className_(std::move(className)) {
        // フィールドの一覧と初期値は、C# の型情報から作る
        if (const ScriptTypeInfo* info = ScriptEngine::GetInstance()->FindType(className_)) {
            for (const auto& f : info->fields) fields_.push_back({ f.name, f.type, f.defaultValue });
        }
    }

    ScriptComponent::~ScriptComponent() {
        if (!HasLiveInstance()) return;
        ScriptEngine* engine = ScriptEngine::GetInstance();
        ScriptEngine::CallScope scope(owner, events);
        engine->Api()->DestroyInstance(handle_);
        handle_ = 0;
    }

    bool ScriptComponent::HasLiveInstance() const {
        const ScriptEngine* engine = ScriptEngine::GetInstance();
        // 読み込み直した後は、前の世代の C# インスタンスはもう無い
        return handle_ != 0 && engine->Api() != nullptr && generation_ == engine->Generation();
    }

    void ScriptComponent::Start() {
        ScriptEngine* engine = ScriptEngine::GetInstance();
        const Scripting::ManagedApi* api = engine->Api();
        if (!api || handle_ != 0) return;

        ScriptEngine::CallScope scope(owner, events);
        handle_ = api->CreateInstance(className_.c_str(), owner.GetId());
        generation_ = engine->Generation();
        if (handle_ == 0) return;
        PushFields();
        api->InvokeStart(handle_);
    }

    void ScriptComponent::Update(float dt) {
        if (!HasLiveInstance()) return;
        ScriptEngine* engine = ScriptEngine::GetInstance();
        engine->BeginFrameOnce(dt);
        ScriptEngine::CallScope scope(owner, events);
        if (fieldsDirty_) PushFields();     // Play 中に Inspector で変えた値を反映する
        engine->Api()->InvokeUpdate(handle_, dt);
    }

    void ScriptComponent::LateUpdate(float dt) {
        if (!HasLiveInstance()) return;
        ScriptEngine::CallScope scope(owner, events);
        ScriptEngine::GetInstance()->Api()->InvokeLateUpdate(handle_, dt);
    }

    void ScriptComponent::OnEvent(const std::string& name, GameObject sender) {
        if (!HasLiveInstance()) return;
        ScriptEngine::CallScope scope(owner, events);
        ScriptEngine::GetInstance()->Api()->InvokeEvent(handle_, name.c_str(), sender.GetId());
    }

    void ScriptComponent::InvokeContact(int32_t kind, GameObject other) {
        if (!HasLiveInstance()) return;
        ScriptEngine::CallScope scope(owner, events);
        ScriptEngine::GetInstance()->Api()->InvokeContact(handle_, kind, other.GetId());
    }

    // C# 側へ {"speed":5,"offset":[0,1,0],"target":12,"jumpKey":57,...} の形で渡す
    void ScriptComponent::PushFields() {
        fieldsDirty_ = false;
        if (!HasLiveInstance() || fields_.empty()) return;
        nlohmann::json values = nlohmann::json::object();
        for (const auto& f : fields_) values[f.name] = f.value;
        const std::string text = values.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        ScriptEngine::GetInstance()->Api()->SetFields(handle_, text.c_str());
    }

    void ScriptComponent::Reflect(PropertyVisitor& v) {
        for (auto& f : fields_) {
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
                v.String(n, value);
                f.value = value;
            } else if (f.type == "Vector3") {
                Vector3 value = ToVector3(f.value);
                v.Vec3(n, value, 0.1f);
                f.value = nlohmann::json::array({ value.x, value.y, value.z });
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
                Vector4 value = ToVector4(f.value);
                v.Color(n, value);
                f.value = nlohmann::json::array({ value.x, value.y, value.z, value.w });
            }
        }
        // 読み込み / Inspector での変更のどちらでも、次の Update で C# 側へ渡し直す
        fieldsDirty_ = true;
    }

} // namespace EGGEngine
