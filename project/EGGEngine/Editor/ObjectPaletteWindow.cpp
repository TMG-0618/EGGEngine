#ifdef EGG_EDITOR
#include "ObjectPaletteWindow.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "externals/imgui/imgui.h"
#include "EGGEngine/Editor/SceneEditor.h"
#include "EGGEngine/SceneData/SceneData.h"
#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/Model/PrimitiveMesh.h"
#include "EGGEngine/Scripting/ScriptEngine.h"
#include "EGGEngine/UI/UIPlatform.h"

namespace EGGEngine {

    bool ObjectPaletteWindow::twoD_ = false;

    namespace {

        using json = nlohmann::json;

        // ============================================================
        // 部品の一覧
        // ============================================================
        struct Preset {
            const char* id;
            const char* label;
            const char* category;
            const char* description;
        };

        const Preset kPresets[] = {
            { "Player", "プレイヤー", "キャラクター",
              "動く・ジャンプ・弾を撃つ (J / X ボタン)・体力。\n3D : PlayerMove3D / 2D : PlayerMove2D + Rigidbody + Health + Shooter\n体力は UI の「HP バー」に出る。倒れると Game.Over" },
            { "Enemy", "敵 (追いかける)", "キャラクター",
              "近づくと追いかけてきて、さわるとダメージ。倒すと 100 点。\nEnemyChase + Health + DamageOnTouch + Rigidbody" },
            { "Turret", "敵 (弾を撃つ)", "キャラクター",
              "プレイヤーが近づくと弾を撃ってくる砲台。\nShooter (autoFire) + Health" },
            { "Spawner", "敵が湧く場所", "キャラクター",
              "敵を一定の間隔で出す (最大 5 体ずつ、全部で 10 体)。全部倒すと Game.Clear。\nSpawner + 出す敵 (非表示)" },
            { "Coin", "コイン", "アイテム・ゴール", "取ると 10 点。くるくる回る。\nItemPickup + Floating" },
            { "HealItem", "回復アイテム", "アイテム・ゴール", "取ると体力が 1 回復する。\nItemPickup (heal)" },
            { "Goal", "ゴール", "アイテム・ゴール", "プレイヤーがさわるとクリア (Game.Clear)。\nGoal" },
            { "Ground", "地面", "ステージ", "大きな床。\nBox + AABB コライダー" },
            { "Block", "ブロック", "ステージ", "1 マスの箱 (壁・足場)。\nBox + AABB コライダー" },
            { "MovingPlatform", "動く床", "ステージ", "行ったり来たりする床。\nPatrol" },
            { "Spikes", "トゲ", "ステージ", "さわるとダメージ。\nDamageOnTouch" },
            { "FallZone", "落下でゲームオーバー", "ステージ", "プレイヤーが y = -10 より下に落ちたら倒れる。\nKillZone (useBelowY)" },
            { "GameRules", "ゲームの流れ", "仕組み",
              "ゲームオーバー / クリアの文字を出して、やり直し / 次のシーンへ。点数も数える。\nGameRules + ScoreManager (と UI の文字)" },
            { "Camera", "追いかけるカメラ", "仕組み", "プレイヤー (tag が Player の物) を追いかけるカメラ。\nCameraComponent + FollowCamera" },
            { "HPBar", "HP バー", "UI", "プレイヤーの体力のゲージ (左上)。\nUIImage + UIGauge (Player HP)" },
            { "ScoreText", "点数", "UI", "SCORE の表示 (右上)。\nUIText (Score)" },
            { "TimeText", "残り時間", "UI", "TIME の表示 (上)。GameRules の timeLimit を入れると減っていく。\nUIText (Time)" },
            { "Title", "タイトル画面", "UI", "タイトルと「PRESS START」。押すと nextScene へ (Inspector で入れる)。\nUIText + PressToStart" },
        };

        const char* kCategories[] = { "キャラクター", "アイテム・ゴール", "ステージ", "仕組み", "UI" };

