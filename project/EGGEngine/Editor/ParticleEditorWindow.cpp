#include "EGGEngine/Editor/ParticleEditorWindow.h"

#ifdef EGG_EDITOR

#include "externals/imgui/imgui.h"
#include "EGGEngine/Component/ParticleComponents.h"
#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/Editor/SceneEditor.h"
#include "EGGEngine/Particle/ParticleSystem.h"
#include "EGGEngine/SceneData/SceneMath.h"
#include "EGGEngine/SceneData/SceneObjectManager.h"

namespace EGGEngine {

    namespace ParticleEditing {

        const std::vector<std::string>& EmitterPresets() {
            static const std::vector<std::string> p = { "Basic", "Fire", "Smoke", "Sparkle", "Snow", "Explosion", "Holy" };
            return p;
        }
        const std::vector<std::string>& FieldPresets() {
            static const std::vector<std::string> p = { "Wind", "Gravity", "Attract", "Repel", "Vortex", "Drag", "Turbulence" };
            return p;
        }

        // ---- プリセットの中身 ----
        ParticleEmitterSettings EmitterPreset(const std::string& name) {
            ParticleEmitterSettings s;
            if (name == "Fire") {
                s.rate = 45.0f; s.shape = "Circle"; s.shapeSize = { 0.5f, 0.5f, 0.5f }; s.spread = 12.0f;
                s.speedMin = 1.2f; s.speedMax = 2.2f; s.lifeMin = 0.6f; s.lifeMax = 1.1f;
                s.sizeStart = 0.45f; s.sizeEnd = 0.05f;
                s.colorStart = { 1.0f, 0.65f, 0.2f, 1.0f }; s.colorEnd = { 1.0f, 0.1f, 0.05f, 0.0f };
            } else if (name == "Smoke") {
                s.rate = 10.0f; s.spread = 15.0f; s.speedMin = 0.4f; s.speedMax = 0.9f; s.lifeMin = 2.0f; s.lifeMax = 3.0f;
                s.sizeStart = 0.3f; s.sizeEnd = 1.3f; s.spinMin = -40.0f; s.spinMax = 40.0f;
                s.colorStart = { 0.6f, 0.6f, 0.6f, 0.35f }; s.colorEnd = { 0.4f, 0.4f, 0.4f, 0.0f };
            } else if (name == "Sparkle") {
                s.rate = 30.0f; s.shape = "Sphere"; s.shapeSize = { 1.0f, 1.0f, 1.0f }; s.spread = 180.0f;
                s.speedMin = 0.1f; s.speedMax = 0.4f; s.lifeMin = 0.5f; s.lifeMax = 1.2f;
                s.sizeStart = 0.18f; s.sizeEnd = 0.0f; s.sizeRandom = 0.5f;
                s.colorStart = { 0.7f, 0.9f, 1.0f, 1.0f }; s.colorEnd = { 1.0f, 0.6f, 1.0f, 0.0f };
            } else if (name == "Snow") {
                s.rate = 25.0f; s.shape = "Box"; s.shapeSize = { 6.0f, 0.2f, 6.0f }; s.direction = { 0.0f, -1.0f, 0.0f }; s.spread = 10.0f;
                s.speedMin = 0.5f; s.speedMax = 1.0f; s.lifeMin = 4.0f; s.lifeMax = 6.0f; s.maxParticles = 512;
                s.sizeStart = 0.1f; s.sizeEnd = 0.1f; s.sizeRandom = 0.4f;
                s.colorStart = { 1.0f, 1.0f, 1.0f, 0.9f }; s.colorEnd = { 1.0f, 1.0f, 1.0f, 0.0f };
            } else if (name == "Explosion") {
                s.loop = false; s.duration = 1.0f; s.rate = 0.0f; s.burst = 80; s.spread = 180.0f;
                s.speedMin = 3.0f; s.speedMax = 6.0f; s.lifeMin = 0.5f; s.lifeMax = 1.0f; s.drag = 2.5f;
                s.sizeStart = 0.35f; s.sizeEnd = 0.05f;
                s.colorStart = { 1.0f, 0.9f, 0.4f, 1.0f }; s.colorEnd = { 1.0f, 0.2f, 0.05f, 0.0f };
            } else if (name == "Holy") {
                // モデルの面から、細かい光の粒が外へ湧き出て、ゆっくり昇って消える (モデルを付けたオブジェクトに付ける)
                s.shape = "Mesh"; s.normalDirection = 0.85f; s.spread = 20.0f;
                s.rate = 350.0f; s.maxParticles = 1500;
                s.speedMin = 0.05f; s.speedMax = 0.35f; s.lifeMin = 1.2f; s.lifeMax = 2.6f;
                s.sizeStart = 0.07f; s.sizeEnd = 0.0f; s.sizeRandom = 0.6f;
                s.colorStart = { 1.0f, 0.92f, 0.7f, 1.0f }; s.colorEnd = { 1.0f, 0.75f, 0.4f, 0.0f };
                s.gravity = { 0.0f, 0.35f, 0.0f }; s.drag = 0.6f;
                s.intensity = 2.5f; s.twinkle = 0.8f; s.twinkleSpeed = 3.0f;
            }
            return s;
        }

