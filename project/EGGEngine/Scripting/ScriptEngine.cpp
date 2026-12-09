#include "ScriptEngine.h"
#include "EGGEngine/DebugLog/DebugLog.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <system_error>
#include <thread>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <shellapi.h>

#include <angelscript.h>
#include "externals/angelscript/add_on/scriptbuilder/scriptbuilder.h"

#include "EGGEngine/Scripting/ScriptBindings.h"
#include "EGGEngine/Scripting/AIGuide.h"
#include "EGGEngine/Component/BuiltinComponents.h"
#include "EGGEngine/Core/ProjectPaths.h"
#include "EGGEngine/Scripting/ScriptComponent.h"
#include "EGGEngine/SceneData/SceneData.h"
#include "EGGEngine/WindowApp/WindowApp.h"
#include "EGGEngine/Component/RigidbodyComponent.h"
#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/AI/DifficultyManager.h"
#include "EGGEngine/Component/AIComponents.h"
#include "EGGEngine/Component/DamagePopup.h"
#include "EGGEngine/Component/HitEffect.h"
#include "EGGEngine/Component/AnimatorComponent.h"
#include "EGGEngine/Input/Input.h"
#include "EGGEngine/Input/InputActions.h"
#include "EGGEngine/SceneManager/SceneManager.h"
#include "EGGEngine/Audio/Audio.h"
#include "EGGEngine/UI/UIGauge.h"
#include "EGGEngine/UI/UIValue.h"
#include "EGGEngine/UI/UIPlatform.h"
#ifdef EGG_EDITOR
#include "externals/imgui/imgui.h"
#include "EGGEngine/Editor/SceneEditor.h"
#endif

namespace fs = std::filesystem;

namespace EGGEngine {

    namespace {

        // ============================================================
        // スクリプトから呼ばれている間の「呼び出し元」
        // ============================================================
        struct ScriptContext {
            GameObject owner;
            IEventSink* events = nullptr;
            bool valid = false;
        };
        ScriptContext g_context;

        GameObject ObjectOf(uint32_t id) { return g_context.owner.WithId(id); }
        Vector3 ToVector(const ScriptApi::Vec3& v) { return Vector3(v.x, v.y, v.z); }
        ScriptApi::Vec3 FromVector(const Vector3& v) { return ScriptApi::Vec3{ v.x, v.y, v.z }; }
        Input* In() { return Input::GetInstance(); }

        double NowSeconds() {
            using namespace std::chrono;
            return duration_cast<duration<double>>(steady_clock::now().time_since_epoch()).count();
        }

        // ---- UI に出す値 (UIGauge / UIText) ----
        struct GaugeEntry {
            float value = 0.0f;
            float max = 1.0f;
            std::unique_ptr<UIGauge::Max> maxSource;
            std::unique_ptr<UIGauge::Data> dataSource;
        };
        struct NumberEntry {
            float value = 0.0f;
            std::unique_ptr<UIValue::Data> source;
        };
        struct TextEntry {
            std::string value;
            std::unique_ptr<UIValue::Data> source;
        };
        std::map<std::string, std::unique_ptr<GaugeEntry>>& Gauges() { static std::map<std::string, std::unique_ptr<GaugeEntry>> m; return m; }
        std::map<std::string, std::unique_ptr<NumberEntry>>& Numbers() { static std::map<std::string, std::unique_ptr<NumberEntry>> m; return m; }
        std::map<std::string, std::unique_ptr<TextEntry>>& Texts() { static std::map<std::string, std::unique_ptr<TextEntry>> m; return m; }

        // ============================================================
        // C++ のコンポーネントの値を名前で読み書きする (Reflect を使う)
        // ============================================================
        class AccessVisitor final : public PropertyVisitor {
        public:
            AccessVisitor(const std::string& target, bool write, ScriptApi::NativeValue& value) : target_(target), write_(write), value_(value) {}
            bool Found() const { return found_; }

            void Float(const char* name, float& v, float) override {
                if (!Hit(name)) return;
                if (write_) v = Number();
                else SetNumber(v);
            }
            void Int(const char* name, int& v) override {
                if (!Hit(name)) return;
                if (write_) v = static_cast<int>(std::lround(Number()));
                else SetNumber(static_cast<float>(v));
            }
            void Bool(const char* name, bool& v) override {
                if (!Hit(name)) return;
                if (write_) v = value_.kind == Kind::Bool ? value_.b : Number() != 0.0f;
                else { value_.b = v; value_.f = v ? 1.0f : 0.0f; value_.i = v ? 1 : 0; }
            }
            void Key(const char* name, uint8_t& code) override {
                if (!Hit(name)) return;
                if (write_) code = static_cast<uint8_t>((std::clamp)(static_cast<int>(Number()), 0, 255));
                else SetNumber(static_cast<float>(code));
            }
            void Vec3(const char* name, Vector3& v, float) override {
                if (!Hit(name)) return;
                if (write_) { if (value_.kind == Kind::Vector3) v = Vector3(value_.v.x, value_.v.y, value_.v.z); }
                else value_.v = ScriptApi::Vec3{ v.x, v.y, v.z };
            }
            void Color(const char* name, Vector4& v) override {
                if (!Hit(name)) return;
                if (write_) { if (value_.kind == Kind::Color) v = Vector4{ value_.c.r, value_.c.g, value_.c.b, value_.c.a }; }
                else value_.c = ScriptApi::Color{ v.x, v.y, v.z, v.w };
            }
            void ObjectRef(const char* name, uint32_t& id) override {
                if (!Hit(name)) return;
                if (write_) id = value_.object;
                else value_.object = id;
            }
            void Choice(const char* name, std::string& v, const std::vector<std::string>&) override { Text(name, v); }
            void String(const char* name, std::string& v) override { Text(name, v); }
            void Asset(const char* name, std::string& v, const char*) override { Text(name, v); }
            void Text(const char* name, std::string& v) override {
                if (!Hit(name)) return;
                if (write_) { if (value_.kind == Kind::String) v = value_.s; }
                else value_.s = v;
            }
            void Json(const char*, nlohmann::json&) override {}

        private:
            using Kind = ScriptApi::NativeValue::Kind;
            bool Hit(const char* name) {
                if (found_ || target_ != name) return false;
                found_ = true;
                return true;
            }
            float Number() const {
                switch (value_.kind) {
                case Kind::Int: return static_cast<float>(value_.i);
                case Kind::Bool: return value_.b ? 1.0f : 0.0f;
                default: return value_.f;
                }
            }
            void SetNumber(float v) {
                value_.f = v;
                value_.i = static_cast<int>(std::lround(v));
                value_.b = v != 0.0f;
            }
            std::string target_;
            bool write_;
            ScriptApi::NativeValue& value_;
            bool found_ = false;
        };

        // C++ のコンポーネントが公開している値の一覧 (インクルード用のクラスを作る)
        class SchemaVisitor final : public PropertyVisitor {
        public:
            std::vector<ScriptApi::NativeField> fields;
            void Float(const char* n, float&, float) override { Add(n, Kind::Float); }
            void Int(const char* n, int&) override { Add(n, Kind::Int); }
            void Bool(const char* n, bool&) override { Add(n, Kind::Bool); }
            void Key(const char* n, uint8_t&) override { Add(n, Kind::Int, true); }
            void Vec3(const char* n, Vector3&, float) override { Add(n, Kind::Vector3); }
            void Color(const char* n, Vector4&) override { Add(n, Kind::Color); }
            void ObjectRef(const char* n, uint32_t&) override { Add(n, Kind::Object); }
            void Choice(const char* n, std::string&, const std::vector<std::string>&) override { Add(n, Kind::String); }
            void String(const char* n, std::string&) override { Add(n, Kind::String); }
            void Text(const char* n, std::string&) override { Add(n, Kind::String); }
            void Asset(const char* n, std::string&, const char*) override { Add(n, Kind::String); }
            void Json(const char*, nlohmann::json&) override {}
        private:
            using Kind = ScriptApi::NativeValue::Kind;
            void Add(const char* name, Kind kind, bool isKey = false) {
                ScriptApi::NativeField f;
                f.kind = kind;
                f.isKey = isKey;
                f.name = name ? name : "";
                fields.push_back(std::move(f));
            }
        };

        // id のオブジェクトの type の index 番目 (0 から) の C++ のコンポーネント
        Component* FindNative(uint32_t id, const std::string& type, int index) {
            if (!g_context.valid || !g_context.events) return nullptr;
            const std::vector<Component*>* list = g_context.events->GetComponents(id);
            if (!list) return nullptr;
            int count = 0;
            for (Component* c : *list) {
                if (!c || c->typeName != type || dynamic_cast<ScriptComponent*>(c)) continue;
                if (count++ == index) return c;
            }
            return nullptr;
        }

        RigidbodyComponent* FindRigidbody(uint32_t id) {
            if (!g_context.valid || !g_context.events) return nullptr;
            const std::vector<Component*>* list = g_context.events->GetComponents(id);
            if (!list) return nullptr;
            for (Component* c : *list) {
                if (auto* body = dynamic_cast<RigidbodyComponent*>(c)) return body;
            }
            return nullptr;
        }

        // ============================================================
        // スクリプトの API の中身 (ScriptBindings から呼ばれる)
        // ============================================================
        class EngineBackend final : public ScriptApi::Backend {
        public:
            using Vec2 = ScriptApi::Vec2;
            using Vec3 = ScriptApi::Vec3;

            void Log(int level, const std::string& text) override { ScriptEngine::GetInstance()->AddLog(level, text); }

            bool IsValid(uint32_t id) override { return g_context.valid && ObjectOf(id).IsValid(); }
            std::string GetName(uint32_t id) override { return g_context.valid ? ObjectOf(id).GetName() : std::string(); }
            std::string GetTag(uint32_t id) override { return g_context.valid ? ObjectOf(id).GetTag() : std::string(); }
            void SetTag(uint32_t id, const std::string& tag) override { if (g_context.valid) ObjectOf(id).SetTag(tag); }
            bool IsActive(uint32_t id) override { return g_context.valid && ObjectOf(id).IsActive(); }
            bool IsActiveInHierarchy(uint32_t id) override { return g_context.valid && ObjectOf(id).IsActiveInHierarchy(); }
            void SetActive(uint32_t id, bool active) override { if (g_context.valid) ObjectOf(id).SetActive(active); }
            uint32_t FindByName(const std::string& name) override {
                return g_context.valid ? g_context.owner.FindWithName(name).GetId() : 0u;
            }
            uint32_t FindWithTag(const std::string& tag) override {
                if (!g_context.valid) return 0u;
                const GameObject found = g_context.owner.FindWithTag(tag);
                return found.IsValid() ? found.GetId() : 0u;
            }
            std::vector<uint32_t> FindAllWithTag(const std::string& tag) override {
                std::vector<uint32_t> ids;
                if (!g_context.valid) return ids;
                for (const GameObject& o : g_context.owner.FindAllWithTag(tag)) ids.push_back(o.GetId());
                return ids;
            }
            uint32_t GetParent(uint32_t id) override { return g_context.valid ? ObjectOf(id).GetParentId() : 0u; }
            uint32_t FindInChildren(uint32_t id, const std::string& name) override {
                if (!g_context.valid) return 0u;
                const GameObject found = ObjectOf(id).FindInChildren(name);
                return found.IsValid() ? found.GetId() : 0u;
            }
            std::vector<uint32_t> GetChildren(uint32_t id) override {
                std::vector<uint32_t> ids;
                if (!g_context.valid) return ids;
                for (const GameObject& o : ObjectOf(id).GetChildren()) ids.push_back(o.GetId());
                return ids;
            }

            Vec3 GetLocalPosition(uint32_t id) override { return g_context.valid ? FromVector(ObjectOf(id).GetPosition()) : Vec3{}; }
            void SetLocalPosition(uint32_t id, const Vec3& v) override { if (g_context.valid) ObjectOf(id).SetPosition(ToVector(v)); }
            Vec3 GetWorldPosition(uint32_t id) override { return g_context.valid ? FromVector(ObjectOf(id).GetWorldPosition()) : Vec3{}; }
            void SetWorldPosition(uint32_t id, const Vec3& v) override { if (g_context.valid) ObjectOf(id).SetWorldPosition(ToVector(v)); }
            Vec3 GetRotation(uint32_t id) override { return g_context.valid ? FromVector(ObjectOf(id).GetRotation()) : Vec3{}; }
            void SetRotation(uint32_t id, const Vec3& v) override { if (g_context.valid) ObjectOf(id).SetRotation(ToVector(v)); }
            ScriptApi::Quat GetRotationQuat(uint32_t id) override {
                if (!g_context.valid) return ScriptApi::Quat{ 0.0f, 0.0f, 0.0f, 1.0f };
                const ::Quaternion q = ObjectOf(id).GetRotationQuaternion();
                return ScriptApi::Quat{ q.x, q.y, q.z, q.w };
            }
            void SetRotationQuat(uint32_t id, const ScriptApi::Quat& q) override {
                if (g_context.valid) ObjectOf(id).SetRotationQuaternion(::Quaternion(q.x, q.y, q.z, q.w));
            }
            Vec3 GetScale(uint32_t id) override { return g_context.valid ? FromVector(ObjectOf(id).GetScale()) : Vec3{ 1.0f, 1.0f, 1.0f }; }
            void SetScale(uint32_t id, const Vec3& v) override { if (g_context.valid) ObjectOf(id).SetScale(ToVector(v)); }
            Vec3 GetAxis(uint32_t id, int axis) override {
                const Vec3 fallback = axis == 0 ? Vec3{ 1, 0, 0 } : axis == 1 ? Vec3{ 0, 1, 0 } : Vec3{ 0, 0, 1 };
                if (!g_context.valid || !ObjectOf(id).IsValid()) return fallback;
                const Matrix4x4 m = ObjectOf(id).GetWorldMatrix();
                const int row = (std::clamp)(axis, 0, 2);
                Vec3 v{ m.m[row][0], m.m[row][1], m.m[row][2] };
                const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
                if (length < 1e-6f) return fallback;
                return Vec3{ v.x / length, v.y / length, v.z / length };
            }