        // ============================================================
        // 作るときの道具
        // ============================================================
        // 登録されているコンポーネントなら全部の初期値を書き、overrides で上書きする
        ComponentData MakeComponent(const char* type, const json& overrides = json::object()) {
            ComponentData cd;
            cd.type = type;
            if (auto comp = ComponentRegistry::Get().Create(type)) {
                JsonWriteVisitor writer;
                comp->Reflect(writer);
                cd.params = writer.Result();
            }
            for (auto it = overrides.begin(); it != overrides.end(); ++it) cd.params[it.key()] = it.value();
            return cd;
        }

        json Vec(float x, float y, float z) { return json::array({ x, y, z }); }
        json Col(float r, float g, float b, float a = 1.0f) { return json::array({ r, g, b, a }); }

        struct Builder {
            SceneData& data;
            bool twoD;

            SceneObjectData* Find(uint32_t id) { return data.Find(id); }

            uint32_t Primitive(const char* name, const char* shape, float r, float g, float b, const Vector3& position,
                const Vector3& scale, uint32_t parent = 0) {
                PrimitiveMesh::Spec spec = PrimitiveMesh::MakeDefault(shape);
                spec.material.color[0] = r;
                spec.material.color[1] = g;
                spec.material.color[2] = b;
                spec.material.color[3] = 1.0f;
                const uint32_t id = data.AddNamed(name, PrimitiveMesh::ToPath(spec), position, parent);
                if (SceneObjectData* o = Find(id)) o->scale = scale;
                return id;
            }

            uint32_t Empty(const char* name, const Vector3& position, uint32_t parent = 0) {
                return data.AddNamed(name, "", position, parent);
            }

            void Add(uint32_t id, const char* type, const json& overrides = json::object()) {
                if (SceneObjectData* o = Find(id)) o->components.push_back(MakeComponent(type, overrides));
            }

            void Box(uint32_t id, bool trigger, const Vector3& size = Vector3(1.0f, 1.0f, 1.0f)) {
                SceneObjectData* o = Find(id);
                if (!o) return;
                ColliderData c;
                c.type = "AABB";
                c.size = size;
                c.isTrigger = trigger;
                o->colliders.push_back(c);
            }

            void Sphere(uint32_t id, bool trigger, float radius = 0.5f) {
                SceneObjectData* o = Find(id);
                if (!o) return;
                ColliderData c;
                c.type = "Sphere";
                c.radius = radius;
                c.isTrigger = trigger;
                o->colliders.push_back(c);
            }

            void Tag(uint32_t id, const char* tag) { if (SceneObjectData* o = Find(id)) o->tag = tag; }
            void Active(uint32_t id, bool active) { if (SceneObjectData* o = Find(id)) o->active = active; }
            void Rotate(uint32_t id, const Vector3& r) { if (SceneObjectData* o = Find(id)) o->SetEulerDegrees(r); }

            json Rigidbody() const { return json{ { "gravity", 20.0f }, { "groundFriction", 0.0f } }; }

            // 弾 (非表示)。target を狙う
            uint32_t Bullet(const char* name, const Vector3& position, float r, float g, float b, const char* targetTag) {
                const uint32_t id = Primitive(name, "Sphere", r, g, b, position, Vector3(0.35f, 0.35f, 0.35f));
                Sphere(id, true, 0.5f);
                Add(id, "Projectile", json{ { "targetTag", targetTag }, { "speed", 14.0f } });
                Active(id, false);
                return id;
            }

            uint32_t FindByTag(const char* tag) {
                for (const auto& o : data.objects) if (o.tag == tag) return o.id;
                return 0;
            }

            uint32_t FindWithComponent(const char* type) {
                for (const auto& o : data.objects) {
                    for (const auto& c : o.components) if (c.type == type) return o.id;
                }
                return 0;
            }