        ParticleFieldSettings FieldPreset(const std::string& name) {
            ParticleFieldSettings s;
            s.size = { 4.0f, 3.0f, 3.0f };
            if (name == "Wind") { s.type = "Acceleration"; s.direction = { -1.0f, 0.0f, 0.0f }; s.strength = 4.0f; }
            else if (name == "Gravity") { s.type = "Acceleration"; s.direction = { 0.0f, -1.0f, 0.0f }; s.strength = 9.8f; s.localSpace = false; }
            else if (name == "Attract") { s.type = "Attract"; s.strength = 6.0f; }
            else if (name == "Repel") { s.type = "Repel"; s.strength = 6.0f; }
            else if (name == "Vortex") { s.type = "Vortex"; s.direction = { 0.0f, 1.0f, 0.0f }; s.strength = 5.0f; s.vortexPull = 1.5f; }
            else if (name == "Drag") { s.type = "Drag"; s.strength = 2.5f; }
            else if (name == "Turbulence") { s.type = "Turbulence"; s.strength = 4.0f; s.frequency = 1.0f; }
            return s;
        }

        nlohmann::json ToParams(ParticleEmitterSettings s) { JsonWriteVisitor w; ReflectEmitterSettings(w, s); return w.Result(); }
        nlohmann::json ToParams(ParticleFieldSettings s) { JsonWriteVisitor w; ReflectFieldSettings(w, s); return w.Result(); }

        uint32_t CreateObject(const std::string& name, const std::string& type, const nlohmann::json& params) {
            SceneEditor* ed = SceneEditor::GetInstance();
            SceneData* data = ed->GetData();
            if (!data || ed->IsPlaying()) return 0;
            Vector3 position{ 0.0f, 0.0f, 0.0f };
            if (const SceneObjectData* selected = data->Find(ed->GetSelected())) {
                position = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, ComputeWorldMatrix(*data, *selected));
            }
            const uint32_t id = data->AddNamed(name, "", position);
            if (SceneObjectData* o = data->Find(id)) {
                ComponentData cd;
                cd.type = type;
                cd.params = params;
                o->components.push_back(cd);
            }
            data->dirty = true;
            ed->Select(id);
            return id;
        }

        uint32_t CreateEmitter(const std::string& preset) {
            return CreateObject("Particle " + preset, "ParticleEmitter", ToParams(EmitterPreset(preset)));
        }
        uint32_t CreateField(const std::string& preset) {
            return CreateObject("Field " + preset, "ParticleField", ToParams(FieldPreset(preset)));
        }