            uint32_t Instantiate(uint32_t sourceId, const Vec3& worldPosition) override {
                if (!g_context.valid || !g_context.events) return 0u;
                const GameObject created = g_context.events->Instantiate(sourceId, ToVector(worldPosition));
                return created.IsValid() ? created.GetId() : 0u;
            }
            void Destroy(uint32_t id) override { if (g_context.valid && g_context.events) g_context.events->Destroy(id); }
            void RaiseEvent(const std::string& name, uint32_t senderId) override {
                if (g_context.valid && g_context.events) g_context.events->RaiseEvent(name, ObjectOf(senderId));
            }
            // id のオブジェクトに付いている ActionComponent を label ("Type" または "Type#2") で探して Execute する
            bool ExecuteAction(uint32_t id, const std::string& label, float value) override {
                if (!g_context.valid || !g_context.events || label.empty()) return false;
                const std::vector<Component*>* list = g_context.events->GetComponents(id);
                if (!list) return false;
                std::string type = label;
                int wanted = 1;
                const size_t hash = type.rfind('#');
                if (hash != std::string::npos) {
                    wanted = (std::max)(1, std::atoi(type.c_str() + hash + 1));
                    type.erase(hash);
                }
                int count = 0;
                for (Component* c : *list) {
                    if (!c || c->typeName != type) continue;
                    auto* action = dynamic_cast<ActionComponent*>(c);
                    if (!action || ++count != wanted) continue;
                    action->Execute(value, ScriptApi::Time().deltaTime);
                    return true;
                }
                return false;
            }
            void* FindScriptObject(uint32_t id, const std::string& typeName) override {
                if (!g_context.valid || !g_context.events) return nullptr;
                const std::vector<Component*>* list = g_context.events->GetComponents(id);
                if (!list) return nullptr;
                for (Component* c : *list) {
                    auto* script = dynamic_cast<ScriptComponent*>(c);
                    if (script && script->IsA(typeName)) return script->EnsureObject();
                }
                return nullptr;
            }
            std::vector<void*> FindAllScriptObjects(const std::string& typeName) override {
                std::vector<void*> found;
                if (!g_context.valid) return found;
                for (ScriptComponent* script : ScriptEngine::GetInstance()->Live()) {
                    if (script->events != g_context.events || !script->owner.IsValid() || !script->IsA(typeName)) continue;
                    if (asIScriptObject* object = script->EnsureObject()) found.push_back(object);
                }
                return found;
            }
            std::string GetModelPath(uint32_t id) override { return g_context.valid ? ObjectOf(id).GetModelPath() : std::string(); }
            void SetModelPath(uint32_t id, const std::string& path) override { if (g_context.valid) ObjectOf(id).SetModelPath(path); }
            void SetModelColor(uint32_t id, const ScriptApi::Color& c) override {
                if (g_context.valid && g_context.events) g_context.events->SetModelColor(id, Vector4{ c.r, c.g, c.b, c.a });
            }
            bool IsVisible(uint32_t id) override {
                return !(g_context.valid && g_context.events) || g_context.events->IsObjectVisible(id);
            }

            // ---- 演出 (Effects::) ----
            template <class T>
            T* SpawnEffect(uint32_t prefab, const Vec3& world, const char* typeName) {
                if (!g_context.valid || !g_context.events) return nullptr;
                const GameObject created = g_context.events->Instantiate(prefab, ToVector(world));
                if (!created.IsValid()) return nullptr;
                const std::vector<Component*>* list = g_context.events->GetComponents(created.GetId());
                if (list) {
                    for (Component* c : *list) if (auto* typed = dynamic_cast<T*>(c)) return typed;
                }
                AddWarning("[Effects] " + ObjectOf(prefab).GetName() + " に " + typeName + " が付いていません");
                return nullptr;
            }
            void AddWarning(const std::string& text) { ScriptEngine::GetInstance()->AddLog(1, text); }
            uint32_t ShowDamagePopup(uint32_t prefab, const Vec3& world, int damage, bool strong) override {
                DamagePopup* popup = SpawnEffect<DamagePopup>(prefab, world, "DamagePopup");
                if (!popup) return 0;
                popup->Setup(ToVector(world), 0, damage, strong);
                return popup->owner.GetId();
            }
            uint32_t ShowHitEffect(uint32_t prefab, const Vec3& world, float angle, bool strong) override {
                HitEffect* effect = SpawnEffect<HitEffect>(prefab, world, "HitEffect");
                if (!effect) return 0;
                effect->Setup(ToVector(world), 0, angle, strong);
                return effect->owner.GetId();
            }

            // ---- 画面 (Screen::) ----
            int ScreenWidth() override { return WindowApp::GetInstance()->GetWidth(); }
            int ScreenHeight() override { return WindowApp::GetInstance()->GetHeight(); }
            bool ScreenIsFullscreen() override { return WindowApp::GetInstance()->IsFullscreen(); }
            void ScreenSetResolution(int width, int height, bool fullscreen) override {
                WindowApp::GetInstance()->SetResolution(width, height, fullscreen);
            }
            int ScreenModeCount() override { return static_cast<int>(WindowApp::GetInstance()->GetDisplayModes().size()); }
            int ScreenModeIndex() override { return WindowApp::GetInstance()->GetDisplayModeIndex(); }
            void ScreenSetModeIndex(int index) override { WindowApp::GetInstance()->SetDisplayModeIndex(index); }
            std::string ScreenModeName(int index) override { return WindowApp::GetInstance()->GetDisplayModeName(index); }

            // ---- シーンの描画の設定 (RenderSettings::) ----
            //   Play 中のシーンのデータ (環境・平行光源・ポストプロセス) を直接読み書きする。次のフレームから描画に反映される
            //   ※環境の source が Procedural のとき、空の色・太陽 (平行光源の向き・色・強さ) を変えると、映り込みと環境光を
            //     別スレッドで作り直す (変え続けている間は、少し遅れて追いかける)。HDRI のときは作り直さない
            bool SceneSetting(const std::string& name, bool write, ScriptApi::NativeValue& v) override {
                if (!g_context.valid || !g_context.events) return false;
                SceneData* d = g_context.events->GetPlaySceneData();
                if (!d) return false;
                using K = ScriptApi::NativeValue::Kind;
                SceneEnvironmentData& e = d->environment;
                SceneLightingData& l = d->lighting;
                ScenePostProcessData& p = d->postProcess;
                auto F = [&](float& f) {
                    if (v.kind != K::Float) return false;
                    if (write) f = v.f; else v.f = f;
                    return true;
                };
                auto Bo = [&](bool& b) {
                    if (v.kind != K::Bool) return false;
                    if (write) b = v.b; else v.b = b;
                    return true;
                };
                auto S = [&](std::string& str) {
                    if (v.kind != K::String) return false;
                    if (write) str = v.s; else v.s = str;
                    return true;
                };
                auto C = [&](Vector4& c) {
                    if (v.kind != K::Color) return false;
                    if (write) c = Vector4{ v.c.r, v.c.g, v.c.b, v.c.a };
                    else v.c = ScriptApi::Color{ c.x, c.y, c.z, c.w };
                    return true;
                };
                auto V = [&](Vector3& x) {
                    if (v.kind != K::Vector3) return false;
                    if (write) x = ToVector(v.v); else v.v = FromVector(x);
                    return true;
                };
                // 環境 (Inspector の Environment)
                if (name == "source") return S(e.source);
                if (name == "hdri") return S(e.hdri);
                if (name == "skyZenith") return C(e.skyZenith);
                if (name == "skyHorizon") return C(e.skyHorizon);
                if (name == "ground") return C(e.ground);
                if (name == "sunInSky") return Bo(e.sunInSky);
                if (name == "sunSize") return F(e.sunSize);
                if (name == "sunIntensity") return F(e.sunIntensity);
                if (name == "ambientIntensity") return F(e.diffuseIntensity);
                if (name == "reflectionIntensity") return F(e.specularIntensity);
                if (name == "rotation") return F(e.rotation);
                if (name == "background") return S(e.background);
                if (name == "skyboxIntensity") return F(e.skyboxIntensity);
                if (name == "skyboxBlur") return F(e.skyboxBlur);
                if (name == "exposure") return F(e.exposure);
                if (name == "tonemap") return S(e.tonemap);
                // 平行光源 (Inspector の Lighting)
                if (name == "lightEnabled") return Bo(l.enabled);
                if (name == "lightDirection") return V(l.direction);
                if (name == "lightColor") return C(l.color);
                if (name == "lightIntensity") return F(l.intensity);
                if (name == "minBrightness") return F(l.minBrightness);
                if (name == "shininess") return F(l.shininess);
                // ポストプロセス
                if (name == "postEnabled") return Bo(p.enabled);
                if (name == "bloom") return Bo(p.bloom);
                if (name == "bloomIntensity") return F(p.bloomIntensity);
                if (name == "bloomThreshold") return F(p.bloomThreshold);
                if (name == "bloomTint") return C(p.bloomTint);
                if (name == "temperature") return F(p.temperature);
                if (name == "tint") return F(p.tint);
                if (name == "contrast") return F(p.contrast);
                if (name == "saturation") return F(p.saturation);
                if (name == "colorFilter") return C(p.colorFilter);
                if (name == "vignetteIntensity") return F(p.vignetteIntensity);
                if (name == "grain") return F(p.grain);
                return false;
            }

            // ---- アニメーター (Animator::) ----
            AnimatorComponent* AnimatorOf(uint32_t id) {
                return dynamic_cast<AnimatorComponent*>(FindNative(id, "Animator", 0));
            }
            void AnimSetParam(uint32_t id, const std::string& name, const ScriptApi::NativeValue& v, bool trigger) override {
                AnimatorComponent* a = AnimatorOf(id);
                if (!a) return;
                using K = ScriptApi::NativeValue::Kind;
                if (trigger) { if (v.b) a->SetTrigger(name); else a->ResetTrigger(name); return; }
                switch (v.kind) {
                case K::Float: a->SetFloat(name, v.f); break;
                case K::Int:   a->SetInteger(name, v.i); break;
                case K::Bool:  a->SetBool(name, v.b); break;
                default: break;
                }
            }
            float AnimGetParam(uint32_t id, const std::string& name) override {
                AnimatorComponent* a = AnimatorOf(id);
                return a ? a->GetFloat(name) : 0.0f;
            }
            bool AnimPlay(uint32_t id, const std::string& state, float fade) override {
                AnimatorComponent* a = AnimatorOf(id);
                return a ? a->Play(state, fade) : false;
            }
            std::string AnimGetState(uint32_t id) override {
                AnimatorComponent* a = AnimatorOf(id);
                return a ? a->GetStateName() : std::string();
            }
            float AnimGetNormalizedTime(uint32_t id) override {
                AnimatorComponent* a = AnimatorOf(id);
                return a ? a->GetNormalizedTime() : 0.0f;
            }
            bool AnimIsInTransition(uint32_t id) override {
                AnimatorComponent* a = AnimatorOf(id);
                return a ? a->IsInTransition() : false;
            }
            void AnimSetSpeed(uint32_t id, float speed) override {
                if (AnimatorComponent* a = AnimatorOf(id)) a->SetSpeed(speed);
            }
            float AnimGetSpeed(uint32_t id) override {
                AnimatorComponent* a = AnimatorOf(id);
                return a ? a->GetSpeed() : 1.0f;
            }

            // ---- ビヘイビアツリー (AI::) ----
            BehaviorTreeAgent* Agent(uint32_t id) {
                return dynamic_cast<BehaviorTreeAgent*>(FindNative(id, "BehaviorTreeAgent", 0));
            }
            std::string AIGetIntent(uint32_t id) override {
                BehaviorTreeAgent* agent = Agent(id);
                return agent ? agent->GetIntent() : std::string();
            }
            void AISetIntent(uint32_t id, const std::string& intent) override {
                if (BehaviorTreeAgent* agent = Agent(id)) agent->SetIntent(intent);
            }
            void AITick(uint32_t id) override {
                if (BehaviorTreeAgent* agent = Agent(id)) agent->RequestTick();
            }
            void AISetVariable(uint32_t id, const std::string& key, const ScriptApi::NativeValue& v) override {
                BehaviorTreeAgent* agent = Agent(id);
                if (!agent) return;
                using K = ScriptApi::NativeValue::Kind;
                AI::BTValue value;
                switch (v.kind) {
                case K::Float:   value = AI::BTValue::Number(v.f); break;
                case K::Int:     value = AI::BTValue::Number(static_cast<float>(v.i)); break;
                case K::Bool:    value = AI::BTValue::Bool(v.b); break;
                case K::String:  value = AI::BTValue::String(v.s); break;
                case K::Vector3: value = AI::BTValue::Vector(v.v.x, v.v.y, v.v.z); break;
                case K::Color:   value = AI::BTValue::Vector(v.c.r, v.c.g, v.c.b); break;
                case K::Object:  value = AI::BTValue::Object(v.object); break;
                }
                agent->SetVariable(key, value);
            }
            bool AIGetVariable(uint32_t id, const std::string& key, ScriptApi::NativeValue& v) override {
                BehaviorTreeAgent* agent = Agent(id);
                AI::BTValue value;
                if (!agent || !agent->GetVariable(key, value)) return false;
                using K = ScriptApi::NativeValue::Kind;
                const AI::BTVec vec = value.AsVector();
                switch (v.kind) {
                case K::Float:   v.f = value.AsNumber(); break;
                case K::Int:     v.i = static_cast<int>(std::lround(value.AsNumber())); break;
                case K::Bool:    v.b = value.AsBool(); break;
                case K::String:  v.s = value.ToString(); break;
                case K::Vector3: v.v = ScriptApi::Vec3{ vec.x, vec.y, vec.z }; break;
                case K::Color:   v.c = ScriptApi::Color{ vec.x, vec.y, vec.z, 1.0f }; break;
                case K::Object:  v.object = value.kind == AI::BTValue::Kind::Object ? value.object : 0u; break;
                }
                return true;
            }