            // ---- キャラクター ----
            uint32_t Player(const Vector3& p) {
                const uint32_t id = Primitive("Player", "Box", 0.25f, 0.55f, 1.0f, p + Vector3(0.0f, 0.5f, 0.0f), Vector3(0.8f, 1.0f, 0.8f));
                Tag(id, "Player");
                Box(id, false);
                Add(id, "Rigidbody", Rigidbody());
                if (twoD) Add(id, "PlayerMove2D", json{ { "faceMode", "None" } });
                else Add(id, "PlayerMove3D");
                Add(id, "Health", json{ { "maxHp", 5 }, { "gaugeName", "Player HP" }, { "deathEvent", "Game.Over" }, { "destroyOnDeath", false } });
                const uint32_t bullet = Bullet("PlayerBullet", p + Vector3(0.0f, 0.5f, 0.0f), 1.0f, 0.9f, 0.3f, "Enemy");
                Add(id, "Shooter", json{ { "bullet", bullet }, { "offset", Vec(0.0f, 0.1f, 0.0f) } });
                return id;
            }

            uint32_t Enemy(const Vector3& p, const char* name = "Enemy") {
                const uint32_t id = Primitive(name, "Box", 1.0f, 0.3f, 0.25f, p + Vector3(0.0f, 0.5f, 0.0f), Vector3(0.9f, 0.9f, 0.9f));
                Tag(id, "Enemy");
                Box(id, false);
                Add(id, "Rigidbody", Rigidbody());
                Add(id, "EnemyChase", json{ { "plane", twoD ? "XY" : "XZ" } });
                Add(id, "Health", json{ { "maxHp", 3 }, { "scoreValue", 100 } });
                Add(id, "DamageOnTouch", json{ { "targetTag", "Player" } });
                return id;
            }

            uint32_t Turret(const Vector3& p) {
                const uint32_t id = Primitive("Turret", "Cylinder", 0.85f, 0.25f, 0.6f, p + Vector3(0.0f, 0.6f, 0.0f), Vector3(1.0f, 1.2f, 1.0f));
                Tag(id, "Enemy");
                Box(id, false);
                Add(id, "Health", json{ { "maxHp", 5 }, { "scoreValue", 300 } });
                const uint32_t bullet = Bullet("EnemyBullet", p + Vector3(0.0f, 0.6f, 0.0f), 1.0f, 0.35f, 0.9f, "Player");
                Add(id, "Shooter", json{ { "bullet", bullet }, { "autoFire", true }, { "interval", 1.2f }, { "bulletSpeed", 7.0f },
                    { "offset", Vec(0.0f, 0.2f, 0.0f) } });
                return id;
            }

            uint32_t Spawner(const Vector3& p) {
                const uint32_t id = Empty("EnemySpawner", p + Vector3(0.0f, 0.5f, 0.0f));
                const uint32_t prefab = Enemy(p, "Enemy (Spawn)");
                Active(prefab, false);
                Add(id, "Spawner", json{ { "prefab", prefab }, { "maxAlive", 5 }, { "totalCount", 10 }, { "clearedEvent", "Game.Clear" },
                    { "area", twoD ? Vec(8.0f, 0.0f, 0.0f) : Vec(8.0f, 0.0f, 8.0f) } });
                return id;
            }

            // ---- アイテム・ゴール ----
            uint32_t Coin(const Vector3& p) {
                const uint32_t id = Primitive("Coin", "Box", 1.0f, 0.82f, 0.15f, p + Vector3(0.0f, 0.8f, 0.0f), Vector3(0.6f, 0.6f, 0.12f));
                Box(id, true, Vector3(1.5f, 1.5f, 6.0f));
                Add(id, "ItemPickup", json{ { "score", 10 } });
                Add(id, "Floating", json{ { "height", 0.15f } });
                return id;
            }

            uint32_t HealItem(const Vector3& p) {
                const uint32_t id = Primitive("HealItem", "Sphere", 0.3f, 1.0f, 0.45f, p + Vector3(0.0f, 0.8f, 0.0f), Vector3(0.6f, 0.6f, 0.6f));
                Sphere(id, true, 0.7f);
                Add(id, "ItemPickup", json{ { "score", 0 }, { "heal", 1 }, { "spinSpeed", 0.0f } });
                Add(id, "Floating", json{ { "height", 0.15f } });
                return id;
            }