        // 選択中のオブジェクトの、最初のその種類のコンポーネントにプリセットを当て直す
        void ApplyPreset(SceneObjectData& o, const std::string& type, const nlohmann::json& params) {
            for (ComponentData& cd : o.components) {
                if (cd.type != type) continue;
                // 見た目 (テクスチャ) は残す
                nlohmann::json p = params;
                if (type == "ParticleEmitter" && cd.params.contains("texture")) p["texture"] = cd.params["texture"];
                cd.params = p;
                return;
            }
        }
    }

    void ParticleEditorWindow::Update() {
        ParticleSystem::Options().selected = SceneEditor::GetInstance()->GetSelected();
    }

    void ParticleEditorWindow::Draw() {
        if (!ImGui::Begin(GetName(), &isOpen_)) { ImGui::End(); return; }
        SceneEditor* ed = SceneEditor::GetInstance();
        SceneData* data = ed->GetData();
        SceneObjectManager* manager = ed->GetManager();
        if (!data || !manager) {
            ImGui::TextDisabled("シーンがありません");
            ImGui::End();
            return;
        }
        ParticleSystem::EditorOptions& options = ParticleSystem::Options();
        ParticleSystem& system = manager->GetParticleSystem();

        // ---- プレビュー ----
        ImGui::TextUnformatted("Preview");
        if (ed->IsPlaying()) {
            ImGui::TextDisabled("Play 中はいつも動きます");
        } else {
            if (ImGui::Button(options.previewPlaying ? "一時停止" : "再生")) options.previewPlaying = !options.previewPlaying;
            ImGui::SameLine();
            if (ImGui::Button("最初から")) { options.restartRequested = true; options.previewPlaying = true; }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(120.0f);
            ImGui::SliderFloat("速さ", &options.previewSpeed, 0.0f, 3.0f, "%.2fx");
        }
        const ParticleSystem::Stats stats = system.GetStats();
        ImGui::TextDisabled("エミッター %d / フィールド %d / パーティクル %d", stats.emitters, stats.fields, stats.particles);

        // ---- 表示 ----
        ImGui::Checkbox("フィールドの範囲と流れ", &options.showFields);
        ImGui::SameLine();
        ImGui::Checkbox("エミッターの形", &options.showEmitters);
        ImGui::Checkbox("選択中の物だけ表示", &options.onlySelected);
        ImGui::Separator();

        // ---- 作る ----
        ImGui::BeginDisabled(ed->IsPlaying());
        if (ImGui::Button("+ エミッター")) ImGui::OpenPopup("AddEmitter");
        ImGui::SameLine();
        if (ImGui::Button("+ フィールド")) ImGui::OpenPopup("AddField");
        if (ImGui::BeginPopup("AddEmitter")) {
            for (const std::string& p : ParticleEditing::EmitterPresets()) if (ImGui::MenuItem(p.c_str())) ParticleEditing::CreateEmitter(p);
            ImGui::EndPopup();
        }
        if (ImGui::BeginPopup("AddField")) {
            for (const std::string& p : ParticleEditing::FieldPresets()) if (ImGui::MenuItem(p.c_str())) ParticleEditing::CreateField(p);
            ImGui::EndPopup();
        }
        ImGui::EndDisabled();

        // ---- 一覧 ----
        auto hasComponent = [](const SceneObjectData& o, const char* type) {
            for (const ComponentData& cd : o.components) if (cd.type == type) return true;
            return false;
        };
        ImGui::Separator();
        ImGui::TextUnformatted("エミッター");
        for (const SceneObjectData& o : data->objects) {
            if (!hasComponent(o, "ParticleEmitter")) continue;
            ImGui::PushID(static_cast<int>(o.id));
            const std::string label = o.name + "  (" + std::to_string(system.GetParticleCount(o.id)) + ")";
            if (ImGui::Selectable(label.c_str(), ed->GetSelected() == o.id)) ed->Select(o.id);
            ImGui::PopID();
        }
        ImGui::Spacing();
        ImGui::TextUnformatted("フィールド");
        for (const SceneObjectData& o : data->objects) {
            if (!hasComponent(o, "ParticleField")) continue;
            std::string type;
            for (const ComponentData& cd : o.components) {
                if (cd.type == "ParticleField") { type = cd.params.value("fieldType", std::string("Acceleration")); break; }
            }
            ImGui::PushID(static_cast<int>(o.id));
            const std::string label = o.name + "  [" + type + "]";
            if (ImGui::Selectable(label.c_str(), ed->GetSelected() == o.id)) ed->Select(o.id);
            ImGui::PopID();
        }

        // ---- 選択中の物にプリセットを当て直す ----
        if (SceneObjectData* selected = data->Find(ed->GetSelected()); selected && !ed->IsPlaying()) {
            const bool emitter = hasComponent(*selected, "ParticleEmitter");
            const bool field = hasComponent(*selected, "ParticleField");
            if (emitter || field) {
                ImGui::Separator();
                ImGui::TextDisabled("選択中 : %s  (細かい値は Inspector で)", selected->name.c_str());
                if (emitter && ImGui::BeginCombo("エミッターのプリセット", "当て直す...")) {
                    for (const std::string& p : ParticleEditing::EmitterPresets()) {
                        if (ImGui::Selectable(p.c_str())) {
                            ParticleEditing::ApplyPreset(*selected, "ParticleEmitter", ParticleEditing::ToParams(ParticleEditing::EmitterPreset(p)));
                            data->dirty = true;
                            options.restartRequested = true;
                        }
                    }
                    ImGui::EndCombo();
                }
                if (field && ImGui::BeginCombo("フィールドのプリセット", "当て直す...")) {
                    for (const std::string& p : ParticleEditing::FieldPresets()) {
                        if (ImGui::Selectable(p.c_str())) {
                            ParticleEditing::ApplyPreset(*selected, "ParticleField", ParticleEditing::ToParams(ParticleEditing::FieldPreset(p)));
                            data->dirty = true;
                        }
                    }
                    ImGui::EndCombo();
                }
            }
        }
        ImGui::End();
    }

} // namespace EGGEngine

#endif // EGG_EDITOR