            bool HasRigidbody(uint32_t id) override { return FindRigidbody(id) != nullptr; }
            Vec3 GetVelocity(uint32_t id) override {
                RigidbodyComponent* body = FindRigidbody(id);
                return body ? FromVector(body->GetVelocity()) : Vec3{};
            }
            void SetVelocity(uint32_t id, const Vec3& v) override {
                if (RigidbodyComponent* body = FindRigidbody(id)) body->SetVelocity(ToVector(v));
            }
            bool IsGrounded(uint32_t id) override {
                RigidbodyComponent* body = FindRigidbody(id);
                return body && body->IsGrounded();
            }
            bool Raycast(const Vec3& origin, const Vec3& direction, float maxDistance, uint32_t ignoreId, ScriptApi::RaycastHit& hit) override {
                if (!g_context.valid || !g_context.events) return false;
                Vector3 point, normal;
                if (!g_context.events->Raycast(ToVector(origin), ToVector(direction), maxDistance, ignoreId, point, normal)) return false;
                hit.point = FromVector(point);
                hit.normal = FromVector(normal);
                const Vector3 d = point - ToVector(origin);
                hit.distance = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
                return true;
            }

            bool GetAction(const std::string& name, int mode) override {
                const auto pattern = mode == 1 ? InputActions::Pattern::Trigger : mode == 2 ? InputActions::Pattern::Release : InputActions::Pattern::Press;
                return InputActions::GetInstance()->GetButton(name, pattern);
            }
            float GetActionAxis(const std::string& name, bool& found) override {
                const InputActions::Action* a = InputActions::GetInstance()->Find(name);
                found = a != nullptr && a->type == InputActions::Type::Axis;
                return found ? InputActions::ActionValue(*a, false) : 0.0f;
            }

            void SetVibration(float left, float right) override { In()->SetVibration(left, right); }
            bool IsVibrationEnabled() override { return In()->IsVibrationEnabled(); }
            void SetVibrationEnabled(bool enabled) override { In()->SetVibrationEnabled(enabled); }

            bool GetKey(int code, int mode) override {
                const uint8_t key = static_cast<uint8_t>((std::clamp)(code, 0, 255));
                return mode == 1 ? In()->IsKeyTriggered(key) : mode == 2 ? In()->IsKeyReleased(key) : In()->IsKeyDown(key);
            }
            bool GetMouseButton(int button, int mode) override {
                if (button < 0 || button > 4) return false;
                const auto b = static_cast<Input::MouseButton>(button);
                return mode == 1 ? In()->IsMouseButtonTriggered(b) : mode == 2 ? In()->IsMouseButtonReleased(b) : In()->IsMouseButtonDown(b);
            }
            bool IsGamePadConnected() override { return In()->IsGamePadConnected(); }
            bool GetPadButton(int mask, int mode) override {
                const auto b = static_cast<Input::GamePadButton>(static_cast<uint16_t>(mask & 0xFFFF));
                return mode == 1 ? In()->IsGamePadButtonTriggered(b) : mode == 2 ? In()->IsGamePadButtonReleased(b) : In()->IsGamePadButtonDown(b);
            }
            float GetPadAxis(int axis) override {
                switch (axis) {
                case 0: return In()->GetLeftStickX();
                case 1: return In()->GetLeftStickY();
                case 2: return In()->GetRightStickX();
                case 3: return In()->GetRightStickY();
                case 4: return In()->GetLeftTrigger();
                case 5: return In()->GetRightTrigger();
                default: return 0.0f;
                }
            }
            Vec2 GetMousePosition() override {
                Vector2 p{ 0.0f, 0.0f };
                UIPlatform::GetPointerPosition(p);
                return Vec2{ p.x, p.y };
            }

            void LoadScene(const std::string& name, const std::string& transition) override {
                if (transition.empty()) SceneManager::GetInstance()->RequestChangeByName(name);
                else SceneManager::GetInstance()->RequestChangeByName(name, transition);
            }
            void ReloadScene(const std::string& transition) override { SceneManager::GetInstance()->RequestRestartFromGame(transition); }
            void SetActiveCamera(int index) override { if (g_context.valid && g_context.events) g_context.events->SetActiveCamera(index); }

            uint32_t AudioPlay(const std::string& clip, const std::string& tag, bool loop, float volume, float pitch,
                float fadeIn, bool keep, bool ignorePause) override {
                Audio::PlayOptions options;
                options.tag = tag;
                options.loop = loop;
                options.volume = volume;
                options.pitch = pitch;
                options.fadeIn = fadeIn;
                options.keepOnSceneChange = keep;
                options.ignorePause = ignorePause;
                return Audio::GetInstance()->Play(clip, options);
            }
            bool AudioPreload(const std::string& clip) override { return Audio::GetInstance()->Preload(clip); }
            void AudioStop(uint32_t handle, float fade) override { Audio::GetInstance()->Stop(handle, fade); }
            void AudioStopTag(const std::string& tag, float fade) override { Audio::GetInstance()->StopTag(tag, fade); }
            void AudioSetVolume(uint32_t handle, float v, float fade) override { Audio::GetInstance()->SetVolume(handle, v, fade); }
            void AudioSetTagVolume(const std::string& tag, float v, float fade) override { Audio::GetInstance()->SetTagVolume(tag, v, fade); }
            float AudioGetTagVolume(const std::string& tag) override { return Audio::GetInstance()->GetTagVolume(tag); }
            void AudioSetPitch(uint32_t handle, float p) override { Audio::GetInstance()->SetPitch(handle, p); }
            void AudioSetTagPitch(const std::string& tag, float p) override { Audio::GetInstance()->SetTagPitch(tag, p); }
            void AudioSetPaused(uint32_t handle, bool paused) override { Audio::GetInstance()->SetPaused(handle, paused); }
            void AudioSetTagPaused(const std::string& tag, bool paused) override { Audio::GetInstance()->SetTagPaused(tag, paused); }
            bool AudioIsPlaying(uint32_t handle) override { return Audio::GetInstance()->IsPlaying(handle); }
            bool AudioIsTagPlaying(const std::string& tag) override { return Audio::GetInstance()->IsTagPlaying(tag); }
            float AudioGetVolume(int which) override {
                Audio* a = Audio::GetInstance();
                return which == 1 ? a->GetBGMVolume() : which == 2 ? a->GetSEVolume() : a->GetMasterVolume();
            }
            void AudioSetVolumeOf(int which, float v) override {
                Audio* a = Audio::GetInstance();
                if (which == 1) a->SetBGMVolume(v);
                else if (which == 2) a->SetSEVolume(v);
                else a->SetMasterVolume(v);
            }
            bool AudioSaveVolumeSettings() override { return Audio::GetInstance()->SaveVolumeSettings(); }

            bool NativeProperty(uint32_t id, const std::string& type, int index, const std::string& name, bool write,
                ScriptApi::NativeValue& value) override {
                Component* component = FindNative(id, type, index);
                if (!component) return false;
                AccessVisitor visitor(name, write, value);
                component->Reflect(visitor);
                return visitor.Found();
            }
            int NativeCount(uint32_t id, const std::string& type) override {
                if (!g_context.valid || !g_context.events) return 0;
                const std::vector<Component*>* list = g_context.events->GetComponents(id);
                if (!list) return 0;
                int count = 0;
                for (Component* c : *list) if (c && c->typeName == type && !dynamic_cast<ScriptComponent*>(c)) ++count;
                return count;
            }

            std::string GetDifficulty() override { return DifficultyManager::Get().GetCurrent(); }
            void SetDifficulty(const std::string& name) override { DifficultyManager::Get().SetCurrent(name); }
            int GetDifficultyIndex() override { return DifficultyManager::Get().GetIndex(); }
            std::vector<std::string> GetDifficultyNames() override { return AI::DifficultyRegistry::Get().Difficulties(); }

            // UIGauge の max / data、UIText の値の名前として登録する (同じ名前は 1 つを使い回す)
            void SetGauge(const std::string& name, float value, float max) override {
                auto& entry = Gauges()[name];
                if (!entry) {
                    entry = std::make_unique<GaugeEntry>();
                    GaugeEntry* e = entry.get();
                    e->maxSource = std::make_unique<UIGauge::Max>(name, [e] { return e->max; });
                    e->dataSource = std::make_unique<UIGauge::Data>(name, [e] { return e->value; });
                }
                entry->value = value;
                entry->max = max;
            }
            void SetUIValue(const std::string& name, float value) override {
                auto& entry = Numbers()[name];
                if (!entry) {
                    entry = std::make_unique<NumberEntry>();
                    NumberEntry* e = entry.get();
                    e->source = std::make_unique<UIValue::Data>(name, [e] { return e->value; });
                }
                entry->value = value;
            }
            void SetUIText(const std::string& name, const std::string& text) override {
                auto& entry = Texts()[name];
                if (!entry) {
                    entry = std::make_unique<TextEntry>();
                    TextEntry* e = entry.get();
                    e->source = std::make_unique<UIValue::Data>(name, [e] { return e->value; });
                }
                entry->value = text;
            }
        };
        EngineBackend g_backend;

        // ============================================================
        // AngelScript のメッセージ / 止まらないループの見張り
        // ============================================================
        void MessageCallback(const asSMessageInfo* msg, void* param) {
            auto* messages = static_cast<std::vector<std::string>*>(param);
            const char* kind = msg->type == asMSGTYPE_ERROR ? "エラー" : msg->type == asMSGTYPE_WARNING ? "警告" : "情報";
            char line[64];
            std::snprintf(line, sizeof(line), "(%d 行 %d 列)", msg->row, msg->col);
            const std::string text = std::string(msg->section ? msg->section : "") + line + " " + kind + " : " + (msg->message ? msg->message : "");
            if (msg->type == asMSGTYPE_INFORMATION) return;     // 「〜をコンパイル中」などは出さない
            if (messages) messages->push_back((msg->type == asMSGTYPE_ERROR ? "E|" : "W|") + text);
        }

        struct Watchdog {
            double start = 0.0;
            int counter = 0;
        };
        constexpr double kScriptTimeLimit = 5.0;    // 1 回の呼び出しがこれより長いと、止まらないループとみなして止める

        void LineCallback(asIScriptContext* ctx, Watchdog* dog) {
            if (++dog->counter < 4096) return;
            dog->counter = 0;
            if (NowSeconds() - dog->start > kScriptTimeLimit) ctx->Abort();
        }

        // ============================================================
        // 文字列・パス・VSCode
        // ============================================================
        std::string ToUtf8(const fs::path& p) {
            const std::u8string s = p.u8string();
            return std::string(reinterpret_cast<const char*>(s.data()), s.size());
        }

        std::wstring Quote(const std::wstring& s) { return L"\"" + s + L"\""; }