            uint32_t Goal(const Vector3& p) {
                const uint32_t id = Primitive("Goal", "Box", 0.35f, 1.0f, 0.5f, p + Vector3(0.0f, 1.0f, 0.0f), Vector3(1.0f, 2.0f, 1.0f));
                Box(id, true);
                Add(id, "Goal");
                Add(id, "Rotator", json{ { "degreesPerSecond", Vec(0.0f, 45.0f, 0.0f) } });
                return id;
            }

            // ---- ステージ ----
            uint32_t Ground(const Vector3& p) {
                const Vector3 scale = twoD ? Vector3(30.0f, 1.0f, 3.0f) : Vector3(20.0f, 1.0f, 20.0f);
                const uint32_t id = Primitive("Ground", "Box", 0.55f, 0.6f, 0.55f, p - Vector3(0.0f, 0.5f, 0.0f), scale);
                Box(id, false);
                return id;
            }

            uint32_t Block(const Vector3& p) {
                const uint32_t id = Primitive("Block", "Box", 0.75f, 0.55f, 0.35f, p + Vector3(0.0f, 0.5f, 0.0f), Vector3(1.0f, 1.0f, 1.0f));
                Box(id, false);
                return id;
            }

            uint32_t MovingPlatform(const Vector3& p) {
                const Vector3 scale = twoD ? Vector3(3.0f, 0.4f, 2.0f) : Vector3(3.0f, 0.4f, 3.0f);
                const uint32_t id = Primitive("MovingPlatform", "Box", 0.4f, 0.7f, 0.9f, p + Vector3(0.0f, 1.0f, 0.0f), scale);
                Box(id, false);
                Add(id, "Patrol", json{ { "offset", Vec(4.0f, 0.0f, 0.0f) } });
                return id;
            }

            uint32_t Spikes(const Vector3& p) {
                const uint32_t id = Primitive("Spikes", "Cone", 0.8f, 0.8f, 0.85f, p + Vector3(0.0f, 0.4f, 0.0f), Vector3(0.8f, 0.8f, 0.8f));
                Box(id, true);
                Add(id, "DamageOnTouch", json{ { "targetTag", "Player" } });
                return id;
            }

            uint32_t FallZone(const Vector3& p) {
                const uint32_t id = Empty("FallZone", p);
                Add(id, "KillZone", json{ { "targetTag", "Player" }, { "useBelowY", true }, { "belowY", -10.0f } });
                return id;
            }

            // ---- 仕組み ----
            uint32_t Camera(const Vector3& p) {
                int nextIndex = 0;
                for (auto& o : data.objects) {
                    for (auto& c : o.components) {
                        if (c.type != "CameraComponent") continue;
                        nextIndex = (std::max)(nextIndex, c.params.value("cameraIndex", 0) + 1);
                        c.params["isStarting"] = false;     // 新しいカメラを最初のカメラにする
                    }
                }
                const Vector3 offset = twoD ? Vector3(0.0f, 2.0f, -14.0f) : Vector3(0.0f, 6.0f, -8.0f);
                const uint32_t id = Empty("GameCamera", p + offset);
                if (!twoD) Rotate(id, Vector3(30.0f, 0.0f, 0.0f));
                Add(id, "CameraComponent", json{ { "cameraIndex", nextIndex }, { "isStarting", true } });
                Add(id, "FollowCamera", json{ { "target", FindByTag("Player") }, { "offset", Vec(offset.x, offset.y, offset.z) },
                    { "lookAtTarget", !twoD } });
                return id;
            }

            // ---- UI ----
            uint32_t Text(uint32_t canvas, const char* name, const char* text, const Vector3& position, float size,
                const json& color, const char* value = nullptr) {
                const uint32_t id = Empty(name, position, canvas);
                json overrides{ { "text", text }, { "fontSize", size }, { "color", color }, { "bold", true }, { "outline", 3.0f } };
                if (value) overrides["data1"] = value;
                Add(id, "UIText", overrides);
                return id;
            }