        bool Launch(const std::wstring& commandLine, DWORD* exitCodeOut) {
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            PROCESS_INFORMATION pi{};
            std::vector<wchar_t> buffer(commandLine.begin(), commandLine.end());
            buffer.push_back(L'\0');
            if (!CreateProcessW(nullptr, buffer.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
                return false;
            }
            if (exitCodeOut) {
                *exitCodeOut = static_cast<DWORD>(-1);
                if (WaitForSingleObject(pi.hProcess, 15000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, exitCodeOut);
            }
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            return true;
        }

        std::string ReadEnv(const char* name) {
            char* value = nullptr;
            size_t length = 0;
            if (_dupenv_s(&value, &length, name) != 0 || value == nullptr) return std::string();
            std::string result(value);
            free(value);
            return result;
        }

        fs::path FindVSCode() {
            std::error_code ec;
            std::vector<fs::path> candidates;
            const std::string local = ReadEnv("LOCALAPPDATA");
            if (!local.empty()) candidates.push_back(fs::path(local) / "Programs" / "Microsoft VS Code" / "Code.exe");
            const std::string programFiles = ReadEnv("ProgramFiles");
            if (!programFiles.empty()) candidates.push_back(fs::path(programFiles) / "Microsoft VS Code" / "Code.exe");
            for (const auto& c : candidates) {
                if (fs::exists(c, ec)) return c;
            }
            return fs::path();
        }

        void PrepareVSCodeWorkspace(const fs::path& folder);

        // ---- VSCode の色付け・補完の拡張機能 (EGGEngine/Scripting/VSCode/egg-angelscript.vsix) ----
        constexpr const wchar_t* kExtensionFolder = L"eggengine.egg-angelscript-1.1.0";
        constexpr const char* kExtensionVersion = "1.1.0";
        constexpr const char* kExtensionSource = "EGGEngine/Scripting/VSCode/egg-angelscript";

        bool ReadText(const fs::path& path, std::string& out);
        bool WriteIfChanged(const fs::path& path, const std::string& text);

        // VSCode に色付けの拡張機能を入れる (EGGEngine/Scripting/VSCode/egg-angelscript を、VSCode の拡張機能のフォルダへコピーして登録する)。
        // 戻り値 : 0 = もう入っていた、1 = 今入れた (VSCode を開き直すと使われる)、-1 = 入れられなかった
        int EnsureVSCodeExtension(std::string& error) {
            std::error_code ec;
            const fs::path source = ProjectPaths::EngineRoot() / kExtensionSource;
            if (!fs::exists(source / "package.json", ec)) { error = std::string(kExtensionSource) + " が見つかりません"; return -1; }
            wchar_t* profile = nullptr;
            size_t length = 0;
            if (_wdupenv_s(&profile, &length, L"USERPROFILE") != 0 || !profile) { error = "USERPROFILE が分かりません"; return -1; }
            const fs::path extensions = fs::path(profile) / L".vscode" / L"extensions";
            free(profile);
            const fs::path target = extensions / kExtensionFolder;
            int result = 0;

            // 1. ファイル (中身が変わっていたら上書きする)
            for (fs::recursive_directory_iterator it(source, ec), end; !ec && it != end; it.increment(ec)) {
                if (!it->is_regular_file(ec)) continue;
                const fs::path rel = fs::relative(it->path(), source, ec);
                std::string text;
                if (!ReadText(it->path(), text)) continue;
                std::string current;
                if (ReadText(target / rel, current) && current == text) continue;
                if (!WriteIfChanged(target / rel, text)) { error = ToUtf8(target / rel) + " に書けません"; return -1; }
                result = 1;
            }

            // 2. VSCode の拡張機能の一覧 (extensions.json) に載せる (載っていないと、新しい VSCode は読まない)
            const fs::path listPath = extensions / "extensions.json";
            std::string listText;
            if (ReadText(listPath, listText)) {
                nlohmann::json list = nlohmann::json::parse(listText, nullptr, false);
                if (list.is_array()) {
                    // 前の版が載っていたら外す (新しい版を載せ直す)
                    bool listed = false;
                    for (auto it = list.begin(); it != list.end();) {
                        const bool ours = it->is_object() && it->contains("identifier") && (*it)["identifier"].is_object() &&
                            (*it)["identifier"].value("id", std::string()) == "eggengine.egg-angelscript";
                        if (ours && it->value("version", std::string()) == kExtensionVersion) { listed = true; ++it; }
                        else if (ours) { it = list.erase(it); result = 1; }
                        else ++it;
                    }
                    if (!listed) {
                        std::string uriPath = ToUtf8(target);
                        std::replace(uriPath.begin(), uriPath.end(), '\\', '/');
                        if (uriPath.size() > 1 && uriPath[1] == ':') uriPath = "/" + std::string(1, static_cast<char>(std::tolower(static_cast<unsigned char>(uriPath[0])))) + uriPath.substr(1);
                        nlohmann::json entry;
                        entry["identifier"] = { { "id", "eggengine.egg-angelscript" } };
                        entry["version"] = kExtensionVersion;
                        entry["location"] = { { "$mid", 1 }, { "path", uriPath }, { "scheme", "file" } };
                        entry["relativeLocation"] = ToUtf8(fs::path(kExtensionFolder));
                        entry["metadata"] = { { "installedTimestamp", 0 }, { "source", "vsix" } };
                        list.push_back(entry);
                        result = 1;
                    }
                    if (result == 1 && !WriteIfChanged(listPath, list.dump())) { error = "extensions.json に書けません"; return -1; }
                }
            }
            return result;
        }

        void OpenInVSCode(const fs::path& folder, const fs::path& file) {
            std::error_code ec;
            const fs::path absFolder = fs::absolute(folder, ec);
            const fs::path absFile = file.empty() ? fs::path() : fs::absolute(file, ec);
            PrepareVSCodeWorkspace(folder);
            std::string error;
            const int installed = EnsureVSCodeExtension(error);
            if (installed == 1) {
                ScriptEngine::GetInstance()->AddLog(1, "[Script] VSCode に色付け・補完の拡張機能 (EGGEngine AngelScript) を入れました。"
                    "VSCode が開いたままなら、一度閉じて開き直すと使えます");
            } else if (installed < 0) {
                ScriptEngine::GetInstance()->AddLog(1, "[Script] VSCode に色付けの拡張機能を入れられませんでした : " + error +
                    " (EGGEngine/Scripting/VSCode/egg-angelscript.vsix を VSCode の「VSIX からのインストール」で入れてください)");
            }
            std::thread([absFolder, absFile]() {
                std::wstring args = Quote(absFolder.wstring());
                if (!absFile.empty()) args += L" -g " + Quote(absFile.wstring());

                const fs::path code = FindVSCode();
                if (!code.empty() && Launch(Quote(code.wstring()) + L" " + args, nullptr)) return;

                DWORD exitCode = static_cast<DWORD>(-1);
                if (Launch(L"cmd.exe /c code " + args, &exitCode) && exitCode == 0) return;

                const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
                const std::wstring target = absFile.empty() ? absFolder.wstring() : absFile.wstring();
                ShellExecuteW(nullptr, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                if (SUCCEEDED(hr)) CoUninitialize();
            }).detach();
        }

        bool ReadText(const fs::path& path, std::string& out) {
            std::ifstream in(path, std::ios::binary);
            if (!in) return false;
            std::ostringstream ss;
            ss << in.rdbuf();
            out = ss.str();
            // UTF-8 の BOM は消す
            if (out.size() >= 3 && static_cast<unsigned char>(out[0]) == 0xEF && static_cast<unsigned char>(out[1]) == 0xBB &&
                static_cast<unsigned char>(out[2]) == 0xBF) {
                out.erase(0, 3);
            }
            return true;
        }

        bool WriteIfChanged(const fs::path& path, const std::string& text) {
            std::string current;
            if (ReadText(path, current) && current == text) return true;
            std::error_code ec;
            fs::create_directories(path.parent_path(), ec);
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out << text;
            return static_cast<bool>(out);
        }

        // スクリプトのフォルダを VSCode で開くときの設定 (.vscode/settings.json)。色 (Visual Studio の C++ に近い色) と、*.as を AngelScript として開く。
        // もう同じ項目があるときは、そのままにする (自分で変えた色を残す)
        const char* const kVSCodeSettings = R"JSON({
    "editor.unicodeHighlight.ambiguousCharacters": false,
    "editor.unicodeHighlight.invisibleCharacters": false,
    "files.associations": {
        "*.as": "angelscript"
    },
    "editor.semanticHighlighting.enabled": true,
    "editor.bracketPairColorization.enabled": true,
    "editor.guides.bracketPairs": "active",
    "editor.semanticTokenColorCustomizations": {
        "rules": {
            "namespace:angelscript": "#4EC9B0",
            "class:angelscript": "#4EC9B0",
            "struct:angelscript": "#4EC9B0",
            "interface:angelscript": "#B8D7A3",
            "enum:angelscript": "#4EC9B0",
            "type:angelscript": "#4EC9B0",
            "typeParameter:angelscript": "#4EC9B0",
            "function:angelscript": "#DCDCAA",
            "method:angelscript": "#DCDCAA",
            "variable:angelscript": "#9CDCFE",
            "parameter:angelscript": "#9A9A9A",
            "property:angelscript": "#DADADA",
            "enumMember:angelscript": "#B8D7A3"
        }
    },
    "editor.tokenColorCustomizations": {
        "textMateRules": [
            {
                "scope": [
                    "storage.type.primitive.angelscript",
                    "storage.type.angelscript",
                    "storage.modifier.angelscript",
                    "constant.language.angelscript",
                    "variable.language.this.angelscript",
                    "keyword.operator.word.angelscript"
                ],
                "settings": {
                    "foreground": "#569CD6"
                }
            },
            {
                "scope": "keyword.control.angelscript",
                "settings": {
                    "foreground": "#D8A0DF"
                }
            },
            {
                "scope": "keyword.control.directive.angelscript",
                "settings": {
                    "foreground": "#9B9B9B"
                }
            },
            {
                "scope": [
                    "string.quoted.double.angelscript",
                    "string.quoted.single.angelscript",
                    "string.quoted.triple.angelscript",
                    "string.quoted.double.include.angelscript"
                ],
                "settings": {
                    "foreground": "#D69D85"
                }
            },
            {
                "scope": "constant.character.escape.angelscript",
                "settings": {
                    "foreground": "#FFD68F"
                }
            },
            {
                "scope": [
                    "comment.line.double-slash.angelscript",
                    "comment.block.angelscript"
                ],
                "settings": {
                    "foreground": "#57A64A"
                }
            },
            {
                "scope": "constant.numeric.angelscript",
                "settings": {
                    "foreground": "#B5CEA8"
                }
            },
            {
                "scope": "entity.name.function.angelscript",
                "settings": {
                    "foreground": "#DCDCAA"
                }
            },
            {
                "scope": "entity.name.type.angelscript",
                "settings": {
                    "foreground": "#4EC9B0"
                }
            },
            {
                "scope": [
                    "keyword.operator.angelscript",
                    "punctuation.separator.angelscript"
                ],
                "settings": {
                    "foreground": "#B4B4B4"
                }
            },
            {
                "scope": [
                    "entity.name.tag.attribute.angelscript",
                    "punctuation.definition.attribute.angelscript"
                ],
                "settings": {
                    "foreground": "#9B9B9B"
                }
            }
        ]
    }
})JSON";

        void PrepareVSCodeWorkspace(const fs::path& folder) {
            const std::string generic = folder.lexically_normal().generic_string();
            if (generic != ScriptEngine::kScriptsDir && generic != std::string(ScriptEngine::kScriptsDir) + "/") return;
            const fs::path path = folder / ".vscode" / "settings.json";
            nlohmann::json current = nlohmann::json::object();
            std::string text;
            if (ReadText(path, text) && !text.empty()) {
                current = nlohmann::json::parse(text, nullptr, false, true);
                if (!current.is_object()) return;       // 読めない (書きかけなど) ときは触らない
            }
            const nlohmann::json defaults = nlohmann::json::parse(kVSCodeSettings, nullptr, false);
            bool changed = false;
            for (auto it = defaults.begin(); it != defaults.end(); ++it) {
                if (current.contains(it.key())) continue;
                current[it.key()] = it.value();
                changed = true;
            }
            if (changed) WriteIfChanged(path, current.dump(4, ' ', false, nlohmann::json::error_handler_t::replace) + "\n");
        }

        // Assets/Scripts の *.as (サブフォルダも。名前の順)
        std::vector<fs::path> ListScripts() {
            std::vector<fs::path> files;
            std::error_code ec;
            for (fs::recursive_directory_iterator it(ScriptEngine::kScriptsDir, ec), end; !ec && it != end; it.increment(ec)) {
                // EGGEngine フォルダ (エンジンの機能のインクルード用) は、#include したときだけ使う
                if (it->is_directory(ec) && it.depth() == 0 && it->path().filename() == "EGGEngine") {
                    it.disable_recursion_pending();
                    continue;
                }
                if (!it->is_regular_file(ec) || it->path().extension() != ScriptEngine::kExtension) continue;
                files.push_back(it->path());
            }
            std::sort(files.begin(), files.end());
            return files;
        }

        // [Header("見出し")] → name = Header, argument = 見出し
        void SplitMetadata(const std::string& text, std::string& name, std::string& argument) {
            const size_t open = text.find('(');
            name = text.substr(0, open);
            name.erase(std::remove_if(name.begin(), name.end(), [](unsigned char c) { return std::isspace(c); }), name.end());
            argument.clear();
            if (open == std::string::npos) return;
            const size_t close = text.rfind(')');
            argument = text.substr(open + 1, close == std::string::npos || close < open ? std::string::npos : close - open - 1);
            const size_t first = argument.find('"');
            const size_t last = argument.rfind('"');
            if (first != std::string::npos && last > first) argument = argument.substr(first + 1, last - first - 1);
        }

        bool IsIdentifier(const std::string& name) {
            if (name.empty() || !(std::isalpha(static_cast<unsigned char>(name[0])) || name[0] == '_')) return false;
            for (unsigned char c : name) if (!(std::isalnum(c) || c == '_')) return false;
            static const char* kReserved[] = {
                "and", "abstract", "auto", "bool", "break", "case", "cast", "catch", "class", "const", "continue", "default", "do",
                "double", "else", "enum", "explicit", "external", "false", "final", "float", "for", "from", "funcdef", "function",
                "get", "if", "import", "in", "inout", "int", "interface", "int8", "int16", "int32", "int64", "is", "mixin",
                "namespace", "not", "null", "or", "out", "override", "private", "property", "protected", "return", "set", "shared",
                "super", "switch", "this", "true", "try", "typedef", "uint", "uint8", "uint16", "uint32", "uint64", "void",
                "while", "xor", "string", "array", "dictionary", "ref", "Component", "GameObject", "Transform", "Vector2",
                "Vector3", "Color", "Input", "Time", "Debug", "Mathf", "Random", "Audio", "UI", "Physics", "Events", "SceneManager",
            };
            for (const char* r : kReserved) if (name == r) return false;
            return true;
        }

        std::string NewComponentSource(const std::string& name) {
            return
                "// ============================================================\n"
                "// " + name + ".as\n"
                "//   外から見える変数は Inspector に出ます (private / protected を付けると出ない)\n"
                "//   使える API は as.predefined (VSCode の補完) と Kit フォルダのスクリプトを見てください\n"
                "//   エンジン (C++) の機能は #include で使えます (例 : #include \"EGGEngine/UIText.as\" / \"EGGEngine/All.as\")\n"
                "// ============================================================\n"
                "class " + name + " : Component {\n"
                "    float speed = 1.0f;\n"
                "\n"
                "    // Play 開始時に 1 回\n"
                "    void Start() {\n"
                "    }\n"
                "\n"
                "    // 毎フレーム\n"
                "    void Update() {\n"
                "        float dt = Time::deltaTime;\n"
                "    }\n"
                "}\n";
        }

    } // namespace

    // ============================================================
    // CallScope
    // ============================================================
    ScriptEngine::CallScope::CallScope(const GameObject& owner, IEventSink* events)
        : prevOwner_(g_context.owner), prevEvents_(g_context.events), prevValid_(g_context.valid) {
        g_context.owner = owner;
        g_context.events = events;
        g_context.valid = true;
    }

    ScriptEngine::CallScope::~CallScope() {
        g_context.owner = prevOwner_;
        g_context.events = prevEvents_;
        g_context.valid = prevValid_;
    }

    // ============================================================
    // 基本
    // ============================================================
    ScriptEngine* ScriptEngine::GetInstance() {
        static ScriptEngine instance;
        return &instance;
    }

    void ScriptEngine::Initialize() {
        if (!EnsureEngine()) return;
        // C++ のコンポーネントを先に登録しておく (最初のシーンを開く前に呼ばれるので、まだ登録されていないことがある。
        // 登録が無いと EGGEngine/<コンポーネント>.as のインクルードと AI 向けの説明の一覧が空になる)。二重登録は無視される
        RegisterBuiltinComponents();
        GenerateIncludes();
        WritePredefinedFile();
        bool anyScript = false;
        lastSignature_ = ScanSignature(anyScript);
        Compile();
#ifdef EGG_EDITOR
        WriteAIGuide();
#endif
    }

    bool ScriptEngine::EnsureEngine() {
        if (engine_) return true;
        if (engineFailed_) return false;
        engine_ = asCreateScriptEngine();
        if (!engine_) {
            engineFailed_ = true;
            AddLog(2, "[Script] AngelScript を起動できませんでした");
            return false;
        }
        engine_->SetMessageCallback(asFUNCTION(MessageCallback), &compileMessages_, asCALL_CDECL);
        engine_->SetEngineProperty(asEP_ALLOW_UNSAFE_REFERENCES, false);
        engine_->SetEngineProperty(asEP_DISALLOW_EMPTY_LIST_ELEMENTS, true);
        std::string error;
        if (!ScriptApi::Register(engine_, &g_backend, error)) {
            AddLog(2, "[Script] " + error);
            engine_->ShutDownAndRelease();
            engine_ = nullptr;
            engineFailed_ = true;
            return false;
        }
        return true;
    }

    void ScriptEngine::WritePredefinedFile() {
        std::error_code ec;
        if (!fs::exists(kScriptsDir, ec)) return;
        std::ostringstream out;
        ScriptApi::WritePredefined(engine_, out);
        WriteIfChanged(kPredefinedFile, out.str());
    }

    void ScriptEngine::Update() {
        ++frameCounter_;
        if (engine_) engine_->GarbageCollect(asGC_ONE_STEP);

        // Play を始めたら Time::time を 0 から
        const bool playing = IsEditorPlaying();
        if (playing && !wasPlaying_) {
            ScriptApi::Time().time = 0.0f;
            ScriptApi::Time().frameCount = 0;
        }
        wasPlaying_ = playing;

#ifdef EGG_EDITOR
        // 変更の監視は 0.5 秒に 1 回。保存されたらすぐコンパイルする (Play 中は止めてから)
        const double now = NowSeconds();
        if (now >= nextScanTime_) {
            nextScanTime_ = now + 0.5;
            bool anyScript = false;
            const uint64_t signature = ScanSignature(anyScript);
            if (signature != lastSignature_) {
                lastSignature_ = signature;
                if (playing) {
                    if (!pendingReload_) AddLog(0, "[Script] スクリプトが変わりました。Play を止めると反映されます");
                    pendingReload_ = true;
                } else {
                    Compile();
                }
            }
        }
        if (pendingReload_ && !playing) {
            pendingReload_ = false;
            Compile();
        }
#endif
    }

    void ScriptEngine::Finalize() {
        // 残っているスクリプトのインスタンスを先に手放す (エンジンを閉じた後に触らないように)
        for (ScriptComponent* component : std::vector<ScriptComponent*>(live_.begin(), live_.end())) component->DropObject();
        live_.clear();
        ComponentRegistry& registry = ComponentRegistry::Get();
        for (const auto& name : registered_) registry.Unregister(name);
        registered_.clear();
        types_.clear();
        Gauges().clear();
        Numbers().clear();
        Texts().clear();
        if (engine_) {
            engine_->ShutDownAndRelease();
            engine_ = nullptr;
        }
        module_ = nullptr;
    }

    const ScriptTypeInfo* ScriptEngine::FindType(const std::string& name) const {
        auto it = types_.find(name);
        return it == types_.end() ? nullptr : &it->second;
    }

    void ScriptEngine::BeginFrameOnce(float dt) {
        if (lastFrameNotified_ == frameCounter_) return;
        lastFrameNotified_ = frameCounter_;
        ScriptApi::TimeState& time = ScriptApi::Time();
        time.deltaTime = dt;
        time.time += dt;
        ++time.frameCount;
    }

    bool ScriptEngine::IsEditorPlaying() const {
#ifdef EGG_EDITOR
        return SceneEditor::GetInstance()->IsPlaying();
#else
        return false;
#endif
    }

    // ============================================================
    // コンパイル
    // ============================================================
    void ScriptEngine::RequestCompile() {
        if (IsEditorPlaying()) {
            pendingReload_ = true;
            AddLog(0, "[Script] Play を止めるとコンパイルします");
            return;
        }
        Compile();
    }

    bool ScriptEngine::Compile() {
        if (!EnsureEngine()) return false;
        std::vector<fs::path> files = ListScripts();
        auto sectionName = [](const fs::path& file) {
            const std::u8string generic = file.generic_u8string();
            return std::string(reinterpret_cast<const char*>(generic.data()), generic.size());
        };

        // 新しいモジュールにコンパイルする
        //   エラーがあれば、エラーのあるファイルを除いてコンパイルし直す。
        //   (全部まとめて 1 つのモジュールなので、1 つのエラーで、ほかのスクリプトや新しく作ったスクリプトまで
        //    使えなくなるのを防ぐ。除いたファイルのコンポーネントだけが、直すまで使えない。
        //    Play 中に保存した変更は Stop の後にコンパイルするので、動いている途中で消えることは無い)
        //   除いても通らないときだけ、今のモジュールのまま動かす
        std::vector<std::string> firstErrors;       // 最初 (全部のファイル) のコンパイルのエラー。Console に出す
        std::vector<std::string> skipped;           // 除いたファイル
        std::unique_ptr<CScriptBuilder> builder;
        std::string moduleName;
        int warnings = 0;
        for (int attempt = 0;; ++attempt) {
            compileMessages_.clear();
            moduleName = "Game" + std::to_string(++moduleCounter_);
            builder = std::make_unique<CScriptBuilder>();
            builder->SetIncludeCallback(&ScriptEngine::OnInclude, this);
            int r = builder->StartNewModule(engine_, moduleName.c_str());
            if (r >= 0) r = builder->AddSectionFromMemory(ScriptApi::kCoreScriptName, ScriptApi::kCoreScript);
            for (const fs::path& file : files) {
                if (r < 0) break;
                std::string text;
                if (!ReadText(file, text)) {
                    compileMessages_.push_back("E|" + sectionName(file) + " : 読めませんでした");
                    r = -1;
                    break;
                }
                const std::string section = sectionName(file);
                r = builder->AddSectionFromMemory(section.c_str(), text.c_str(), static_cast<unsigned int>(text.size()));
            }
            if (r >= 0) r = builder->BuildModule();

            std::vector<std::string> errors;
            warnings = 0;
            for (const std::string& m : compileMessages_) {
                if (m.rfind("E|", 0) == 0) errors.push_back(m.substr(2));
                else ++warnings;
            }
            if (r >= 0 && errors.empty()) break;     // コンパイルできた

            if (errors.empty()) errors.push_back("コンパイルに失敗しました");
            if (attempt == 0) firstErrors = errors;
            if (asIScriptModule* failed = engine_->GetModule(moduleName.c_str(), asGM_ONLY_IF_EXISTS)) failed->Discard();

            // エラーのあるファイルを除いて、もう一度
            std::vector<fs::path> rest;
            bool removed = false;
            if (attempt < 8) {
                for (const fs::path& file : files) {
                    const std::string section = sectionName(file);
                    bool hasError = false;
                    for (const std::string& e : errors) {
                        if (e.rfind(section, 0) == 0) { hasError = true; break; }
                    }
                    if (hasError) { skipped.push_back(section); removed = true; }
                    else rest.push_back(file);
                }
            }
            if (!removed) {
                lastErrors_ = firstErrors;
                AddLog(2, "[Script] コンパイルエラー " + std::to_string(firstErrors.size()) + " 件" + (module_ ? " (前の版のまま動きます)" : ""));
                for (const auto& e : firstErrors) AddLog(2, e);
                return false;
            }
            files.swap(rest);
        }

        asIScriptModule* module = engine_->GetModule(moduleName.c_str(), asGM_ONLY_IF_EXISTS);
        ApplyTypes(module, builder.get());
        if (module_) module_->Discard();        // 生きているインスタンスがあっても、型はインスタンスが消えるまで残る
        module_ = module;
        ++generation_;

        if (!skipped.empty()) {
            // エラーのあるファイルを除いて読み込んだ : エラーは残す (Inspector・Console に出る。直して保存すると全部読み込む)
            lastErrors_ = firstErrors;
            AddLog(2, "[Script] コンパイルエラー " + std::to_string(firstErrors.size()) + " 件");
            for (const auto& e : firstErrors) AddLog(2, e);
            std::string names;
            for (const std::string& s : skipped) names += (names.empty() ? "" : ", ") + s;
            AddLog(2, "[Script] エラーのあるファイルを除いて読み込みました (直すまで使えません) : " + names);
        } else {
            lastErrors_.clear();
            for (const std::string& m : compileMessages_) AddLog(1, m.substr(2));
        }
        AddLog(0, "[Script] スクリプトのコンポーネントを読み込みました (" + std::to_string(registered_.size()) + " 個" +
            (warnings > 0 ? "、警告 " + std::to_string(warnings) + " 件" : std::string()) + ")");
        return true;
    }

    // ============================================================
    // インクルード (#include "EGGEngine/<コンポーネント>.as" など)
    // ============================================================
    void ScriptEngine::GenerateIncludes() {
        includes_.clear();
        includes_["Difficulty.as"] = ScriptApi::kDifficultyInclude;
        nativeComponents_.clear();

        // C++ のコンポーネント 1 つにつき 1 つ (スクリプトのコンポーネントは除く)
        std::string all =
            "// ============================================================\n"
            "// All.as : エンジン (C++) の機能を全部まとめてインクルードする\n"
            "//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)\n"
            "//   #include \"EGGEngine/All.as\"\n"
            "// ============================================================\n"
            "#include \"Difficulty.as\"\n";
        ComponentRegistry& registry = ComponentRegistry::Get();
        for (const std::string& type : registry.Types()) {
            if (IsScriptType(type) || std::find(registered_.begin(), registered_.end(), type) != registered_.end()) continue;
            // スクリプトから型の名前として使えない物 (予約語・エンジンの型と同じ名前) は作らない
            bool valid = !type.empty() && (std::isalpha(static_cast<unsigned char>(type[0])) || type[0] == '_');
            for (unsigned char ch : type) if (!(std::isalnum(ch) || ch == '_')) valid = false;
            if (!valid || ScriptApi::IsReservedWord(type) || engine_->GetTypeInfoByName(type.c_str())) continue;
            std::unique_ptr<Component> component = registry.Create(type);
            if (!component) continue;
            component->typeName = type;
            SchemaVisitor schema;
            component->Reflect(schema);
            includes_[type + kExtension] = ScriptApi::MakeComponentInclude(type, registry.IsAction(type), schema.fields);
            // AI 向けの説明用 (スクリプトでの型の名前にして覚えておく)
            NativeComponentSummary summary{ type, registry.CategoryOf(type), registry.IsAction(type), {} };
            for (const ScriptApi::NativeField& f : schema.fields) {
                const char* scriptType = "float";
                switch (f.kind) {
                case ScriptApi::NativeValue::Float: scriptType = "float"; break;
                case ScriptApi::NativeValue::Int: scriptType = f.isKey ? "KeyCode" : "int"; break;
                case ScriptApi::NativeValue::Bool: scriptType = "bool"; break;
                case ScriptApi::NativeValue::String: scriptType = "string"; break;
                case ScriptApi::NativeValue::Vector3: scriptType = "Vector3"; break;
                case ScriptApi::NativeValue::Color: scriptType = "Color"; break;
                case ScriptApi::NativeValue::Object: scriptType = "GameObject"; break;
                }
                if (!f.name.empty()) summary.fields.emplace_back(scriptType, f.name);
            }
            nativeComponents_.push_back(std::move(summary));
            all += "#include \"" + type + kExtension + "\"\n";
        }
        includes_["All.as"] = all;

        // VSCode で読めるように、ファイルにも書いておく (コンパイルにはメモリの方を使う)
        std::error_code ec;
        if (!fs::exists(kScriptsDir, ec)) return;
        const fs::path folder = fs::path(kScriptsDir) / "EGGEngine";
        for (const auto& [name, text] : includes_) WriteIfChanged(folder / name, text);
    }

    int ScriptEngine::OnInclude(const char* include, const char* from, CScriptBuilder* builder, void* userParam) {
        auto* self = static_cast<ScriptEngine*>(userParam);
        std::string path = include ? include : "";
        std::replace(path.begin(), path.end(), '\\', '/');
        const std::string fromSection = from ? from : "";
        // エンジンの機能 : "EGGEngine/<名前>"。EGGEngine の中のファイル同士は "<名前>" だけでもよい
        std::string key;
        const size_t pos = path.rfind("EGGEngine/");
        if (pos != std::string::npos) key = path.substr(pos + std::strlen("EGGEngine/"));
        else if (fromSection.rfind("EGGEngine/", 0) == 0) key = path;
        if (!key.empty()) {
            if (fs::path(key).extension().empty()) key += kExtension;
            auto it = self->includes_.find(key);
            if (it == self->includes_.end()) {
                self->compileMessages_.push_back("E|" + fromSection + " : #include \"" + path +
                    "\" はありません (使える物は Assets/Scripts/EGGEngine のファイル名)");
                return -1;
            }
            const std::string section = "EGGEngine/" + key;
            return builder->AddSectionFromMemory(section.c_str(), it->second.c_str(), static_cast<unsigned int>(it->second.size())) >= 0 ? 0 : -1;
        }
        // 自分のスクリプト同士 : Assets/Scripts の *.as は全部まとめてコンパイルしているので、何もしなくてよい
        std::error_code ec;
        const fs::path target = (fs::path(fromSection).parent_path() / path).lexically_normal();
        if (fs::exists(target, ec)) return 0;
        self->compileMessages_.push_back("E|" + fromSection + " : #include \"" + path + "\" が見つかりません");
        return -1;
    }