            uint32_t GameRules(uint32_t canvas) {
                const float cx = UIPlatform::kReferenceWidth * 0.5f, cy = UIPlatform::kReferenceHeight * 0.5f;
                const uint32_t over = Text(canvas, "GameOverText", "GAME OVER", Vector3(cx, cy, 0.0f), 96.0f, Col(1.0f, 0.3f, 0.3f));
                const uint32_t clear = Text(canvas, "ClearText", "CLEAR!", Vector3(cx, cy, 0.0f), 110.0f, Col(1.0f, 0.9f, 0.3f));
                Active(over, false);
                Active(clear, false);
                const uint32_t id = Empty("GameRules", Vector3(0.0f, 0.0f, 0.0f));
                Add(id, "GameRules", json{ { "gameOverUI", over }, { "clearUI", clear } });
                Add(id, "ScoreManager");
                return id;
            }

            uint32_t HPBar(uint32_t canvas) {
                const uint32_t frame = Empty("HPBar", Vector3(200.0f, 44.0f, 0.0f), canvas);
                Add(frame, "UIImage", json{ { "width", 308.0f }, { "height", 30.0f }, { "color", Col(0.08f, 0.08f, 0.1f, 0.85f) } });
                const uint32_t fill = Empty("HPFill", Vector3(0.0f, 0.0f, 0.0f), frame);
                Add(fill, "UIImage", json{ { "width", 300.0f }, { "height", 22.0f }, { "color", Col(0.3f, 0.95f, 0.45f) } });
                Add(fill, "UIGauge", json{ { "max", "Player HP" }, { "data", "Player HP" }, { "smoothSpeed", 1.5f } });
                Text(canvas, "HPLabel", "HP", Vector3(28.0f, 44.0f, 0.0f), 26.0f, Col(1.0f, 1.0f, 1.0f));
                return frame;
            }

            uint32_t Title(uint32_t canvas) {
                const float cx = UIPlatform::kReferenceWidth * 0.5f;
                const uint32_t title = Text(canvas, "TitleText", "MY GAME", Vector3(cx, 260.0f, 0.0f), 110.0f, Col(1.0f, 1.0f, 1.0f));
                const uint32_t press = Text(canvas, "PressStart", "PRESS START", Vector3(cx, 480.0f, 0.0f), 44.0f, Col(1.0f, 0.9f, 0.4f));
                Add(title, "PressToStart", json{ { "blinkTarget", press } });
                return title;
            }
        };

        // ray と「置く面」(3D は y = 0、2D は z = 0) が交わる所
        Vector3 DropPoint(const Vector3& o, const Vector3& d, bool twoD) {
            if (twoD) {
                if (std::fabs(d.z) > 1e-5f) {
                    const float t = -o.z / d.z;
                    if (t > 0.0f) return o + d * t;
                }
            } else if (std::fabs(d.y) > 1e-5f) {
                const float t = -o.y / d.y;
                if (t > 0.0f) return o + d * t;
            }
            return o + d * 10.0f;
        }

        // 整数に揃えると並べやすい (0.5 刻み)
        Vector3 Snap(const Vector3& p, bool twoD) {
            auto s = [](float v) { return std::round(v * 2.0f) * 0.5f; };
            return Vector3(s(p.x), twoD ? s(p.y) : 0.0f, twoD ? 0.0f : s(p.z));
        }

    } // namespace