    void ScriptEngine::ApplyTypes(asIScriptModule* module, void* builderPtr) {
        CScriptBuilder& builder = *static_cast<CScriptBuilder*>(builderPtr);
        ComponentRegistry& registry = ComponentRegistry::Get();
        for (const auto& name : registered_) registry.Unregister(name);
        registered_.clear();
        types_.clear();

        asITypeInfo* base = module->GetTypeInfoByName("Component");
        if (!base) return;
        for (asUINT p = 0; p < base->GetPropertyCount(); ++p) {
            const char* name = nullptr;
            base->GetProperty(p, &name);
            if (name && std::strcmp(name, "gameObject") == 0) gameObjectProperty_ = static_cast<int>(p);
        }
        const asUINT baseProperties = base->GetPropertyCount();

        const int typeVector3 = engine_->GetTypeIdByDecl("Vector3");
        const int typeVector2 = engine_->GetTypeIdByDecl("Vector2");
        const int typeColor = engine_->GetTypeIdByDecl("Color");
        const int typeGameObject = engine_->GetTypeIdByDecl("GameObject");
        const int typeKeyCode = engine_->GetTypeIdByDecl("KeyCode");
        const int typeString = engine_->GetTypeIdByDecl("string");

        for (asUINT i = 0; i < module->GetObjectTypeCount(); ++i) {
            asITypeInfo* type = module->GetObjectTypeByIndex(i);
            if (type == base || !type->DerivesFrom(base) || (type->GetFlags() & asOBJ_ABSTRACT)) continue;

            ScriptTypeInfo info;
            info.name = type->GetName();
            info.type = type;
            const std::string factoryDecl = info.name + " @" + info.name + "()";
            info.factory = type->GetFactoryByDecl(factoryDecl.c_str());
            if (!info.factory) {
                AddLog(1, "[Script] " + info.name + " には引数なしのコンストラクタが要ります (コンポーネントとして使えません)");
                continue;
            }

            // 書いてあるメソッド
            for (asUINT m = 0; m < type->GetMethodCount(); ++m) {
                asIScriptFunction* f = type->GetMethodByIndex(m);
                const std::string name = f->GetName();
                const asUINT params = f->GetParamCount();
                const char* section = nullptr;
                if (info.file.empty() && f->GetDeclaredAt(&section, nullptr, nullptr) >= 0 && section) info.file = section;
                auto isFloat = [&](asUINT index) { int t = 0; f->GetParam(index, &t); return t == asTYPEID_FLOAT; };
                auto isObject = [&](asUINT index) { int t = 0; f->GetParam(index, &t); return t == typeGameObject; };
                auto isString = [&](asUINT index) { int t = 0; f->GetParam(index, &t); return t == typeString; };
                if (name == "Start" && params == 0) info.start = f;
                else if (name == "Update" && (params == 0 || (params == 1 && isFloat(0)))) info.update = f;
                else if (name == "LateUpdate" && (params == 0 || (params == 1 && isFloat(0)))) info.lateUpdate = f;
                else if (name == "OnDestroy" && params == 0) info.onDestroy = f;
                else if (name == "OnTriggerEnter" && params == 1 && isObject(0)) info.contact[0] = f;
                else if (name == "OnTriggerExit" && params == 1 && isObject(0)) info.contact[1] = f;
                else if (name == "OnCollisionEnter" && params == 1 && isObject(0)) info.contact[2] = f;
                else if (name == "OnCollisionExit" && params == 1 && isObject(0)) info.contact[3] = f;
                else if (name == "OnEvent" && params == 2 && isString(0) && isObject(1)) info.onEvent = f;
                else if (name == "Start" || name == "Update" || name == "LateUpdate" || name == "OnDestroy" || name == "OnEvent" ||
                    name.rfind("OnTrigger", 0) == 0 || name.rfind("OnCollision", 0) == 0) {
                    AddLog(1, "[Script] " + info.name + "::" + name + " は引数が違うので呼ばれません (" + f->GetDeclaration() + ")");
                }
            }

            // Inspector に出す変数 (Component の分は除く)
            for (asUINT p = baseProperties; p < type->GetPropertyCount(); ++p) {
                const char* name = nullptr;
                int typeId = 0;
                bool isPrivate = false, isProtected = false;
                type->GetProperty(p, &name, &typeId, &isPrivate, &isProtected);
                bool show = !isPrivate && !isProtected;
                ScriptFieldInfo field;
                for (const std::string& meta : builder.GetMetadataForTypeProperty(type->GetTypeId(), static_cast<int>(p))) {
                    std::string metaName, argument;
                    SplitMetadata(meta, metaName, argument);
                    if (metaName == "HideInInspector") show = false;
                    else if (metaName == "SerializeField") show = true;
                    else if (metaName == "Header") field.header = argument;
                    else if (metaName == "Asset") field.assetExtensions = argument;
                    else if (metaName == "Text") field.multiline = true;
                }
                if (!show) continue;
                field.name = name;
                field.propertyIndex = static_cast<int>(p);
                field.typeId = typeId;
                if (typeId == asTYPEID_FLOAT || typeId == asTYPEID_DOUBLE) field.type = "float";
                else if (typeId == asTYPEID_INT32 || typeId == asTYPEID_UINT32) field.type = "int";
                else if (typeId == asTYPEID_BOOL) field.type = "bool";
                else if (typeId == typeString) field.type = "string";
                else if (typeId == typeVector3) field.type = "Vector3";
                else if (typeId == typeVector2) field.type = "Vector2";
                else if (typeId == typeColor) field.type = "Color";
                else if (typeId == typeGameObject) field.type = "GameObject";
                else if (typeId == typeKeyCode) field.type = "KeyCode";
                else if (asITypeInfo* t = engine_->GetTypeInfoById(typeId); t && (t->GetFlags() & asOBJ_ENUM)) {
                    field.type = "enum";
                    for (asUINT v = 0; v < t->GetEnumValueCount(); ++v) {
                        int value = 0;
                        field.options.push_back(t->GetEnumValueByIndex(v, &value));
                        field.optionValues.push_back(value);
                    }
                } else {
                    continue;   // Inspector では扱えない型 (配列など) は出さない
                }
                info.fields.push_back(std::move(field));
            }

            // 初期値 : 一度作って、変数の値を読む
            if (asIScriptObject* sample = CreateObject(info, 0)) {
                for (ScriptFieldInfo& field : info.fields) {
                    const void* address = sample->GetAddressOfProperty(static_cast<asUINT>(field.propertyIndex));
                    nlohmann::json value;
                    if (field.type == "float") {
                        value = field.typeId == asTYPEID_DOUBLE ? static_cast<float>(*static_cast<const double*>(address)) : *static_cast<const float*>(address);
                    } else if (field.type == "int") {
                        value = *static_cast<const int*>(address);
                    } else if (field.type == "bool") {
                        value = *static_cast<const bool*>(address);
                    } else if (field.type == "string") {
                        value = *static_cast<const std::string*>(address);
                    } else if (field.type == "Vector3") {
                        const auto* v = static_cast<const ScriptApi::Vec3*>(address);
                        value = nlohmann::json::array({ v->x, v->y, v->z });
                    } else if (field.type == "Vector2") {
                        const auto* v = static_cast<const ScriptApi::Vec2*>(address);
                        value = nlohmann::json::array({ v->x, v->y });
                    } else if (field.type == "Color") {
                        const auto* c = static_cast<const ScriptApi::Color*>(address);
                        value = nlohmann::json::array({ c->r, c->g, c->b, c->a });
                    } else if (field.type == "GameObject") {
                        value = 0u;
                    } else if (field.type == "KeyCode") {
                        value = *static_cast<const int*>(address);
                    } else if (field.type == "enum") {
                        const int raw = *static_cast<const int*>(address);
                        for (size_t k = 0; k < field.optionValues.size(); ++k) {
                            if (field.optionValues[k] == raw) { value = field.options[k]; break; }
                        }
                        if (value.is_null() && !field.options.empty()) value = field.options.front();
                    }
                    field.defaultValue = value;
                }
                ReleaseObject(sample);
            }
            types_[info.name] = std::move(info);
        }

        for (const auto& [name, info] : types_) {
            if (registry.IsRegistered(name)) {
                AddLog(1, "[Script] " + name + " は C++ のコンポーネントと同じ名前なので使えません。クラス名を変えてください");
                continue;
            }
            const std::string typeName = name;
            registry.RegisterFactory(typeName, [typeName]() -> std::unique_ptr<Component> {
                return std::make_unique<ScriptComponent>(typeName);
            });
            registered_.push_back(typeName);
        }
    }

    // ============================================================
    // インスタンス / 呼び出し
    // ============================================================
    asIScriptContext* ScriptEngine::Prepare(asIScriptObject* object, asIScriptFunction* function) {
        if (!engine_ || !function) return nullptr;
        asIScriptContext* ctx = engine_->RequestContext();
        if (!ctx) return nullptr;
        if (ctx->Prepare(function) < 0) {
            engine_->ReturnContext(ctx);
            return nullptr;
        }
        if (object) ctx->SetObject(object);
        return ctx;
    }

    void ScriptEngine::Execute(asIScriptContext* ctx, const char* what) {
        if (!ctx) return;
        Watchdog dog;
        dog.start = NowSeconds();
        ctx->SetLineCallback(asFUNCTION(LineCallback), &dog, asCALL_CDECL);
        const int r = ctx->Execute();
        if (r == asEXECUTION_EXCEPTION) {
            const asIScriptFunction* f = ctx->GetExceptionFunction();
            const char* section = nullptr;
            if (f) f->GetDeclaredAt(&section, nullptr, nullptr);
            AddLog(2, std::string("[Script] ") + what + " で例外 : " + (ctx->GetExceptionString() ? ctx->GetExceptionString() : "") +
                " (" + (section ? section : "?") + " " + std::to_string(ctx->GetExceptionLineNumber()) + " 行目)");
        } else if (r == asEXECUTION_ABORTED) {
            AddLog(2, std::string("[Script] ") + what + " が " + std::to_string(static_cast<int>(kScriptTimeLimit)) +
                " 秒以上終わらないので止めました (止まらないループになっていませんか?)");
        }
        ctx->ClearLineCallback();
        engine_->ReturnContext(ctx);
    }

    asIScriptObject* ScriptEngine::CreateObject(const ScriptTypeInfo& type, uint32_t ownerId) {
        asIScriptContext* ctx = Prepare(nullptr, type.factory);
        if (!ctx) return nullptr;
        Watchdog dog;
        dog.start = NowSeconds();
        ctx->SetLineCallback(asFUNCTION(LineCallback), &dog, asCALL_CDECL);
        asIScriptObject* object = nullptr;
        const int r = ctx->Execute();
        if (r == asEXECUTION_FINISHED) {
            object = *static_cast<asIScriptObject**>(ctx->GetAddressOfReturnValue());
            if (object) object->AddRef();
        } else if (r == asEXECUTION_EXCEPTION) {
            AddLog(2, "[Script] " + type.name + " を作るときに例外 : " + (ctx->GetExceptionString() ? ctx->GetExceptionString() : "") +
                " (" + std::to_string(ctx->GetExceptionLineNumber()) + " 行目)");
        }
        ctx->ClearLineCallback();
        engine_->ReturnContext(ctx);
        if (object) static_cast<ScriptApi::ObjectRef*>(object->GetAddressOfProperty(static_cast<asUINT>(gameObjectProperty_)))->id = ownerId;
        return object;
    }

    void ScriptEngine::ApplyField(asIScriptObject* object, const ScriptFieldInfo& f, const nlohmann::json& j) {
        if (!object || f.propertyIndex < 0) return;
        void* address = object->GetAddressOfProperty(static_cast<asUINT>(f.propertyIndex));
        if (!address) return;
        auto number = [&](float fallback) { return j.is_number() ? j.get<float>() : fallback; };
        auto arrayAt = [&](size_t i, float fallback) { return j.is_array() && i < j.size() && j[i].is_number() ? j[i].get<float>() : fallback; };
        if (f.type == "float") {
            if (f.typeId == asTYPEID_DOUBLE) *static_cast<double*>(address) = number(0.0f);
            else *static_cast<float*>(address) = number(0.0f);
        } else if (f.type == "int" || f.type == "KeyCode") {
            *static_cast<int*>(address) = j.is_number() ? j.get<int>() : 0;
        } else if (f.type == "bool") {
            *static_cast<bool*>(address) = j.is_boolean() ? j.get<bool>() : false;
        } else if (f.type == "string") {
            *static_cast<std::string*>(address) = j.is_string() ? j.get<std::string>() : std::string();
        } else if (f.type == "Vector3") {
            *static_cast<ScriptApi::Vec3*>(address) = ScriptApi::Vec3{ arrayAt(0, 0.0f), arrayAt(1, 0.0f), arrayAt(2, 0.0f) };
        } else if (f.type == "Vector2") {
            *static_cast<ScriptApi::Vec2*>(address) = ScriptApi::Vec2{ arrayAt(0, 0.0f), arrayAt(1, 0.0f) };
        } else if (f.type == "Color") {
            *static_cast<ScriptApi::Color*>(address) = ScriptApi::Color{ arrayAt(0, 1.0f), arrayAt(1, 1.0f), arrayAt(2, 1.0f), arrayAt(3, 1.0f) };
        } else if (f.type == "GameObject") {
            static_cast<ScriptApi::ObjectRef*>(address)->id = j.is_number() ? j.get<uint32_t>() : 0u;
        } else if (f.type == "enum") {
            const std::string name = j.is_string() ? j.get<std::string>() : std::string();
            for (size_t k = 0; k < f.options.size(); ++k) {
                if (f.options[k] == name) { *static_cast<int*>(address) = f.optionValues[k]; break; }
            }
        }
    }

    // ============================================================
    // 変数を名前で読み書きする (ビヘイビアツリーの GetField / SetField)
    // ============================================================
    const ScriptEngine::ValueTypeIds& ScriptEngine::ValueTypes() const {
        if (!valueTypes_.ready && engine_) {
            valueTypes_.string = engine_->GetTypeIdByDecl("string");
            valueTypes_.vector3 = engine_->GetTypeIdByDecl("Vector3");
            valueTypes_.vector2 = engine_->GetTypeIdByDecl("Vector2");
            valueTypes_.color = engine_->GetTypeIdByDecl("Color");
            valueTypes_.gameObject = engine_->GetTypeIdByDecl("GameObject");
            valueTypes_.ready = true;
        }
        return valueTypes_;
    }

    bool ScriptEngine::ToValue(int typeId, const void* address, AI::BTValue& out) const {
        if (!address || !engine_) return false;
        const ValueTypeIds& ids = ValueTypes();
        switch (typeId) {
        case asTYPEID_BOOL:   out = AI::BTValue::Bool(*static_cast<const bool*>(address)); return true;
        case asTYPEID_INT8:   out = AI::BTValue::Number(*static_cast<const int8_t*>(address)); return true;
        case asTYPEID_INT16:  out = AI::BTValue::Number(*static_cast<const int16_t*>(address)); return true;
        case asTYPEID_INT32:  out = AI::BTValue::Number(static_cast<float>(*static_cast<const int32_t*>(address))); return true;
        case asTYPEID_INT64:  out = AI::BTValue::Number(static_cast<float>(*static_cast<const int64_t*>(address))); return true;
        case asTYPEID_UINT8:  out = AI::BTValue::Number(*static_cast<const uint8_t*>(address)); return true;
        case asTYPEID_UINT16: out = AI::BTValue::Number(*static_cast<const uint16_t*>(address)); return true;
        case asTYPEID_UINT32: out = AI::BTValue::Number(static_cast<float>(*static_cast<const uint32_t*>(address))); return true;
        case asTYPEID_UINT64: out = AI::BTValue::Number(static_cast<float>(*static_cast<const uint64_t*>(address))); return true;
        case asTYPEID_FLOAT:  out = AI::BTValue::Number(*static_cast<const float*>(address)); return true;
        case asTYPEID_DOUBLE: out = AI::BTValue::Number(static_cast<float>(*static_cast<const double*>(address))); return true;
        default: break;
        }
        if (typeId == ids.string) { out = AI::BTValue::String(*static_cast<const std::string*>(address)); return true; }
        if (typeId == ids.vector3) {
            const auto* v = static_cast<const ScriptApi::Vec3*>(address);
            out = AI::BTValue::Vector(v->x, v->y, v->z);
            return true;
        }
        if (typeId == ids.vector2) {
            const auto* v = static_cast<const ScriptApi::Vec2*>(address);
            out = AI::BTValue::Vector(v->x, v->y, 0.0f);
            return true;
        }
        if (typeId == ids.color) {
            const auto* c = static_cast<const ScriptApi::Color*>(address);
            out = AI::BTValue::Vector(c->r, c->g, c->b);
            return true;
        }
        if (typeId == ids.gameObject) { out = AI::BTValue::Object(static_cast<const ScriptApi::ObjectRef*>(address)->id); return true; }
        // enum : 値の名前 (無ければ数)
        if (asITypeInfo* t = engine_->GetTypeInfoById(typeId); t && (t->GetFlags() & asOBJ_ENUM)) {
            const int value = *static_cast<const int*>(address);
            for (asUINT i = 0; i < t->GetEnumValueCount(); ++i) {
                int v = 0;
                const char* name = t->GetEnumValueByIndex(i, &v);
                if (v == value && name) { out = AI::BTValue::String(name); return true; }
            }
            out = AI::BTValue::Number(static_cast<float>(value));
            return true;
        }
        return false;   // ハンドル (Health@ など) や配列は読まない
    }

    bool ScriptEngine::FromValue(int typeId, void* address, const AI::BTValue& value) const {
        if (!address || !engine_) return false;
        const ValueTypeIds& ids = ValueTypes();
        const float n = value.AsNumber();
        const long long whole = std::llround(n);
        switch (typeId) {
        case asTYPEID_BOOL:   *static_cast<bool*>(address) = value.AsBool(); return true;
        case asTYPEID_INT8:   *static_cast<int8_t*>(address) = static_cast<int8_t>(whole); return true;
        case asTYPEID_INT16:  *static_cast<int16_t*>(address) = static_cast<int16_t>(whole); return true;
        case asTYPEID_INT32:  *static_cast<int32_t*>(address) = static_cast<int32_t>(whole); return true;
        case asTYPEID_INT64:  *static_cast<int64_t*>(address) = static_cast<int64_t>(whole); return true;
        case asTYPEID_UINT8:  *static_cast<uint8_t*>(address) = static_cast<uint8_t>(whole); return true;
        case asTYPEID_UINT16: *static_cast<uint16_t*>(address) = static_cast<uint16_t>(whole); return true;
        case asTYPEID_UINT32: *static_cast<uint32_t*>(address) = static_cast<uint32_t>(whole); return true;
        case asTYPEID_UINT64: *static_cast<uint64_t*>(address) = static_cast<uint64_t>(whole); return true;
        case asTYPEID_FLOAT:  *static_cast<float*>(address) = n; return true;
        case asTYPEID_DOUBLE: *static_cast<double*>(address) = n; return true;
        default: break;
        }
        if (typeId == ids.string) { *static_cast<std::string*>(address) = value.ToString(); return true; }
        const AI::BTVec v = value.AsVector();
        if (typeId == ids.vector3) { *static_cast<ScriptApi::Vec3*>(address) = ScriptApi::Vec3{ v.x, v.y, v.z }; return true; }
        if (typeId == ids.vector2) { *static_cast<ScriptApi::Vec2*>(address) = ScriptApi::Vec2{ v.x, v.y }; return true; }
        if (typeId == ids.color) {
            auto* c = static_cast<ScriptApi::Color*>(address);
            c->r = v.x; c->g = v.y; c->b = v.z;
            return true;
        }
        if (typeId == ids.gameObject) {
            if (value.kind != AI::BTValue::Kind::Object && value.kind != AI::BTValue::Kind::None) return false;
            static_cast<ScriptApi::ObjectRef*>(address)->id = value.object;
            return true;
        }
        if (asITypeInfo* t = engine_->GetTypeInfoById(typeId); t && (t->GetFlags() & asOBJ_ENUM)) {
            if (value.kind == AI::BTValue::Kind::String) {
                for (asUINT i = 0; i < t->GetEnumValueCount(); ++i) {
                    int ev = 0;
                    const char* name = t->GetEnumValueByIndex(i, &ev);
                    if (name && value.text == name) { *static_cast<int*>(address) = ev; return true; }
                }
                return false;
            }
            *static_cast<int*>(address) = static_cast<int>(whole);
            return true;
        }
        return false;
    }

    bool ScriptEngine::ReadProperty(asIScriptObject* object, const std::string& name, AI::BTValue& out) {
        if (!object || !engine_ || name.empty()) return false;
        for (asUINT i = 0; i < object->GetPropertyCount(); ++i) {
            const char* n = object->GetPropertyName(i);
            if (!n || name != n) continue;
            return ToValue(object->GetPropertyTypeId(i), object->GetAddressOfProperty(i), out);
        }
        // get_<名前> (bool isDead { get const { ... } } など)
        asITypeInfo* type = object->GetObjectType();
        asIScriptFunction* getter = type ? type->GetMethodByName(("get_" + name).c_str()) : nullptr;
        if (!getter || getter->GetParamCount() != 0) return false;
        asIScriptContext* ctx = Prepare(object, getter);
        if (!ctx) return false;
        Watchdog dog;
        dog.start = NowSeconds();
        ctx->SetLineCallback(asFUNCTION(LineCallback), &dog, asCALL_CDECL);
        bool ok = false;
        if (ctx->Execute() == asEXECUTION_FINISHED) {
            const int typeId = getter->GetReturnTypeId();
            void* address = (typeId & asTYPEID_MASK_OBJECT) ? ctx->GetReturnObject() : ctx->GetAddressOfReturnValue();
            ok = ToValue(typeId, address, out);
        } else {
            AddLog(1, "[BehaviorTree] " + std::string(type->GetName()) + "." + name + " を読めませんでした");
        }
        ctx->ClearLineCallback();
        engine_->ReturnContext(ctx);
        return ok;
    }

    bool ScriptEngine::WriteProperty(asIScriptObject* object, const std::string& name, const AI::BTValue& value) {
        if (!object || !engine_ || name.empty()) return false;
        for (asUINT i = 0; i < object->GetPropertyCount(); ++i) {
            const char* n = object->GetPropertyName(i);
            if (!n || name != n) continue;
            return FromValue(object->GetPropertyTypeId(i), object->GetAddressOfProperty(i), value);
        }
        // set_<名前> (引数 1 つで、数・真偽・文字列・ベクトルのもの)
        asITypeInfo* type = object->GetObjectType();
        asIScriptFunction* setter = type ? type->GetMethodByName(("set_" + name).c_str()) : nullptr;
        if (!setter || setter->GetParamCount() != 1) return false;
        int typeId = 0;
        asDWORD flags = 0;
        setter->GetParam(0, &typeId, &flags);
        asIScriptContext* ctx = Prepare(object, setter);
        if (!ctx) return false;
        bool ok = true;
        const ValueTypeIds& ids = ValueTypes();
        std::string text;
        ScriptApi::Vec3 v3{};
        if (typeId == asTYPEID_FLOAT) ctx->SetArgFloat(0, value.AsNumber());
        else if (typeId == asTYPEID_DOUBLE) ctx->SetArgDouble(0, value.AsNumber());
        else if (typeId == asTYPEID_INT32) ctx->SetArgDWord(0, static_cast<asDWORD>(static_cast<int>(std::lround(value.AsNumber()))));
        else if (typeId == asTYPEID_BOOL) ctx->SetArgByte(0, value.AsBool() ? 1 : 0);
        else if (typeId == ids.string) { text = value.ToString(); ok = ((flags & asTM_INOUTREF) ? ctx->SetArgAddress(0, &text) : ctx->SetArgObject(0, &text)) >= 0; }
        else if (typeId == ids.vector3) { const AI::BTVec v = value.AsVector(); v3 = ScriptApi::Vec3{ v.x, v.y, v.z }; ok = ((flags & asTM_INOUTREF) ? ctx->SetArgAddress(0, &v3) : ctx->SetArgObject(0, &v3)) >= 0; }
        else ok = false;
        if (ok) {
            Watchdog dog;
            dog.start = NowSeconds();
            ctx->SetLineCallback(asFUNCTION(LineCallback), &dog, asCALL_CDECL);
            ok = ctx->Execute() == asEXECUTION_FINISHED;
            ctx->ClearLineCallback();
        }
        engine_->ReturnContext(ctx);
        return ok;
    }

    std::vector<ScriptEngine::PropertyEntry> ScriptEngine::ListProperties(const std::string& className) const {
        std::vector<PropertyEntry> list;
        const ScriptTypeInfo* info = FindType(className);
        if (!info || !info->type || !engine_) return list;
        asITypeInfo* type = info->type;
        // Component (基底) の物は除く
        std::set<std::string> baseNames;
        for (asITypeInfo* t = type->GetBaseType(); t; t = t->GetBaseType()) {
            if (std::string(t->GetName()) != "Component") continue;
            for (asUINT i = 0; i < t->GetPropertyCount(); ++i) {
                const char* n = nullptr;
                t->GetProperty(i, &n);
                if (n) baseNames.insert(n);
            }
            for (asUINT i = 0; i < t->GetMethodCount(); ++i) {
                if (asIScriptFunction* f = t->GetMethodByIndex(i)) baseNames.insert(f->GetName());
            }
        }
        std::set<std::string> seen;
        for (asUINT i = 0; i < type->GetPropertyCount(); ++i) {
            const char* n = nullptr;
            int typeId = 0;
            bool isPrivate = false, isProtected = false;
            type->GetProperty(i, &n, &typeId, &isPrivate, &isProtected);
            if (!n || baseNames.count(n) || !seen.insert(n).second) continue;
            // 値に変えられる型だけ (ハンドルや配列は出さない)
            if (!(typeId & (asTYPEID_OBJHANDLE | asTYPEID_TEMPLATE))) {
                PropertyEntry e;
                e.name = n;
                e.type = engine_->GetTypeDeclaration(typeId, true);
                e.isPrivate = isPrivate || isProtected;
                const ValueTypeIds& ids = ValueTypes();
                const bool primitive = typeId > 0 && typeId <= asTYPEID_DOUBLE;
                asITypeInfo* ti = engine_->GetTypeInfoById(typeId);
                const bool isEnum = ti && (ti->GetFlags() & asOBJ_ENUM);
                if (primitive || isEnum || typeId == ids.string || typeId == ids.vector3 || typeId == ids.vector2 || typeId == ids.color || typeId == ids.gameObject) {
                    list.push_back(std::move(e));
                }
            }
        }
        // get_ / set_ のプロパティ
        for (asUINT i = 0; i < type->GetMethodCount(); ++i) {
            asIScriptFunction* f = type->GetMethodByIndex(i);
            if (!f) continue;
            const std::string fn = f->GetName();
            if (fn.rfind("get_", 0) != 0 || f->GetParamCount() != 0) continue;
            const std::string n = fn.substr(4);
            if (n.empty() || baseNames.count(fn) || !seen.insert(n).second) continue;
            PropertyEntry e;
            e.name = n;
            e.type = engine_->GetTypeDeclaration(f->GetReturnTypeId(), true);
            e.writable = type->GetMethodByName(("set_" + n).c_str()) != nullptr;
            list.push_back(std::move(e));
        }
        return list;
    }