    uint32_t ObjectPaletteWindow::Spawn(const std::string& presetId, const Vector3& rayOrigin, const Vector3& rayDirection, bool hasRay) {
        SceneEditor* editor = SceneEditor::GetInstance();
        SceneData* data = editor->GetData();
        if (!data || editor->IsPlaying()) return 0;
        const Vector3 p = hasRay ? Snap(DropPoint(rayOrigin, rayDirection, twoD_), twoD_) : Vector3(0.0f, 0.0f, 0.0f);
        Builder b{ *data, twoD_ };

        uint32_t id = 0;
        const std::string& k = presetId;
        if (k == "Player") id = b.Player(p);
        else if (k == "Enemy") id = b.Enemy(p);
        else if (k == "Turret") id = b.Turret(p);
        else if (k == "Spawner") id = b.Spawner(p);
        else if (k == "Coin") id = b.Coin(p);
        else if (k == "HealItem") id = b.HealItem(p);
        else if (k == "Goal") id = b.Goal(p);
        else if (k == "Ground") id = b.Ground(p);
        else if (k == "Block") id = b.Block(p);
        else if (k == "MovingPlatform") id = b.MovingPlatform(p);
        else if (k == "Spikes") id = b.Spikes(p);
        else if (k == "FallZone") id = b.FallZone(p);
        else if (k == "Camera") id = b.Camera(p);
        else {
            // UI は UICanvas の下に置く
            const uint32_t canvas = editor->EnsureCanvas();
            if (canvas == 0) return 0;
            const float cx = UIPlatform::kReferenceWidth * 0.5f;
            if (k == "GameRules") id = b.GameRules(canvas);
            else if (k == "HPBar") id = b.HPBar(canvas);
            else if (k == "ScoreText") id = b.Text(canvas, "ScoreText", "SCORE %d", Vector3(1110.0f, 44.0f, 0.0f), 36.0f, json::array({ 1, 1, 1, 1 }), "Score");
            else if (k == "TimeText") id = b.Text(canvas, "TimeText", "TIME %d", Vector3(cx, 44.0f, 0.0f), 36.0f, json::array({ 1, 1, 1, 1 }), "Time");
            else if (k == "Title") id = b.Title(canvas);
        }
        if (id == 0) return 0;
        data->dirty = true;
        editor->Select(id);
        return id;
    }

    void ObjectPaletteWindow::Draw() {
        if (!ImGui::Begin(GetName(), &isOpen_)) { ImGui::End(); return; }

        SceneEditor* editor = SceneEditor::GetInstance();
        const bool canCreate = editor->GetData() != nullptr && !editor->IsPlaying();

        // ---- 3D / 2D ----
        int mode = twoD_ ? 1 : 0;
        ImGui::RadioButton("3D", &mode, 0);
        ImGui::SameLine();
        ImGui::RadioButton("2D (横スクロール : X-Y 平面)", &mode, 1);
        twoD_ = mode == 1;
        ImGui::TextDisabled("シーンへドラッグ＆ドロップで置く / クリックで原点に置く");
        if (!canCreate) ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "Play 中は置けません");
        if (ScriptEngine::GetInstance()->HasCompileErrors()) {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f), "スクリプトにエラーがあります (Kit の部品が動きません。Console を参照)");
        }
        ImGui::Separator();

        const float cell = 112.0f;
        const ImGuiStyle& style = ImGui::GetStyle();
        for (const char* category : kCategories) {
            if (!ImGui::CollapsingHeader(category, ImGuiTreeNodeFlags_DefaultOpen)) continue;
            const int columns = (std::max)(1, static_cast<int>((ImGui::GetContentRegionAvail().x + style.ItemSpacing.x) / (cell + style.ItemSpacing.x)));
            int column = 0;
            for (const Preset& preset : kPresets) {
                if (std::strcmp(preset.category, category) != 0) continue;
                if (column % columns != 0) ImGui::SameLine();
                ++column;
                ImGui::PushID(preset.id);
                ImGui::BeginDisabled(!canCreate);
                if (ImGui::Button(preset.label, ImVec2(cell, 44.0f))) Spawn(preset.id, Vector3(0.0f, 0.0f, 0.0f), Vector3(0.0f, 0.0f, 0.0f), false);
                ImGui::EndDisabled();
                if (canCreate && ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
                    ImGui::SetDragDropPayload(kPayload, preset.id, std::strlen(preset.id) + 1);
                    ImGui::TextUnformatted(preset.label);
                    ImGui::EndDragDropSource();
                }
                ImGui::SetItemTooltip("%s", preset.description);
                ImGui::PopID();
            }
        }
        ImGui::Separator();
        ImGui::TextWrapped("部品の中身は Assets/Scripts/Kit のスクリプトです。Inspector の「Edit Script」で開いて、読んだり改造したりできます。");
        ImGui::End();
    }

} // namespace EGGEngine

#endif