    void ScriptEngine::Call(asIScriptObject* object, asIScriptFunction* function, const char* what) {
        if (!object || !function) return;
        Execute(Prepare(object, function), what);
    }

    void ScriptEngine::CallFloat(asIScriptObject* object, asIScriptFunction* function, float value, const char* what) {
        if (!object || !function) return;
        asIScriptContext* ctx = Prepare(object, function);
        if (!ctx) return;
        if (function->GetParamCount() == 1) ctx->SetArgFloat(0, value);
        Execute(ctx, what);
    }

    // 値渡し (GameObject other) と参照渡し (const GameObject &in other) のどちらで書いてもよい
    void ScriptEngine::CallObject(asIScriptObject* object, asIScriptFunction* function, uint32_t objectId, const char* what) {
        if (!object || !function) return;
        asIScriptContext* ctx = Prepare(object, function);
        if (!ctx) return;
        ScriptApi::ObjectRef other{ objectId };
        int typeId = 0;
        asDWORD flags = 0;
        function->GetParam(0, &typeId, &flags);
        if (flags & asTM_INOUTREF) ctx->SetArgAddress(0, &other);
        else ctx->SetArgObject(0, &other);
        Execute(ctx, what);
    }

    void ScriptEngine::CallEvent(asIScriptObject* object, asIScriptFunction* function, const std::string& name, uint32_t senderId) {
        if (!object || !function) return;
        asIScriptContext* ctx = Prepare(object, function);
        if (!ctx) return;
        std::string eventName = name;
        ScriptApi::ObjectRef sender{ senderId };
        int typeId = 0;
        asDWORD flags = 0;
        function->GetParam(0, &typeId, &flags);
        if (flags & asTM_INOUTREF) ctx->SetArgAddress(0, &eventName);
        else ctx->SetArgObject(0, &eventName);
        function->GetParam(1, &typeId, &flags);
        if (flags & asTM_INOUTREF) ctx->SetArgAddress(1, &sender);
        else ctx->SetArgObject(1, &sender);
        Execute(ctx, "OnEvent");
    }

    void ScriptEngine::ReleaseObject(asIScriptObject* object) {
        if (object && engine_) object->Release();
    }

    std::string ScriptEngine::StatusText() const {
        if (engineFailed_) return "AngelScript を起動できませんでした";
        if (HasCompileErrors()) return "コンパイルエラーあり";
        if (pendingReload_) return "Play を止めると反映";
        return "スクリプトのコンポーネント " + std::to_string(registered_.size()) + " 個";
    }

    // Assets/Scripts の *.as の「変化を検出するための値」(個数・サイズ・更新時刻から作る)
    uint64_t ScriptEngine::ScanSignature(bool& anyScript) const {
        anyScript = false;
        uint64_t hash = 1469598103934665603ull;
        auto mix = [&hash](uint64_t v) {
            hash ^= v;
            hash *= 1099511628211ull;
        };
        std::error_code ec;
        for (const fs::path& file : ListScripts()) {
            anyScript = true;
            mix(std::hash<std::string>{}(file.generic_string()));
            mix(static_cast<uint64_t>(fs::file_size(file, ec)));
            mix(static_cast<uint64_t>(fs::last_write_time(file, ec).time_since_epoch().count()));
        }
        return hash;
    }

    // ============================================================
    // ファイル
    // ============================================================
    fs::path ScriptEngine::ScriptFilePath(const std::string& className) {
        if (const ScriptTypeInfo* info = GetInstance()->FindType(className); info && !info->file.empty()) {
            return fs::path(std::u8string(reinterpret_cast<const char8_t*>(info->file.data()), info->file.size()));
        }
        return fs::path(kScriptsDir) / (className + kExtension);
    }

    bool ScriptEngine::HasScriptFile(const std::string& className) const {
        if (className.empty()) return false;
        if (IsScriptType(className)) return true;
        std::error_code ec;
        return fs::exists(fs::path(kScriptsDir) / (className + kExtension), ec);
    }

    bool ScriptEngine::CreateScript(const std::string& className, std::string& error) {
        if (!IsIdentifier(className)) {
            error = "名前は英字か _ で始め、英数字と _ だけにしてください (予約語・エンジンの型の名前は使えません)";
            return false;
        }
        if (ComponentRegistry::Get().IsRegistered(className)) {
            error = "同じ名前のコンポーネントが既にあります: " + className;
            return false;
        }
        std::error_code ec;
        const fs::path path = fs::path(kScriptsDir) / (className + kExtension);
        if (fs::exists(path, ec)) {
            error = "ファイルが既にあります: " + path.generic_string();
            return false;
        }
        if (!WriteIfChanged(path, NewComponentSource(className))) {
            error = "ファイルを作れませんでした: " + path.generic_string();
            return false;
        }
        WritePredefinedFile();
        AddLog(0, "[Script] 作成: " + path.generic_string());
        bool anyScript = false;
        lastSignature_ = ScanSignature(anyScript);
        RequestCompile();
        return true;
    }

    void ScriptEngine::OpenScript(const std::string& className) {
        std::error_code ec;
        const fs::path path = ScriptFilePath(className);
        if (!fs::exists(path, ec)) {
            AddLog(1, "[Script] " + path.generic_string() + " が見つかりません");
            OpenScriptsFolder();
            return;
        }
        WritePredefinedFile();
        OpenInVSCode(kScriptsDir, path);
    }

    void ScriptEngine::OpenFileInVSCode(const fs::path& workspace, const fs::path& file) {
        OpenInVSCode(workspace, file);
    }

    void ScriptEngine::OpenScriptsFolder() {
        std::error_code ec;
        fs::create_directories(kScriptsDir, ec);
        WritePredefinedFile();
        OpenInVSCode(kScriptsDir, fs::path());
    }

    // ============================================================
    // ログ (実体はエンジン共通の DebugLog。C++ のログと同じ Console に並べる)
    // ============================================================
    void ScriptEngine::AddLog(int level, const std::string& text) {
        std::printf("%s\n", text.c_str());
        DebugLog::Write(static_cast<LogLevel>((std::clamp)(level, 0, 2)), text);
    }

    std::vector<ScriptEngine::LogEntry> ScriptEngine::GetLogs() const {
        std::vector<LogEntry> result;
        for (const auto& e : DebugLog::GetEntries()) result.push_back({ static_cast<int>(e.level), e.text });
        return result;
    }

    void ScriptEngine::ClearLogs() {
        DebugLog::Clear();
    }

#ifdef EGG_EDITOR
    // ============================================================
    // エディタ UI
    // ============================================================
    void ScriptEngine::DrawMenu() {
        if (!ImGui::BeginMenu("Scripts")) return;
        if (ImGui::MenuItem("Recompile")) RequestCompile();
        if (ImGui::MenuItem("Open Scripts Folder (VSCode)")) OpenScriptsFolder();
        ImGui::Separator();
        if (ImGui::MenuItem("AI に聞く用にコピー")) CopyAIPrompt();
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("エンジンの説明 + 使える API + 選択中のオブジェクトのスクリプト + エラー を\n"
                "クリップボードにコピーします。ChatGPT / Gemini / Claude などのチャットに貼って、下に質問を書いてください");
        }
        if (ImGui::MenuItem("AI 用の説明ファイルを作り直す")) WriteAIGuide();
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("AGENTS.md / CLAUDE.md / .github/copilot-instructions.md (Copilot・Claude Code・Cursor などが自動で読む)\n"
                "チームのメモは AI_NOTES.md に書くと、最後に付け足されます");
        }
        ImGui::Separator();
        ImGui::TextDisabled("%s", StatusText().c_str());
        ImGui::TextDisabled("VSCode の色付け・補完 : 拡張機能「EGGEngine AngelScript」(VSCode で開くときに自動で入ります)");
        ImGui::EndMenu();
    }

    // ============================================================
    // AI アシスタント向け
    // ============================================================
    std::string ScriptEngine::BuildAIGuideText() {
        AIGuide::GuideInput input;
        for (const NativeComponentSummary& c : nativeComponents_) {
            AIGuide::ComponentInfo info;
            info.type = c.type;
            info.category = c.category;
            info.isAction = c.isAction;
            for (const auto& [type, name] : c.fields) info.fields.push_back({ type, name });
            input.components.push_back(std::move(info));
        }
        for (const fs::path& file : ListScripts()) {
            std::string text;
            ReadText(file, text);
            AIGuide::ScriptInfo info{ ToUtf8(file), AIGuide::SummaryOf(text) };
            std::replace(info.path.begin(), info.path.end(), '\\', '/');
            const bool kit = info.path.find("/Kit/") != std::string::npos;
            (kit ? input.kitScripts : input.userScripts).push_back(std::move(info));
        }
        return AIGuide::BuildGuide(input);
    }

    void ScriptEngine::WriteAIGuide() {
        std::error_code ec;
        if (!fs::exists(kScriptsDir, ec)) return;      // プロジェクトでない (Assets/Scripts が無い) 所には作らない
        std::vector<std::string> messages;
        AIGuide::WriteGuideFiles(BuildAIGuideText(), messages);
        for (const std::string& m : messages) AddLog(0, m);
    }

    ScriptEngine::AIContext ScriptEngine::CollectAIContext() {
        AIContext context;
        context.guide = BuildAIGuideText();
        std::string& predefined = context.predefined;
        if (engine_) {
            std::ostringstream out;
            ScriptApi::WritePredefined(engine_, out);
            predefined = out.str();
        }

        // 選択中のオブジェクトに付いているスクリプト
        std::vector<AIGuide::ChatFile>& scripts = context.scripts;
        std::set<std::string> added;
        auto addFile = [&](const std::string& path) {
            std::string key = path;
            std::replace(key.begin(), key.end(), '\\', '/');
            if (key.empty() || !added.insert(key).second) return;
            std::string text;
            if (ReadText(ProjectPaths::FromUtf8(path), text)) scripts.push_back({ key, text });
        };
        std::string& selectedName = context.selectedObject;
        if (SceneEditor* editor = SceneEditor::GetInstance(); editor && editor->HasScene() && editor->GetSelected() != 0) {
            if (const SceneObjectData* object = editor->GetData()->Find(editor->GetSelected())) {
                selectedName = object->name;
                for (const ComponentData& c : object->components) {
                    if (const ScriptTypeInfo* info = FindType(c.type)) addFile(info->file);
                }
            }
        }

        // エラー (コンパイルエラー + Console の最近のエラー)。エラーの出ているスクリプトも付ける
        std::vector<std::string>& errors = context.errors;
        errors = lastErrors_;
        const std::vector<LogEntry> logs = GetLogs();
        std::vector<std::string> recent;
        for (auto it = logs.rbegin(); it != logs.rend() && recent.size() < 20; ++it) {
            if (it->level < 2) continue;
            if (it->text.rfind("[Script] コンパイルエラー", 0) == 0) continue;
            if (std::find(errors.begin(), errors.end(), it->text) != errors.end()) continue;
            recent.push_back(it->text);
        }
        errors.insert(errors.end(), recent.rbegin(), recent.rend());
        for (const std::string& e : errors) {
            const size_t start = e.find(kScriptsDir);
            if (start == std::string::npos) continue;
            const size_t end = e.find(kExtension, start);
            if (end == std::string::npos) continue;
            const std::string path = e.substr(start, end + std::strlen(kExtension) - start);
            if (path.find("/EGGEngine/") == std::string::npos) addFile(path);
        }
        return context;
    }

    void ScriptEngine::CopyAIPrompt() {
        const AIContext context = CollectAIContext();
        const std::vector<AIGuide::ChatFile>& scripts = context.scripts;
        const std::vector<std::string>& errors = context.errors;
        const std::string text = AIGuide::BuildChatText(context.guide, context.predefined, scripts, errors, context.selectedObject);
        ImGui::SetClipboardText(text.c_str());
        AddLog(0, "[AI] AI に聞く用の文章をコピーしました (" + std::to_string(text.size() / 1024) + " KB、スクリプト " +
            std::to_string(scripts.size()) + " 個、エラー " + std::to_string(errors.size()) + " 件)。チャットに貼って、一番下に質問を書いてください");
    }

    void ScriptEngine::DrawInspectorStatus() {
        if (HasCompileErrors()) {
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "スクリプトのコンパイルエラーがあります (Console を参照)");
        } else if (pendingReload_) {
            ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "Play を止めるとスクリプトの変更が反映されます");
        }
    }

    bool ScriptEngine::DrawNewScriptPopup(std::string& createdName) {
        bool created = false;
        if (ImGui::BeginPopupModal(kNewScriptPopupId, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            if (ImGui::IsWindowAppearing()) {
                newScriptError_.clear();
                ImGui::SetKeyboardFocusHere();
            }
            ImGui::TextUnformatted("スクリプトのコンポーネントを作成します (Assets/Scripts/<名前>.as)");
            const bool enter = ImGui::InputText("Name", newScriptName_, sizeof(newScriptName_), ImGuiInputTextFlags_EnterReturnsTrue);
            if (!newScriptError_.empty()) {
                ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", newScriptError_.c_str());
            }
            if (ImGui::Button("Create and Edit") || enter) {
                const std::string name = newScriptName_;
                if (CreateScript(name, newScriptError_)) {
                    createdName = name;
                    created = true;
                    OpenScript(name);
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        return created;
    }
#endif

} // namespace EGGEngine
