#ifdef EGG_EDITOR

#include "SceneEditor.h"
#include "EGGEngine/Editor/ProjectLauncher.h"
#include "EGGEngine/Component/CameraRigComponents.h"
#include "EGGEngine/Component/FractureComponent.h"
#include "externals/imgui/imgui_internal.h"
#include "EGGEngine/Audio/Audio.h"
#include "EGGEngine/Editor/ParticleEditorWindow.h"
#include "EGGEngine/SceneData/SceneObjectManager.h"
#include "EGGEngine/Animation/AnimationClip.h"
#include "EGGEngine/Editor/Windows/GameViewWindow.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Component/UIComponents.h"
#include "EGGEngine/Component/JointComponent.h"
#include "EGGEngine/Component/IKComponent.h"
#include "EGGEngine/Component/LightComponents.h"
#include "EGGEngine/Component/WeatherComponents.h"
#include "EGGEngine/DebugLog/DebugLog.h"
#include "EGGEngine/Component/MaterialComponent.h"
#include "EGGEngine/UI/UIPlatform.h"
#include "EGGEngine/SceneManager/SceneManager.h"
#include "EGGEngine/Editor/SceneSwitcher.h"
#include "EGGEngine/Scripting/ScriptEngine.h"
#include "EGGEngine/Component/BuiltinComponents.h"
#include "EGGEngine/Editor/ObjectPaletteWindow.h"
#include "EGGEngine/Editor/Editor.h"
#include "EGGEngine/Camera/DebugCamera/DebugCamera.h"
#include "EGGEngine/Core/GamePause.h"
#include "EGGEngine/Editor/FileLauncher.h"
#include "EGGEngine/Editor/MaterialGraphWindow.h"
#include "EGGEngine/Editor/InputActionsWindow.h"
#include "EGGEngine/Editor/AnimationClipWindow.h"
#include "EGGEngine/Animation/AnimClip.h"
#include "EGGEngine/Editor/PrimitiveWindow.h"
#include "EGGEngine/Renderer/PBR/Environment.h"
#include "EGGEngine/Editor/Windows/CharacterEditorWindow/EditorImageCache.h"

#include <unordered_map>
#include <algorithm>
#include <cctype>
#include <functional>
#include <map>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

namespace EGGEngine {

    namespace {

        // CameraArea のピンの一覧 (Inspector)。レールのピンを足す・消す・数値で動かす。変えたら true
        bool DrawCameraAreaPinList(SceneEditor* ed, uint32_t objectId, ComponentData& cd) {
            const std::string pattern = cd.params.value("pattern", std::string("Follow"));
            if (pattern == "Fixed" || pattern == "LookAt") {
                ImGui::TextDisabled("Game View の「Camera」の丸をクリックすると、ギズモで動かせます");
                return false;
            }
            if (pattern != "Rail") return false;
            ImGui::SeparatorText("レールのピン (エリアの中心が 0,0,0)");
            std::vector<Vector3> pins = CameraRigMath::ReadPins(cd.params.value("rail", nlohmann::json::array()));
            const int selected = ed->GetCameraAreaPin(objectId);
            bool changed = false;
            int remove = -1;
            for (int i = 0; i < static_cast<int>(pins.size()); ++i) {
                ImGui::PushID(i);
                char label[32];
                std::snprintf(label, sizeof(label), "ピン %d", i);
                if (ImGui::Selectable(label, i == selected, 0, ImVec2(64.0f, 0.0f))) ed->SetCameraAreaPin(objectId, i);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 28.0f);
                if (ImGui::DragFloat3("##pin", &pins[static_cast<size_t>(i)].x, 0.05f)) {
                    changed = true;
                    ed->SetCameraAreaPin(objectId, i);
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("x")) remove = i;
                ImGui::SetItemTooltip("このピンを消す");
                ImGui::PopID();
            }
            if (remove >= 0) {
                pins.erase(pins.begin() + remove);
                changed = true;
                ed->SetCameraAreaPin(objectId, -1);
            }
            if (ImGui::Button("+ ピンを足す")) {
                // 選んでいるピンの次 (無ければ最後) に足す。間なら真ん中、端なら同じ向きに少し先へ
                const int after = (selected >= 0 && selected < static_cast<int>(pins.size())) ? selected : static_cast<int>(pins.size()) - 1;
                Vector3 p{ 0.0f, 3.0f, -5.0f };
                if (after >= 0) {
                    const Vector3& a = pins[static_cast<size_t>(after)];
                    if (after + 1 < static_cast<int>(pins.size())) p = (a + pins[static_cast<size_t>(after) + 1]) * 0.5f;
                    else if (after >= 1) p = a + (a - pins[static_cast<size_t>(after) - 1]);
                    else p = a + Vector3{ 3.0f, 0.0f, 0.0f };
                }
                pins.insert(pins.begin() + (after + 1), p);
                ed->SetCameraAreaPin(objectId, after + 1);
                changed = true;
            }
            ImGui::TextDisabled("Game View の丸をクリック → ギズモで動かす (Ctrl : 0.5 ずつ) / Esc でやめる");
            if (pins.size() < 2) ImGui::TextDisabled("ピンが 2 つ以上でレールになります");
            if (changed) cd.params["rail"] = CameraRigMath::WritePins(pins);
            return changed;
        }

        // Puddle の形の点の一覧 (Inspector)。点を足す・消す・数値で動かす。「地形に合わせる」。変えたら true
        bool DrawPuddlePointList(SceneEditor* ed, uint32_t objectId, ComponentData& cd) {
            ImGui::SeparatorText("形の点 (オブジェクトのローカルの X, Z)");
            std::vector<Vector3> points = PuddleShape::ReadPoints(cd.params.value("points", nlohmann::json::array()));
            const int selected = ed->GetPuddlePoint(objectId);
            bool changed = false;
            int remove = -1;
            for (int i = 0; i < static_cast<int>(points.size()); ++i) {
                ImGui::PushID(i);
                char label[32];
                std::snprintf(label, sizeof(label), "点 %d", i);
                if (ImGui::Selectable(label, i == selected, 0, ImVec2(56.0f, 0.0f))) ed->SetPuddlePoint(objectId, i);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 28.0f);
                float xz[2] = { points[static_cast<size_t>(i)].x, points[static_cast<size_t>(i)].z };
                if (ImGui::DragFloat2("##point", xz, 0.02f)) {
                    points[static_cast<size_t>(i)].x = xz[0];
                    points[static_cast<size_t>(i)].z = xz[1];
                    changed = true;
                    ed->SetPuddlePoint(objectId, i);
                }
                ImGui::SameLine();
                ImGui::BeginDisabled(points.size() <= 3);
                if (ImGui::SmallButton("x")) remove = i;
                ImGui::EndDisabled();
                ImGui::SetItemTooltip("この点を消す (3 つより少なくはできない)");
                ImGui::PopID();
            }
            if (remove >= 0) {
                points.erase(points.begin() + remove);
                changed = true;
                ed->SetPuddlePoint(objectId, -1);
            }
            if (ImGui::Button("+ 点を足す")) {
                // 選んでいる点の次 (無ければ最後の点の次) に、線の上のちょうど間の所へ足す (形は変わらない)
                const int n = static_cast<int>(points.size());
                const int after = (selected >= 0 && selected < n) ? selected : n - 1;
                Vector3 p{ 0.0f, 0.0f, 0.0f };
                if (n >= 3) {
                    const std::vector<Vector3> half = PuddleShape::SampleOutline(points, n * 2);
                    p = half[static_cast<size_t>(after) * 2 + 1];
                } else if (n >= 1) {
                    p = points[static_cast<size_t>(after)] + Vector3{ 0.5f, 0.0f, 0.0f };
                }
                points.insert(points.begin() + (after + 1), p);
                ed->SetPuddlePoint(objectId, after + 1);
                changed = true;
            }
            ImGui::SameLine();
            if (ImGui::Button("円に戻す")) {
                points = { Vector3{ 1.0f, 0.0f, 0.0f }, Vector3{ 0.0f, 0.0f, 1.0f }, Vector3{ -1.0f, 0.0f, 0.0f }, Vector3{ 0.0f, 0.0f, -1.0f } };
                ed->SetPuddlePoint(objectId, -1);
                changed = true;
            }
            ImGui::TextDisabled("Game View の丸をクリック → ギズモで動かす (Ctrl : 0.1 ずつ) / Esc でやめる");
            if (changed) cd.params["points"] = PuddleShape::WritePoints(points);

            ImGui::SeparatorText("地形に合わせる");
            if (ImGui::Button("地形に合わせる", ImVec2(ImGui::GetContentRegionAvail().x, 0.0f))) {
                if (ed->FitPuddleToGround(objectId)) changed = true;
            }
            ImGui::SetItemTooltip("ground の地形の子にして、真下の地形の面まで下ろす (alignToSlope なら坂の向きにも傾ける)。\n"
                "ground が空なら、真下にある一番近いモデルの面に下ろす");
            return changed;
        }

        // Fracture の分割面の一覧 (Inspector)。面を足す・消す・数値で動かす。変えたら true
        //   localCenter : モデルの真ん中 (オブジェクトのローカル)。新しい面・ランダムな面はここを通す
        bool DrawFracturePlaneList(SceneEditor* ed, uint32_t objectId, ComponentData& cd, const Vector3& localCenter) {
            ImGui::SeparatorText("分割面 (オブジェクトのローカル)");
            std::vector<Fracture::Plane> planes = FractureComponent::ReadPlanes(cd.params.value("planes", nlohmann::json::array()));
            const int selected = ed->GetFracturePlane(objectId);
            bool changed = false;
            int remove = -1;
            for (int i = 0; i < static_cast<int>(planes.size()); ++i) {
                Fracture::Plane& p = planes[static_cast<size_t>(i)];
                ImGui::PushID(i);
                char label[32];
                std::snprintf(label, sizeof(label), "面 %d", i);
                if (ImGui::Selectable(label, i == selected, 0, ImVec2(ImGui::GetContentRegionAvail().x - 28.0f, 0.0f))) {
                    ed->SetFracturePlane(objectId, i == selected ? -1 : i);
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("x")) remove = i;
                ImGui::SetItemTooltip("この面を消す");
                ImGui::Indent();
                if (ImGui::DragFloat3("通る点", &p.point.x, 0.02f)) { changed = true; ed->SetFracturePlane(objectId, i); }
                Vector3 n = p.normal;
                if (ImGui::DragFloat3("向き", &n.x, 0.01f, -1.0f, 1.0f)) {
                    if (Vector3::Length(n) > 1e-3f) { p.normal = Vector3::Normalize(n); changed = true; }
                    ed->SetFracturePlane(objectId, i);
                }
                ImGui::Unindent();
                ImGui::PopID();
            }
            if (remove >= 0) {
                planes.erase(planes.begin() + remove);
                changed = true;
                ed->SetFracturePlane(objectId, -1);
            }
            const bool full = static_cast<int>(planes.size()) >= Fracture::kMaxPlanes;
            ImGui::BeginDisabled(full);
            if (ImGui::Button("+ 面を足す")) {
                // 選んでいる面の点を通り、今ある面と違う向き (順に X / Z / Y / 斜め...)
                static const Vector3 kDirs[] = {
                    { 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f },
                    { 1.0f, 0.0f, 1.0f }, { -1.0f, 0.0f, 1.0f }, { 1.0f, 1.0f, 0.0f }, { 0.0f, 1.0f, 1.0f }, { -1.0f, 1.0f, 0.0f } };
                Fracture::Plane p;
                p.point = (selected >= 0 && selected < static_cast<int>(planes.size())) ? planes[static_cast<size_t>(selected)].point : localCenter;
                p.normal = Vector3::Normalize(kDirs[planes.size() % (sizeof(kDirs) / sizeof(kDirs[0]))]);
                planes.push_back(p);
                ed->SetFracturePlane(objectId, static_cast<int>(planes.size()) - 1);
                changed = true;
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("ランダムに 3 枚")) {
                static unsigned int seed = 1234u;
                seed = seed * 1664525u + 1013904223u;
                planes = Fracture::RandomPlanes(3, localCenter, 0.1f, seed);
                ed->SetFracturePlane(objectId, -1);
                changed = true;
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(planes.empty());
            if (ImGui::Button("全部消す")) {
                planes.clear();
                ed->SetFracturePlane(objectId, -1);
                changed = true;
            }
            ImGui::EndDisabled();
            ImGui::TextDisabled("面 %d 枚 → 破片は最大 %d 個 (面は %d 枚まで)", static_cast<int>(planes.size()),
                1 << static_cast<int>(planes.size()), Fracture::kMaxPlanes);
            ImGui::TextDisabled("Game View の丸をクリック → ギズモで動かす・回す (Ctrl : 0.25 / 15 度ずつ) / Esc でやめる");
            if (cd.params.value("previewSpread", 0.0f) <= 0.0f) ImGui::TextDisabled("previewSpread を 0.2 くらいにすると、切れ方をシーンで確かめられます");
            if (planes.empty()) ImGui::TextDisabled("面が無いときは、割れた瞬間に自動で 3 枚 (ばらばらの向き) で切ります");
            if (changed) cd.params["planes"] = FractureComponent::WritePlanes(planes);
            return changed;
        }

        // DirectX(行ベクトル/行優先) と ImGuizmo(列ベクトル/列優先) はメモリ上同じ並びなのでそのまま渡せる
        const float* Ptr(const Matrix4x4& m) {
            static_assert(sizeof(Matrix4x4) == sizeof(float) * 16, "Matrix4x4 must be 16 floats");
            return reinterpret_cast<const float*>(&m);
        }

        // ---- CameraComponent 関連: スターティングカメラはシーン内で常に1つだけ ----
        // keep 以外の CameraComponent の isStarting を false にする
        void EnforceSingleStartingCamera(SceneData& data, const ComponentData* keep) {
            for (auto& o : data.objects) {
                for (auto& c : o.components) {
                    if (c.type == "CameraComponent" && &c != keep) c.params["isStarting"] = false;
                }
            }
        }

        bool HasStartingCamera(const SceneData& data) {
            for (const auto& o : data.objects) {
                for (const auto& c : o.components) {
                    if (c.type == "CameraComponent" && c.params.value("isStarting", false)) return true;
                }
            }
            return false;
        }

        // まだ使われていないカメラ番号(最大 + 1)
        int NextCameraIndex(const SceneData& data) {
            int next = 0;
            for (const auto& o : data.objects) {
                for (const auto& c : o.components) {
                    if (c.type == "CameraComponent") next = (std::max)(next, c.params.value("cameraIndex", 0) + 1);
                }
            }
            return next;
        }

        std::string Lower(std::string s) {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            return s;
        }

        // ---------------- UI 関連 ----------------
        constexpr const char* kPrimitiveDirectory = "EngineResources/Primitives/";

        ComponentData* FindComponentData(SceneObjectData& o, const char* type) {
            for (auto& c : o.components) if (c.type == type) return &c;
            return nullptr;
        }
        bool HasComponentData(const SceneObjectData& o, const char* type) {
            for (const auto& c : o.components) if (c.type == type) return true;
            return false;
        }

        // id のオブジェクトか、その親・その親… のうち、UICanvas を持つ最初のもの(無ければ 0)
        uint32_t FindCanvasOf(const SceneData& data, uint32_t id) {
            for (int guard = 0; guard < 64 && id != 0; ++guard) {
                const SceneObjectData* o = data.Find(id);
                if (!o) return 0;
                if (HasComponentData(*o, "UICanvas")) return o->id;
                id = o->parentId;
            }
            return 0;
        }

        // UI として扱うオブジェクトか(UI のコンポーネントを持つ、または UICanvas の下にある)。
        // UI は 3D のギズモではなく、画面上の枠で編集する
        bool IsUIObject(const SceneData& data, const SceneObjectData& o) {
            if (HasComponentData(o, "UICanvas") || HasComponentData(o, "UIImage") ||
                HasComponentData(o, "UIText") || HasComponentData(o, "UIButton")) return true;
            return FindCanvasOf(data, o.parentId) != 0;
        }

        // ---- UI の描画順 ----
        // UI は「同じ親の兄弟の中で、ヒエラルキーの下にあるほど手前」に描かれる。その並びを入れ替える
        enum class DrawOrder { None, ToBack, Backward, Forward, ToFront };

        void ApplyDrawOrder(SceneData& data, uint32_t id, DrawOrder order) {
            switch (order) {
            case DrawOrder::ToFront:  data.MoveToSiblingEdge(id, true); break;     // 最前面へ = 兄弟の一番下
            case DrawOrder::Forward:  data.MoveAmongSiblings(id, 1); break;        // 前面へ   = 1 つ下
            case DrawOrder::Backward: data.MoveAmongSiblings(id, -1); break;       // 背面へ   = 1 つ上
            case DrawOrder::ToBack:   data.MoveToSiblingEdge(id, false); break;    // 最背面へ = 兄弟の一番上
            default: break;
            }
        }

        // 描画順の 4 つのボタン / メニュー項目。押されたものを返す
        DrawOrder DrawOrderMenuItems() {
            DrawOrder order = DrawOrder::None;
            if (ImGui::MenuItem("最前面へ")) order = DrawOrder::ToFront;
            if (ImGui::MenuItem("前面へ")) order = DrawOrder::Forward;
            if (ImGui::MenuItem("背面へ")) order = DrawOrder::Backward;
            if (ImGui::MenuItem("最背面へ")) order = DrawOrder::ToBack;
            return order;
        }

        // コード側の初期値を持つコンポーネントデータを作り、overrides の項目だけ上書きする
        ComponentData MakeComponentData(const char* type, const nlohmann::json& overrides = nlohmann::json::object()) {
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

        // 親を辿って、親までの回転(ラジアン)と拡大率を求める(UI の 2D 用)
        void ParentUITransform(const SceneData& data, const SceneObjectData& o, float& rotation, Vector2& scale) {
            rotation = 0.0f;
            scale = Vector2{ 1.0f, 1.0f };
            const SceneObjectData* current = data.Find(o.parentId);
            for (int guard = 0; guard < 64 && current; ++guard) {
                rotation += current->GetEulerDegrees().z * kDegToRad;
                scale.x *= current->scale.x;
                scale.y *= current->scale.y;
                current = data.Find(current->parentId);
            }
        }

        // 画面上(右が +X、下が +Y)で時計回りを正として回す。スプライトの回転と同じ向き
        // 行列 (拡大 → 回転 → 移動、行ベクトル規約) を位置・回転 (クォータニオン)・拡大に分けて o に入れる
        //   ImGuizmo の分解 (オイラー角) を通さないので、真上を向いた時などに角度が跳ばない
        void DecomposeTRS(const Matrix4x4& m, SceneObjectData& o) {
            o.translate = Vector3{ m.m[3][0], m.m[3][1], m.m[3][2] };
            Vector3 scale{
                std::sqrt(m.m[0][0] * m.m[0][0] + m.m[0][1] * m.m[0][1] + m.m[0][2] * m.m[0][2]),
                std::sqrt(m.m[1][0] * m.m[1][0] + m.m[1][1] * m.m[1][1] + m.m[1][2] * m.m[1][2]),
                std::sqrt(m.m[2][0] * m.m[2][0] + m.m[2][1] * m.m[2][1] + m.m[2][2] * m.m[2][2]) };
            Matrix4x4 rotation = m;
            // 裏返し (行列式が負 = どれかの拡大率が負) : X の拡大率を負にして、回転は表のままにする
            const float det =
                m.m[0][0] * (m.m[1][1] * m.m[2][2] - m.m[1][2] * m.m[2][1]) -
                m.m[0][1] * (m.m[1][0] * m.m[2][2] - m.m[1][2] * m.m[2][0]) +
                m.m[0][2] * (m.m[1][0] * m.m[2][1] - m.m[1][1] * m.m[2][0]);
            if (det < 0.0f) {
                scale.x = -scale.x;
                for (int j = 0; j < 3; ++j) rotation.m[0][j] = -rotation.m[0][j];
            }
            o.scale = scale;
            o.SetRotation(Quaternion::MakeFromRotationMatrix(rotation));
        }

        Vector2 Rotate2D(const Vector2& v, float radians) {
            const float c = std::cos(radians), s = std::sin(radians);
            return Vector2{ v.x * c - v.y * s, v.x * s + v.y * c };
        }

        float SafeDivide(float value, float divisor) {
            return std::fabs(divisor) > 1e-5f ? value / divisor : 0.0f;
        }

        // Game View 上で UI の部品をドラッグしている状態
        //   mode : 0 = 何もしていない / 1 = 移動中 / 2 = 角を掴んで大きさ変更中 / 3 = 押した直後(動かせば移動、離せば選択)
        struct UIDragState {
            int mode = 0;
            uint32_t id = 0;
            float cornerX = 0.0f, cornerY = 0.0f;     // 掴んでいる角(-1 / +1)
        };
        UIDragState uiDrag;

        // Game View 上で、ボタンのピンからワイヤを引いている状態 / 右クリックしたワイヤ
        struct UIWireState {
            bool dragging = false;
            uint32_t from = 0;          // ワイヤを引き出したボタン
            int pin = -1;               // 引き出したピン(0 = 上 / 1 = 下 / 2 = 左 / 3 = 右)
            uint32_t menuFrom = 0;      // 右クリックしたワイヤ(元 → 先)
            uint32_t menuTo = 0;
        };
        UIWireState uiWire;

        constexpr const char* kNavKeys[4] = { "navUp", "navDown", "navLeft", "navRight" };
        constexpr const char* kNavNames[4] = { "Up", "Down", "Left", "Right" };
        constexpr int kOppositeDirection[4] = { 1, 0, 3, 2 };

        // y = 0 の平面との交点。外れたらカメラ前方 10 の位置
        Vector3 HitGround(const Vector3& o, const Vector3& d) {
            if (std::fabs(d.y) > 1e-5f) {
                float t = -o.y / d.y;
                if (t > 0.0f) return o + d * t;
            }
            return o + d * 10.0f;
        }

        bool RayAABB(const Vector3& o, const Vector3& d, const Vector3& mn, const Vector3& mx, float& outT) {
            const float oo[3] = { o.x, o.y, o.z }, dd[3] = { d.x, d.y, d.z };
            const float lo[3] = { mn.x, mn.y, mn.z }, hi[3] = { mx.x, mx.y, mx.z };
            float tmin = 0.0f, tmax = FLT_MAX;
            for (int i = 0; i < 3; ++i) {
                if (std::fabs(dd[i]) < 1e-8f) {
                    if (oo[i] < lo[i] || oo[i] > hi[i]) return false;
                } else {
                    float inv = 1.0f / dd[i];
                    float t1 = (lo[i] - oo[i]) * inv, t2 = (hi[i] - oo[i]) * inv;
                    if (t1 > t2) std::swap(t1, t2);
                    tmin = (std::max)(tmin, t1);
                    tmax = (std::min)(tmax, t2);
                    if (tmin > tmax) return false;
                }
            }
            outT = tmin;
            return true;
        }

        // Inspector : ModelAnimator の下に出す「Animation Preview」(再生 / 一時停止・コマ送り・時間のスライダー)。
        // 編集中はプレビューの時間、Play 中は実行中のコンポーネントの時間を動かす (どちらもシーンには保存しない)
        void DrawModelAnimatorPreview(SceneObjectManager* manager, uint32_t id) {
            if (!manager) return;
            ImGui::SeparatorText("Animation Preview");
            SceneObjectManager::AnimationPreviewInfo info;
            if (!manager->GetAnimationPreview(id, info)) {
                ImGui::TextDisabled("ボーンとアニメーションの入ったモデル (FBX) がありません");
                return;
            }
            const float frameTime = info.sampleRate > 0.0f ? 1.0f / info.sampleRate : 1.0f / 60.0f;
            const int frame = static_cast<int>(std::floor(info.time / frameTime + 0.5f));
            const int lastFrame = info.frameCount > 0 ? static_cast<int>(info.frameCount) - 1 : 0;

            ImGui::Text("%s%s", info.clip.c_str(), info.runtime ? "  (Play 中)" : "");
            if (ImGui::Button(info.playing ? "Pause" : "Play", ImVec2(60.0f, 0.0f))) {
                manager->SetAnimationPreviewPlaying(id, !info.playing);
            }
            ImGui::SameLine();
            if (ImGui::Button("|<")) manager->SetAnimationPreviewTime(id, 0.0f);
            ImGui::SetItemTooltip("最初へ");
            ImGui::SameLine();
            if (ImGui::Button("<")) manager->SetAnimationPreviewTime(id, (std::max)(frame - 1, 0) * frameTime);
            ImGui::SetItemTooltip("1 フレーム戻す");
            ImGui::SameLine();
            if (ImGui::Button(">")) manager->SetAnimationPreviewTime(id, (std::min)(frame + 1, lastFrame) * frameTime);
            ImGui::SetItemTooltip("1 フレーム進める");
            ImGui::SameLine();
            if (ImGui::Button(">|")) manager->SetAnimationPreviewTime(id, info.duration);
            ImGui::SetItemTooltip("最後へ");

            float time = info.time;
            if (ImGui::SliderFloat("Time", &time, 0.0f, info.duration, "%.3f s")) {
                manager->SetAnimationPreviewTime(id, time);
            }
            int frameValue = frame;
            if (ImGui::SliderInt("Frame", &frameValue, 0, lastFrame)) {
                manager->SetAnimationPreviewTime(id, frameValue * frameTime);
            }
            ImGui::TextDisabled("%.2f s / %u frames / %.0f fps", info.duration, info.frameCount, info.sampleRate);
        }

    } // namespace

    // ============================================================
    // SceneEditor
    // ============================================================
    SceneEditor* SceneEditor::GetInstance() {
        static SceneEditor instance;
        return &instance;
    }

    void SceneEditor::SetScene(SceneData* data, SceneObjectManager* manager, const std::string& savePath) {
        // Stop でシーンを作り直しただけ (同じシーンの続き) なら、元に戻す / やり直すの履歴を残す
        const bool continuing = hasRestoreData_ && restorePath_ == savePath;
        if (!continuing) ResetHistory();
        data_ = data;
        manager_ = manager;
        savePath_ = savePath;
        selected_ = 0;
        screenPreview_.clear();
        // Stop で作り直したシーンなら、作り直す前に編集していたデータ(未保存の変更を含む)に戻す
        if (hasRestoreData_ && data_ && restorePath_ == savePath_) *data_ = restoreData_;
        hasRestoreData_ = false;
        restoreData_ = SceneData{};
        RememberFileTime();
    }

    void SceneEditor::ClearScene() {
        EndAnimPreview();
        if (playing_) Stop(false);
        restartOnStop_ = false;
        data_ = nullptr;
        manager_ = nullptr;
        selected_ = 0;
    }

    void SceneEditor::Save() {
        if (playing_) return;   // Play 中の動いた後のデータを保存しない
        EndAnimPreview();       // プレビュー中のアニメ姿勢ではなく、元のポーズを保存する
        if (data_ && !savePath_.empty()) data_->SaveToFile(savePath_);
        RememberFileTime();     // 自分で保存した物は「外で書き換わった」と思わない
    }

    void SceneEditor::Play() {
        if (!data_ || !manager_ || playing_) return;
        EndAnimPreview();                   // 元のポーズに戻してからスナップショットを取る
        snapshot_ = *data_;                 // 編集中の状態を退避
        manager_->StartPlay(*data_);
        playing_ = true;
        EditorPause::Flag() = paused_;      // Play 前に ⏸ を押していたら、止まった状態で始まる
        EditorPause::StepFrames() = 0;
    }

    void SceneEditor::TogglePause() {
        paused_ = !paused_;
        EditorPause::Flag() = playing_ && paused_;
        EditorPause::StepFrames() = 0;
    }

    void SceneEditor::StepFrame() {
        if (playing_ && paused_) EditorPause::StepFrames() = 1;
    }

    // ============================================================
    // Game View 上部の ▶ ⏸ ⏭ ■ ボタン
    // ============================================================
    void SceneEditor::DrawPlayToolbar() {
        constexpr float kSize = 26.0f;
        constexpr float kGap = 4.0f;
        constexpr int kButtons = 4;
        const bool hasScene = HasScene();

        // ウィンドウの中央にそろえる
        const float total = kSize * kButtons + kGap * (kButtons - 1);
        const float avail = ImGui::GetContentRegionAvail().x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (std::max)(0.0f, (avail - total) * 0.5f));

        enum Icon { kPlay, kPause, kStep, kStop };
        auto iconButton = [&](const char* id, Icon icon, ImU32 activeColor, bool active, bool enabled, const char* tooltip) {
            ImGui::PushID(id);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const bool pressed = ImGui::InvisibleButton("##btn", ImVec2(kSize, kSize));
            const bool hovered = ImGui::IsItemHovered();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImU32 bg = active ? activeColor
                : (hovered && enabled ? IM_COL32(78, 78, 88, 255) : IM_COL32(48, 48, 54, 255));
            dl->AddRectFilled(p, ImVec2(p.x + kSize, p.y + kSize), bg, 4.0f);
            const ImU32 fg = enabled ? IM_COL32(236, 236, 240, 255) : IM_COL32(110, 110, 116, 255);
            // アイコン(フォントに頼らず図形で描く)
            const float l = p.x + 8.0f, r = p.x + kSize - 8.0f, t = p.y + 7.0f, b = p.y + kSize - 7.0f;
            const float cy = (t + b) * 0.5f;
            switch (icon) {
            case kPlay:
                dl->AddTriangleFilled(ImVec2(l + 1.0f, t), ImVec2(l + 1.0f, b), ImVec2(r + 1.0f, cy), fg);
                break;
            case kPause:
                dl->AddRectFilled(ImVec2(l + 1.0f, t), ImVec2(l + 4.5f, b), fg);
                dl->AddRectFilled(ImVec2(r - 4.5f, t), ImVec2(r - 1.0f, b), fg);
                break;
            case kStep:
                dl->AddTriangleFilled(ImVec2(l, t), ImVec2(l, b), ImVec2(r - 3.5f, cy), fg);
                dl->AddRectFilled(ImVec2(r - 3.0f, t), ImVec2(r, b), fg);
                break;
            case kStop:
                dl->AddRectFilled(ImVec2(l + 0.5f, t + 0.5f), ImVec2(r - 0.5f, b - 0.5f), fg);
                break;
            }
            if (hovered && tooltip) ImGui::SetTooltip("%s", tooltip);
            ImGui::PopID();
            return pressed && enabled;
        };

        const ImU32 kPlayColor = IM_COL32(52, 110, 205, 255);
        const ImU32 kPauseColor = IM_COL32(205, 135, 40, 255);
        if (iconButton("play", kPlay, kPlayColor, playing_, hasScene,
                playing_ ? "Play 中 (もう一度押すと停止)" : "Play (ゲームを動かす)")) {
            if (playing_) Stop(); else Play();
        }
        ImGui::SameLine(0.0f, kGap);
        if (iconButton("pause", kPause, kPauseColor, paused_, hasScene,
                paused_ ? "一時停止中 (押すと再開)" : "一時停止")) {
            TogglePause();
        }
        ImGui::SameLine(0.0f, kGap);
        if (iconButton("step", kStep, kPauseColor, false, hasScene && playing_ && paused_,
                "1コマ進める (一時停止中だけ)")) {
            StepFrame();
        }
        ImGui::SameLine(0.0f, kGap);
        if (iconButton("stop", kStop, kPlayColor, false, hasScene && playing_, "停止 (編集に戻る)")) {
            Stop();
        }

        // 右端 : UI の表示 / 非表示 (3D のオブジェクトを触るときに UI が邪魔なら隠す)
        {
            const bool visible = SceneObjectManager::IsUIVisible();
            const char* label = visible ? "UI: 表示" : "UI: 非表示";
            const float width = ImGui::CalcTextSize("UI: 非表示").x + ImGui::GetStyle().FramePadding.x * 2.0f;
            ImGui::SameLine();
            ImGui::SetCursorPosX((std::max)(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - width));
            if (!visible) ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(150, 90, 30, 255));
            if (ImGui::Button(label, ImVec2(width, kSize))) SceneObjectManager::SetUIVisible(!visible);
            if (!visible) ImGui::PopStyleColor();
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("UI の表示を切り替える (Ctrl + U)\n非表示の間は Game View で UI を選択・移動しないので、後ろの 3D のオブジェクトを触れる\n(ゲームには関係ない)");
        }
        // ショートカット : Ctrl + U
        if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_U, false) && !ImGui::GetIO().WantTextInput) {
            SceneObjectManager::SetUIVisible(!SceneObjectManager::IsUIVisible());
        }
    }

    void SceneEditor::Stop(bool restartScene) {
        // 一時停止も解除する(次の Play は動いた状態で始まる)
        paused_ = false;
        EditorPause::Flag() = false;
        EditorPause::StepFrames() = 0;
        if (!playing_) return;
        if (manager_) manager_->StopPlay();
        // ■ で止めたとき (restartScene) は、シーンを切り替えても続ける音も止める
        if (restartScene) Audio::GetInstance()->StopAllSounds();
        if (data_) *data_ = snapshot_;      // Play 中の変更(移動・追加・削除)を全部戻す
        playing_ = false;

        // コードで動かすシーン: シーンごと作り直して、Player などをコードの初期状態に戻す
        if (restartScene && restartOnStop_ && data_) {
            restoreData_ = *data_;
            restorePath_ = savePath_;
            hasRestoreData_ = true;
            SceneSwitcher::GetInstance()->ReloadCurrent();
        }
    }

    // ============================================================
    // 元に戻す / やり直す・コピー / 貼り付け
    // ============================================================
    namespace {
        // ショートカットを受け付けるウィンドウ (シーンを編集するウィンドウ。何も選んでいないときも)
        //   マテリアルグラフ・アニメーションなど、自分の中身を持つウィンドウでは、シーンを戻さない
        bool SceneShortcutWindowFocused() {
            ImGuiContext* context = ImGui::GetCurrentContext();
            if (!context || !context->NavWindow) return true;
            const ImGuiWindow* window = context->NavWindow->RootWindow ? context->NavWindow->RootWindow : context->NavWindow;
            const std::string name(window->Name, std::strcspn(window->Name, "#"));
            return name.empty() || name == "Game View" || name == "Hierarchy" || name == "Inspector" || name == "Game Objects"
                || name == "Particles" || name == "Transform Animation";      // パーティクル・アニメーションの値はシーンの中にある
        }
    }

    void SceneEditor::ResetHistory() {
        undo_.clear();
        redo_.clear();
        historyCurrent_ = HistoryState{};
        historyNeedsBaseline_ = true;
        historyPending_ = false;
    }

    void SceneEditor::ApplyHistory(const HistoryState& state) {
        EndAnimPreview();
        *data_ = state.data;
        data_->dirty = true;            // ファイルとは違うかもしれないので、保存していない扱いにする
        if (!data_->Find(selected_)) selected_ = 0;
    }

    void SceneEditor::UpdateEditHistory() {
        ImGuiIO& io = ImGui::GetIO();

        // ---- 変化を覚える : 操作 (キー・マウスのボタンを離した) があって、落ち着いたときに、前と比べる ----
        if (data_ && !playing_) {
            for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_NamedKey_END && !historyPending_; ++key) {
                if (ImGui::IsKeyReleased(static_cast<ImGuiKey>(key))) historyPending_ = true;
            }
            const bool busy = ImGui::IsAnyItemActive() || ImGuizmo::IsUsing() || previewId_ != 0 ||
                ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::IsMouseDown(ImGuiMouseButton_Middle);
            if (!busy && (historyPending_ || historyNeedsBaseline_)) {
                std::string json = data_->ToJson().dump();
                if (historyNeedsBaseline_) {
                    historyCurrent_ = HistoryState{ *data_, std::move(json) };
                    historyNeedsBaseline_ = false;
                } else if (json != historyCurrent_.json) {
                    undo_.push_back(std::move(historyCurrent_));
                    if (undo_.size() > kMaxHistory) undo_.pop_front();
                    redo_.clear();
                    historyCurrent_ = HistoryState{ *data_, std::move(json) };
                }
                historyPending_ = false;
            }
        }

        // ---- ショートカット (文字を打っている間は、文字の欄の Ctrl+Z などを優先する) ----
        if (!io.KeyCtrl || io.WantTextInput || !SceneShortcutWindowFocused()) return;
        if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) return;
        if (ImGui::IsKeyPressed(ImGuiKey_Z, true)) {
            if (io.KeyShift) Redo(); else Undo();
        } else if (ImGui::IsKeyPressed(ImGuiKey_Y, true)) {
            Redo();
        } else if (ImGui::IsKeyPressed(ImGuiKey_C, false)) {
            CopySelected();
        } else if (ImGui::IsKeyPressed(ImGuiKey_V, false)) {
            Paste();
        }
    }

    bool SceneEditor::Undo() {
        if (playing_ || !data_ || historyNeedsBaseline_) return false;
        // まだ覚えていない変化があれば、先に覚える (それを戻す)
        std::string json = data_->ToJson().dump();
        if (json != historyCurrent_.json) {
            undo_.push_back(std::move(historyCurrent_));
            if (undo_.size() > kMaxHistory) undo_.pop_front();
            redo_.clear();
            historyCurrent_ = HistoryState{ *data_, std::move(json) };
        }
        if (undo_.empty()) return false;
        redo_.push_back(std::move(historyCurrent_));
        historyCurrent_ = std::move(undo_.back());
        undo_.pop_back();
        ApplyHistory(historyCurrent_);
        historyPending_ = false;
        return true;
    }

    bool SceneEditor::Redo() {
        if (playing_ || !data_ || redo_.empty()) return false;
        // 戻した後に何か変えていたら、やり直しはできない (その変化を覚えて、やり直しを捨てる)
        std::string json = data_->ToJson().dump();
        if (json != historyCurrent_.json) {
            undo_.push_back(std::move(historyCurrent_));
            if (undo_.size() > kMaxHistory) undo_.pop_front();
            redo_.clear();
            historyCurrent_ = HistoryState{ *data_, std::move(json) };
            return false;
        }
        undo_.push_back(std::move(historyCurrent_));
        historyCurrent_ = std::move(redo_.back());
        redo_.pop_back();
        ApplyHistory(historyCurrent_);
        historyPending_ = false;
        return true;
    }

    void SceneEditor::CopySelected() {
        if (!data_ || selected_ == 0) return;
        std::vector<SceneObjectData> tree = data_->CopyTree(selected_);
        if (tree.empty()) return;
        clipboard_ = std::move(tree);
        clipboardScene_ = savePath_;
    }

    void SceneEditor::Paste() {
        if (!CanPaste()) return;
        EndAnimPreview();
        // 同じシーンなら、コピーした物と同じ親の下に出す (違うシーンでは、親の id が別の物を指すので親なし)
        const uint32_t parentId = clipboardScene_ == savePath_ ? clipboard_.front().parentId : 0;
        const std::vector<uint32_t> created = data_->PasteTree(clipboard_, parentId);
        if (!created.empty()) selected_ = created.front();
    }

    void SceneEditor::DeleteSelected() {
        if (!data_ || selected_ == 0) return;
        data_->Remove(selected_);
        selected_ = 0;
    }

    void SceneEditor::DuplicateSelected() {
        if (!data_ || selected_ == 0) return;
        uint32_t id = data_->Duplicate(selected_);
        if (id != 0) {
            // 少しずらす(UI はピクセル単位なので大きめに)
            if (auto* o = data_->Find(id)) {
                if (IsUIObject(*data_, *o)) { o->translate.x += 20.0f; o->translate.y += 20.0f; }
                else o->translate.x += 1.0f;
            }
            selected_ = id;
        }
    }

    // ============================================================
    // オブジェクトの追加
    // ============================================================
    uint32_t SceneEditor::AddCanvas() {
        if (!data_) return 0;
        const uint32_t id = data_->AddNamed("UI", "", Vector3{ 0.0f, 0.0f, 0.0f });
        if (SceneObjectData* o = data_->Find(id)) o->components.push_back(MakeComponentData("UICanvas"));
        selected_ = id;
        return id;
    }

    uint32_t SceneEditor::EnsureCanvas() {
        if (!data_) return 0;
        if (const uint32_t canvas = FindCanvasOf(*data_, selected_)) return canvas;
        for (const auto& o : data_->objects) {
            if (HasComponentData(o, "UICanvas")) return o.id;
        }
        const uint32_t before = selected_;
        const uint32_t canvas = AddCanvas();
        selected_ = before;
        return canvas;
    }

    uint32_t SceneEditor::AddUIElement(const std::string& kind, uint32_t parentId) {
        if (!data_) return 0;
        if (parentId == 0 || !data_->Find(parentId)) {
            // 選択中の物が UI ならその子に、そうでなければ UI(UICanvas)の直下に置く
            const SceneObjectData* selected = data_->Find(selected_);
            parentId = (selected && IsUIObject(*data_, *selected)) ? selected->id : EnsureCanvas();
        }
        const SceneObjectData* parent = data_->Find(parentId);
        if (!parent) return 0;

        // 親が「画面全体」(UICanvas だけのオブジェクト)なら画面の中央、部品ならその中心に置く
        Vector3 local{ 0.0f, 0.0f, 0.0f };
        if (HasComponentData(*parent, "UICanvas") && !HasComponentData(*parent, "UIImage")) {
            const Vector3 center{ UIPlatform::kReferenceWidth * 0.5f, UIPlatform::kReferenceHeight * 0.5f, 0.0f };
            local = Matrix4x4::Transform(center, Matrix4x4::Inverse(ComputeWorldMatrix(*data_, *parent)));
            local.z = 0.0f;
        }

        const uint32_t id = data_->AddNamed(kind, "", local, parentId);
        if (kind == "Text") {
            data_->Find(id)->components.push_back(MakeComponentData("UIText"));
        } else if (kind == "Button") {
            data_->Find(id)->components.push_back(MakeComponentData("UIImage", nlohmann::json{
                { "width", 220.0f }, { "height", 64.0f },
                { "color", nlohmann::json::array({ 0.2f, 0.45f, 0.9f, 1.0f }) } }));
            data_->Find(id)->components.push_back(MakeComponentData("UIButton"));
            // ボタンの文字は子として置く(ボタンと一緒に動き、一緒に大きくなる)
            const uint32_t label = data_->AddNamed("Text", "", Vector3{ 0.0f, 0.0f, 0.0f }, id);
            data_->Find(label)->components.push_back(MakeComponentData("UIText", nlohmann::json{
                { "text", "Button" }, { "fontSize", 28.0f } }));
        } else if (kind == "Gauge") {
            // ゲージ: 中身(UIImage + UIGauge)。max / data はコードで登録した名前を Inspector で選ぶ
            data_->Find(id)->components.push_back(MakeComponentData("UIImage", nlohmann::json{
                { "width", 300.0f }, { "height", 28.0f },
                { "color", nlohmann::json::array({ 0.9f, 0.25f, 0.25f, 1.0f }) } }));
            data_->Find(id)->components.push_back(MakeComponentData("UIGauge"));
        } else {
            data_->Find(id)->components.push_back(MakeComponentData("UIImage", nlohmann::json{
                { "width", 100.0f }, { "height", 100.0f } }));
        }
        selected_ = id;
        return id;
    }

    // ============================================================
    // 画面(UIScreen)
    // ============================================================
    uint32_t SceneEditor::AddScreen(bool pauseMenu) {
        if (!data_) return 0;
        const uint32_t canvas = EnsureCanvas();
        const SceneObjectData* canvasData = data_->Find(canvas);
        if (!canvasData) return 0;
        // 画面の中央に置く
        const Vector3 center{ UIPlatform::kReferenceWidth * 0.5f, UIPlatform::kReferenceHeight * 0.5f, 0.0f };
        Vector3 local = Matrix4x4::Transform(center, Matrix4x4::Inverse(ComputeWorldMatrix(*data_, *canvasData)));
        local.z = 0.0f;

        const uint32_t root = data_->AddNamed(pauseMenu ? "PauseMenu" : "Screen", "", local, canvas);
        nlohmann::json screenParams = pauseMenu
            ? nlohmann::json{ { "mode", "Pause" }, { "toggleKey", "ESCAPE" }, { "toggleWithStart", true },
                              { "focusButtons", true }, { "backdrop", nlohmann::json::array({ 0.0f, 0.0f, 0.0f, 0.55f }) } }
            : nlohmann::json{ { "mode", "Overlay" }, { "focusButtons", true },
                              { "backdrop", nlohmann::json::array({ 0.0f, 0.0f, 0.0f, 0.35f }) } };
        data_->Find(root)->components.push_back(MakeComponentData("UIScreen", screenParams));

        // パネル(背景の板)
        const uint32_t panel = data_->AddNamed("Panel", "", Vector3{ 0.0f, 0.0f, 0.0f }, root);
        data_->Find(panel)->components.push_back(MakeComponentData("UIImage", nlohmann::json{
            { "width", 460.0f }, { "height", pauseMenu ? 420.0f : 300.0f },
            { "color", nlohmann::json::array({ 0.10f, 0.10f, 0.14f, 0.92f }) } }));

        // 見出し
        const uint32_t title = data_->AddNamed("Title", "", Vector3{ 0.0f, pauseMenu ? -140.0f : -90.0f, 0.0f }, panel);
        data_->Find(title)->components.push_back(MakeComponentData("UIText", nlohmann::json{
            { "text", pauseMenu ? "PAUSE" : "Screen" }, { "fontSize", 56.0f }, { "bold", true } }));

        // ボタン(押したときの動作 + 文字)
        auto addButton = [&](const char* name, const char* label, float y, nlohmann::json buttonParams) {
            const uint32_t id = data_->AddNamed(name, "", Vector3{ 0.0f, y, 0.0f }, panel);
            data_->Find(id)->components.push_back(MakeComponentData("UIImage", nlohmann::json{
                { "width", 300.0f }, { "height", 64.0f },
                { "color", nlohmann::json::array({ 0.2f, 0.45f, 0.9f, 1.0f }) } }));
            data_->Find(id)->components.push_back(MakeComponentData("UIButton", buttonParams));
            const uint32_t text = data_->AddNamed("Text", "", Vector3{ 0.0f, 0.0f, 0.0f }, id);
            data_->Find(text)->components.push_back(MakeComponentData("UIText", nlohmann::json{
                { "text", label }, { "fontSize", 28.0f } }));
        };
        if (pauseMenu) {
            addButton("ResumeButton", "再開", -30.0f, { { "onClick", "CloseScreen" }, { "selectedOnStart", true } });
            addButton("RetryButton", "やり直す", 50.0f, { { "onClick", "Restart" } });
            addButton("TitleButton", "タイトルへ", 130.0f, { { "onClick", "ChangeScene" }, { "scene", "Title" } });
        } else {
            addButton("CloseButton", "閉じる", 60.0f, { { "onClick", "CloseScreen" }, { "selectedOnStart", true } });
        }

        SoloScreen(root);   // 作った画面だけを表示して、すぐ編集できるようにする
        selected_ = root;
        return root;
    }

    bool SceneEditor::IsScreenPreviewed(uint32_t id) const {
        return std::find(screenPreview_.begin(), screenPreview_.end(), id) != screenPreview_.end();
    }

    void SceneEditor::SetScreenPreview(uint32_t id, bool show) {
        auto it = std::find(screenPreview_.begin(), screenPreview_.end(), id);
        if (show && it == screenPreview_.end()) screenPreview_.push_back(id);
        if (!show && it != screenPreview_.end()) screenPreview_.erase(it);
    }

    void SceneEditor::SoloScreen(uint32_t id) {
        screenPreview_.clear();
        if (id != 0) screenPreview_.push_back(id);
    }

    uint32_t SceneEditor::AddUIImageFromFile(const std::string& texturePath, uint32_t parentId, const Vector3& position) {
        if (!data_) return 0;
        if (parentId == 0 || !data_->Find(parentId)) parentId = EnsureCanvas();
        const SceneObjectData* parent = data_->Find(parentId);
        if (!parent) return 0;

        Vector3 local = Matrix4x4::Transform(position, Matrix4x4::Inverse(ComputeWorldMatrix(*data_, *parent)));
        local.z = 0.0f;
        const uint32_t id = data_->AddNamed(fs::path(texturePath).stem().string(), "", local, parentId);
        // width / height = 0 は「画像そのものの大きさ」。選択されたときに実際の数値に置き換わる
        data_->Find(id)->components.push_back(MakeComponentData("UIImage", nlohmann::json{
            { "texture", texturePath }, { "width", 0.0f }, { "height", 0.0f } }));
        selected_ = id;
        return id;
    }

    uint32_t SceneEditor::AddPrimitive(const std::string& kind) {
        if (!data_) return 0;
        uint32_t id = 0;
        if (kind == "Empty") id = data_->AddNamed("Empty", "", Vector3{ 0.0f, 0.0f, 0.0f });
        else id = data_->Add(std::string(kPrimitiveDirectory) + kind + ".obj", Vector3{ 0.0f, 0.0f, 0.0f });
        selected_ = id;
        return id;
    }

    uint32_t SceneEditor::AddPrimitiveModel(const std::string& name, const std::string& modelPath) {
        if (!data_ || playing_) return 0;
        const uint32_t id = data_->AddNamed(name, modelPath, Vector3{ 0.0f, 0.0f, 0.0f });
        data_->dirty = true;
        selected_ = id;
        return id;
    }

    uint32_t SceneEditor::Pick(const Vector3& rayOrigin, const Vector3& rayDir) const {
        if (!data_ || !manager_) return 0;
        float best = FLT_MAX;
        uint32_t bestId = 0;
        // モデルの無い物 (エンプティ・ライト・カメラ・CameraArea など) : 位置の印のまわりの球で選ぶ。
        //   印は小さいので、モデルより優先する (モデルの中に置いたエンプティも選べる)
        float bestMarker = FLT_MAX;
        uint32_t bestMarkerId = 0;
        const float rayLength = std::sqrt(rayDir.x * rayDir.x + rayDir.y * rayDir.y + rayDir.z * rayDir.z);
        for (const auto& obj : data_->objects) {
            if (!obj.modelPath.empty() || IsUIObject(*data_, obj) || rayLength < 1e-6f) continue;
            const Matrix4x4 world = ComputeWorldMatrix(*data_, obj);
            const Vector3 p{ world.m[3][0], world.m[3][1], world.m[3][2] };
            const Vector3 d = rayDir / rayLength;
            const Vector3 w = p - rayOrigin;
            const float along = w.x * d.x + w.y * d.y + w.z * d.z;
            if (along <= 0.0f) continue;
            const Vector3 closest = rayOrigin + d * along;
            const Vector3 off = p - closest;
            const float distance = std::sqrt(off.x * off.x + off.y * off.y + off.z * off.z);
            const float radius = (std::max)(0.25f, along * 0.03f);    // 遠くでも、画面で同じくらいの大きさ
            if (distance <= radius && along < bestMarker) {
                bestMarker = along;
                bestMarkerId = obj.id;
            }
        }
        if (bestMarkerId != 0) return bestMarkerId;

        for (const auto& obj : data_->objects) {
            Vector3 bmin, bmax;
            // 今描いているモデル (Voxelize で作り直した物も) の外枠。無ければファイルのモデル
            if (!manager_->GetInstanceBounds(obj.id, bmin, bmax) && !manager_->GetLocalBounds(obj.modelPath, bmin, bmax)) continue;

            // レイをオブジェクトのローカル空間へ。方向を正規化しないので t はワールドと同じ尺度
            Matrix4x4 inv = Matrix4x4::Inverse(ComputeWorldMatrix(*data_, obj));
            Vector3 lo = Matrix4x4::Transform(rayOrigin, inv);
            Vector3 lo2 = Matrix4x4::Transform(rayOrigin + rayDir, inv);
            float t;
            if (RayAABB(lo, lo2 - lo, bmin, bmax, t) && t < best) {
                best = t;
                bestId = obj.id;
            }
        }
        return bestId;
    }

    // ============================================================
    // シーンのビュー右上の軸 (Blender と同じ)
    //   X (赤) / Y (緑) / Z (青) の丸と、反対側の -X / -Y / -Z の丸。今の視点の向きで回って見える
    //   丸をクリック : その軸の方から注視点を見る (Y なら真上から) / 丸の周りをドラッグ : 注視点を中心に回す
    //   触るとデバッグカメラ (F1) に切り替わる。マウスが乗っている / 触っている間は true
    // ============================================================
    bool SceneEditor::DrawNavigationGizmo(GameViewWindow& view, bool interactive) {
        Camera* cam = view.GetCamera();
        if (!cam) return false;
        const ImVec2 imgMin = view.GetImageMin();
        const ImVec2 imgSize = view.GetGameViewImageSize();
        if (imgSize.x < 200.0f || imgSize.y < 200.0f) return false;

        constexpr float kRadius = 42.0f;     // 中心から丸までの長さ
        constexpr float kBubble = 10.0f;     // 丸の半径
        const ImVec2 center(imgMin.x + imgSize.x - kRadius - kBubble - 14.0f, imgMin.y + kRadius + kBubble + 30.0f);
        const Matrix4x4& v = cam->GetViewMatrix();

        struct AxisDraw {
            int index;          // 0:+X 1:+Y 2:+Z 3:-X 4:-Y 5:-Z
            ImVec2 pos;
            float depth;        // 大きいほど奥
        };
        static const Vector3 kDirs[6] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } };
        static const ImU32 kColors[3] = { IM_COL32(232, 64, 82, 255), IM_COL32(132, 196, 40, 255), IM_COL32(52, 132, 232, 255) };
        static const char* kLabels[6] = { "X", "Y", "Z", "-X", "-Y", "-Z" };
        AxisDraw axes[6];
        for (int i = 0; i < 6; ++i) {
            const Vector3& d = kDirs[i];
            // ビュー空間での向き (回転だけ)。x : 右、y : 上、z : 奥
            const float x = d.x * v.m[0][0] + d.y * v.m[1][0] + d.z * v.m[2][0];
            const float y = d.x * v.m[0][1] + d.y * v.m[1][1] + d.z * v.m[2][1];
            const float z = d.x * v.m[0][2] + d.y * v.m[1][2] + d.z * v.m[2][2];
            axes[i] = { i, ImVec2(center.x + x * kRadius, center.y - y * kRadius), z };
        }

        ImGuiIO& io = ImGui::GetIO();
        const ImVec2 mouse = io.MousePos;
        const float dx = mouse.x - center.x, dy = mouse.y - center.y;
        const bool overArea = interactive && view.IsMouseOverGameImage() &&
            dx * dx + dy * dy <= (kRadius + kBubble + 6.0f) * (kRadius + kBubble + 6.0f);

        // マウスの下の丸 (手前の物を優先)
        int hovered = -1;
        if (overArea && !navDragging_) {
            float best = 1e9f;
            for (const AxisDraw& a : axes) {
                const float ax = mouse.x - a.pos.x, ay = mouse.y - a.pos.y;
                if (ax * ax + ay * ay <= (kBubble + 2.0f) * (kBubble + 2.0f) && a.depth < best) { best = a.depth; hovered = a.index; }
            }
        }

        // ---- 描く (奥から) ----
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (overArea || navPressed_) dl->AddCircleFilled(center, kRadius + kBubble + 6.0f, IM_COL32(255, 255, 255, 28), 48);
        AxisDraw order[6];
        std::copy(std::begin(axes), std::end(axes), order);
        std::sort(std::begin(order), std::end(order), [](const AxisDraw& a, const AxisDraw& b) { return a.depth > b.depth; });
        for (const AxisDraw& a : order) {
            const bool positive = a.index < 3;
            const ImU32 color = kColors[a.index % 3];
            const bool hot = a.index == hovered;
            if (positive) {
                dl->AddLine(center, a.pos, color, 2.5f);
                dl->AddCircleFilled(a.pos, kBubble, color, 24);
                if (hot) dl->AddCircle(a.pos, kBubble + 1.5f, IM_COL32(255, 255, 255, 230), 24, 2.0f);
                const ImVec2 size = ImGui::CalcTextSize(kLabels[a.index]);
                dl->AddText(ImVec2(a.pos.x - size.x * 0.5f, a.pos.y - size.y * 0.5f), IM_COL32(20, 20, 24, 255), kLabels[a.index]);
            } else {
                // 反対側は薄い丸 (マウスを乗せると -X などの名前を出す)
                const ImU32 fill = (color & 0x00FFFFFFu) | (static_cast<ImU32>(hot ? 200 : 90) << IM_COL32_A_SHIFT);
                dl->AddCircleFilled(a.pos, kBubble, fill, 24);
                dl->AddCircle(a.pos, kBubble, color, 24, 1.5f);
                if (hot) {
                    const ImVec2 size = ImGui::CalcTextSize(kLabels[a.index]);
                    dl->AddText(ImVec2(a.pos.x - size.x * 0.5f, a.pos.y - size.y * 0.5f), IM_COL32(255, 255, 255, 255), kLabels[a.index]);
                }
            }
        }

        // ---- 操作 ----
        if (!interactive) {
            navPressed_ = navDragging_ = false;
            return false;
        }
        DebugCamera* debugCamera = Editor::GetInstance()->GetDebugCamera();
        auto takeCamera = [&]() {
            // 今の視点を引き継いでから、デバッグカメラに切り替える
            if (!debugCamera->IsActive()) debugCamera->SetFromViewMatrix(cam->GetViewMatrix());
            debugCamera->RequestActivate();
        };
        if (overArea && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            navPressed_ = true;
            navDragging_ = false;
        }
        if (navPressed_ && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const ImVec2 drag = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f);
            if (drag.x * drag.x + drag.y * drag.y > 9.0f) navDragging_ = true;
            if (navDragging_ && debugCamera && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f)) {
                takeCamera();
                debugCamera->ViewOrbit(io.MouseDelta.x * 1.5f, io.MouseDelta.y * 1.5f);
            }
        }
        if (navPressed_ && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            if (!navDragging_ && hovered >= 0 && debugCamera) {
                takeCamera();
                debugCamera->ViewAlong(hovered);
            }
            navPressed_ = navDragging_ = false;
        }
        if (overArea && !navPressed_) ImGui::SetTooltip("%s", hovered >= 0 ? (std::string(kLabels[hovered]) + " の方から見る").c_str() : "ドラッグで回す / 丸をクリックでその向きから見る");
        return overArea || navPressed_;
    }

    void SceneEditor::DrawGameViewOverlay(GameViewWindow& view) {
        Camera* cam = view.GetCamera();
        if (!data_ || !cam) return;

        ImGuiIO& io = ImGui::GetIO();
        const ImVec2 imgMin = view.GetImageMin();
        const ImVec2 imgSize = view.GetGameViewImageSize();

        // 当たり判定の線は SceneObjectManager がゲーム画面に直接描く (LineRenderer)。
        // ここでは、攻撃の当たり判定に名前の札だけを重ねる
        if (SceneObjectManager::GetColliderGizmoMode() != SceneObjectManager::ColliderGizmoMode::Off) {
            for (const auto& attack : data_->objects) {
                const bool playerAttack = attack.tag == "PlayerAttack";
                const bool bossAttack = attack.tag == "BossAttack";
                if (!playerAttack && !bossAttack) continue;
                if (playing_ && !data_->IsActiveInHierarchy(attack)) continue;
                const Matrix4x4 world = ComputeWorldMatrix(*data_, attack);
                for (const auto& collider : attack.colliders) {
                    const Vector3 w = Matrix4x4::Transform(collider.center, world);
                    const Vector3 n = Matrix4x4::Transform(w, cam->GetViewProjectionMatrix());
                    if (n.z < 0.0f || n.z > 1.0f) continue;
                    const ImVec2 label(imgMin.x + (n.x * 0.5f + 0.5f) * imgSize.x,
                        imgMin.y + (1.0f - (n.y * 0.5f + 0.5f)) * imgSize.y);
                    ImGui::GetWindowDrawList()->AddText(label,
                        bossAttack ? IM_COL32(245, 150, 255, 255) : IM_COL32(255, 150, 70, 255),
                        bossAttack ? "Boss attack range" : "Player attack range");
                }
            }
        }

        // 選択中のオブジェクトを伝える(編集中、選択した非表示の UI だけは見えるようにするため)
        if (manager_) manager_->SetEditorFocus(playing_ ? 0 : selected_);
        if (manager_) manager_->SetEditorScreenPreview(playing_ ? std::vector<uint32_t>{} : screenPreview_);

        // 右上の軸 (Blender と同じ)。Play 中は向きを見せるだけ
        const bool navHot = DrawNavigationGizmo(view, !playing_);

        // Play 中はゲーム入力(WASD 等)を優先するため、編集機能(ギズモ・G/R/S・選択・ドロップ)は全部止める
        if (playing_) {
            uiDrag.mode = 0;
            ImGui::GetWindowDrawList()->AddText(ImVec2(imgMin.x + 8, imgMin.y + 6),
                IM_COL32(255, 200, 80, 255), paused_ ? "PAUSED  (一時停止中: 一時停止ボタンで再開 / 1コマ送りボタンで進める)" : "PLAYING  (停止ボタンで編集に戻る)");
            return;
        }

        // ---------------- (1) Project ウィンドウからのドロップ ----------------
        // 直前のアイテムが ImGui::Image であること。
        // ※ドラッグ中は IsItemHovered が false になるため、マウス位置は直接計算する
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("ASSET_MODEL")) {
                std::string path(static_cast<const char*>(p->Data));
                ImVec2 m = ImGui::GetMousePos();
                Vector3 o, d;
                Vector3 pos{ 0.0f, 0.0f, 0.0f };
                if (view.ScreenToWorldRay(ImVec2(m.x - imgMin.x, m.y - imgMin.y), o, d)) {
                    pos = HitGround(o, d);
                }
                selected_ = data_->Add(path, pos);
            }
            // Game Objects ウィンドウの部品 (プレイヤー・敵・アイテムなど)。3D は地面 (y = 0)、2D は z = 0 の面に置く
            if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(ObjectPaletteWindow::kPayload)) {
                const std::string preset(static_cast<const char*>(p->Data));
                const ImVec2 m = ImGui::GetMousePos();
                Vector3 o, d;
                const bool hasRay = view.ScreenToWorldRay(ImVec2(m.x - imgMin.x, m.y - imgMin.y), o, d);
                ObjectPaletteWindow::Spawn(preset, o, d, hasRay);
            }
            // 画像は UI として置く。落とした位置が、そのまま画面上の位置になる
            if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(ImGuiPropertyVisitor::kTexturePayload)) {
                const std::string path(static_cast<const char*>(p->Data));
                const ImVec2 m = ImGui::GetMousePos();
                Vector3 position{ UIPlatform::kReferenceWidth * 0.5f, UIPlatform::kReferenceHeight * 0.5f, 0.0f };
                if (imgSize.x > 0.0f && imgSize.y > 0.0f) {
                    position.x = (m.x - imgMin.x) / imgSize.x * UIPlatform::kReferenceWidth;
                    position.y = (m.y - imgMin.y) / imgSize.y * UIPlatform::kReferenceHeight;
                }
                AddUIImageFromFile(path, EnsureCanvas(), position);
            }
            ImGui::EndDragDropTarget();
        }

        // ---------------- (2) Blender 風キー ----------------
        // 右クリック中(カメラ操作中)は無効にして WASD 等と衝突させない
        if (view.IsFocused() && !io.WantTextInput && !ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
            if (io.KeyCtrl) {
                if (ImGui::IsKeyPressed(ImGuiKey_S, false)) Save();
            } else if (io.KeyShift) {
                if (ImGui::IsKeyPressed(ImGuiKey_D, false)) DuplicateSelected();
            } else {
                if (ImGui::IsKeyPressed(ImGuiKey_G, false)) op_ = ImGuizmo::TRANSLATE;
                if (ImGui::IsKeyPressed(ImGuiKey_R, false)) op_ = ImGuizmo::ROTATE;
                if (ImGui::IsKeyPressed(ImGuiKey_S, false)) op_ = ImGuizmo::SCALE;
                if (ImGui::IsKeyPressed(ImGuiKey_Q, false))
                    mode_ = (mode_ == ImGuizmo::WORLD) ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
                if (ImGui::IsKeyPressed(ImGuiKey_X, false) || ImGui::IsKeyPressed(ImGuiKey_Delete, false))
                    DeleteSelected();
            }
        }

        // ---------------- (2.5) UI の編集 ----------------
        // UI は画面に貼り付いているので、3D のギズモではなく画面上の枠で動かす
        const bool uiHot = DrawUIOverlay(view);
        bool uiSelected = false;
        if (const SceneObjectData* selectedObject = data_->Find(selected_)) uiSelected = IsUIObject(*data_, *selectedObject);

        // ---------------- (2.7) ジョイントのアンカー ----------------
        const bool jointHot = uiSelected ? false : DrawJointAnchorHandle(view);
        // ---------------- (2.8) CameraArea のピン ----------------
        //   ピンを選んでいる間は、オブジェクトのギズモの代わりにピンのギズモを出す
        const bool areaPinHot = uiSelected ? false : DrawCameraAreaHandles(view);
        // ---------------- (2.9) Fracture の分割面 ----------------
        //   面を選んでいる間は、オブジェクトのギズモの代わりに面のギズモを出す
        const bool fractureHot = uiSelected ? false : DrawFractureHandles(view);
        // ---------------- (2.95) Puddle の形の点 ----------------
        const bool puddleHot = uiSelected ? false : DrawPuddleHandles(view);
        const bool pinHot = areaPinHot || fractureHot || puddleHot;

        // ---------------- (3) ギズモ ----------------
        bool gizmoHot = jointHot || pinHot;   // このフレーム、ギズモ (またはジョイントの丸・ピン) にマウスが乗っている/操作中
        if (SceneObjectData* obj = (uiSelected || GetCameraAreaPin(selected_) >= 0 || GetFracturePlane(selected_) >= 0 || GetPuddlePoint(selected_) >= 0) ? nullptr : data_->Find(selected_)) {
            // 回転はクォータニオンのまま行列にする (オイラー角を通さないので、真上を向いてもジンバルロックしない)
            float m[16];
            {
                const Matrix4x4 local = Quaternion::MakeAffineMatrix(obj->scale, obj->rotation, obj->translate);
                std::memcpy(m, &local, sizeof(m));
            }

            // 親がいる場合: ギズモはワールド姿勢で操作し、結果を親からの相対(ローカル)に戻して保存する
            Matrix4x4 parentWorld = Matrix4x4::MakeIdentity();
            if (const SceneObjectData* parentObj = data_->Find(obj->parentId)) {
                parentWorld = ComputeWorldMatrix(*data_, *parentObj);
            }
            Matrix4x4 localMat;
            std::memcpy(&localMat, m, sizeof(localMat));
            const Matrix4x4 worldMat = Matrix4x4::Multiply(localMat, parentWorld);
            float wm[16];
            std::memcpy(wm, &worldMat, sizeof(wm));

            ImGuizmo::SetOrthographic(false);
            ImGuizmo::SetDrawlist();
            ImGuizmo::SetRect(imgMin.x, imgMin.y, imgSize.x, imgSize.y);

            float snapValue = (op_ == ImGuizmo::TRANSLATE) ? 0.5f : (op_ == ImGuizmo::ROTATE ? 15.0f : 0.1f);
            float snap[3] = { snapValue, snapValue, snapValue };

            ImGuizmo::Enable(!jointHot);     // ジョイントの丸を触っている間は、ギズモを反応させない
            if (ImGuizmo::Manipulate(Ptr(cam->GetViewMatrix()), Ptr(cam->GetProjectionMatrix()),
                op_, mode_, wm, nullptr, io.KeyCtrl ? snap : nullptr)) {
                // ワールド → 親からの相対(ローカル)へ戻してから TRS に分解
                Matrix4x4 newWorld;
                std::memcpy(&newWorld, wm, sizeof(newWorld));
                const Matrix4x4 newLocal = Matrix4x4::Multiply(newWorld, Matrix4x4::Inverse(parentWorld));
                DecomposeTRS(newLocal, *obj);
                data_->dirty = true;
                NotifyPoseEdited();
            }

            // ImGuizmo::IsOver/IsUsing は「直近の Manipulate の状態」を返すので、
            // 選択中(Manipulate を呼んだフレーム)にだけ参照する
            gizmoHot = jointHot || pinHot || ImGuizmo::IsOver() || ImGuizmo::IsUsing();
            ImGuizmo::Enable(true);
            if (gizmoHot) gizmoActiveFrame_ = ImGui::GetFrameCount();

            // (4) 選択中のオブジェクトのコライダーは、SceneObjectManager がゲーム画面に太めの線で描く
        }

        // ---------------- (5) クリックで選択 ----------------
        // 左ドラッグでカメラを回しただけで選択が外れないよう、
        // 「押した位置からほぼ動かさずに離した」ときだけクリックとみなす。
        // ギズモを掴んだクリックは選択処理に回さない。
        if (view.IsMouseOverGameImage() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)
            && !gizmoHot && !uiHot && !navHot && !io.KeyAlt) {
            pickPending_ = true;
        }
        if (pickPending_ && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            pickPending_ = false;
            const ImVec2 drag = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f);
            if (drag.x * drag.x + drag.y * drag.y < 16.0f && view.IsMouseOverGameImage()) {
                Vector3 o, d;
                if (view.GetMouseWorldRay(o, d)) selected_ = Pick(o, d);
                railPin_ = -1;      // 空いている所 (ピン以外) をクリック : ピンの選択をやめる
                fracturePlane_ = -1;
            }
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) pickPending_ = false;

        // ---------------- (6) HUD ----------------
        const char* opName = (op_ == ImGuizmo::TRANSLATE) ? "Move" : (op_ == ImGuizmo::ROTATE ? "Rotate" : "Scale");
        char hud[128];
        std::snprintf(hud, sizeof(hud), "%s / %s   [G]Move [R]Rotate [S]Scale [Q]Local/World [X]Delete [Shift+D]Dup [Ctrl+S]Save%s",
            opName, mode_ == ImGuizmo::WORLD ? "World" : "Local", data_->dirty ? "  *unsaved" : "");
        ImGui::GetWindowDrawList()->AddText(ImVec2(imgMin.x + 8, imgMin.y + 6), IM_COL32(255, 255, 255, 200), hud);
    }

    // ============================================================
    // ジョイントのアンカーを、モデルの面の上でドラッグする
    //   マウスのレイをモデルのローカル座標に直して、モデルの三角形と当てる。
    //   当たればその点、外れたら (輪郭の外に出たら) レイに一番近い面の上の点に吸い付くので、
    //   面の上をなめらかに滑って動き、モデルの原点や向きには関係しない
    // ============================================================
    bool SceneEditor::DrawCameraAreaHandles(GameViewWindow& view) {
        Camera* cam = view.GetCamera();
        SceneObjectData* obj = (data_ && !playing_) ? data_->Find(selected_) : nullptr;
        if (!cam || !obj) { railPin_ = -1; return false; }
        if (railPinObject_ != obj->id) { railPinObject_ = obj->id; railPin_ = -1; }
        ComponentData* area = nullptr;
        for (ComponentData& cd : obj->components) if (cd.type == "CameraArea") { area = &cd; break; }
        if (!area) { railPin_ = -1; return false; }
        nlohmann::json& params = area->params;
        const std::string pattern = params.value("pattern", std::string("Follow"));
        const bool rail = pattern == "Rail";
        if (!rail && pattern != "Fixed" && pattern != "LookAt") { railPin_ = -1; return false; }

        // ピン (エリアの中の座標)。Fixed / LookAt はカメラの位置 1 つ
        std::vector<Vector3> pins;
        if (rail) pins = CameraRigMath::ReadPins(params.value("rail", nlohmann::json::array()));
        else {
            Vector3 p{ 0.0f, 3.0f, -6.0f };
            const auto it = params.find("cameraPosition");
            if (it != params.end() && it->is_array() && it->size() == 3) p = Vector3{ (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>() };
            pins.push_back(p);
        }
        if (railPin_ >= static_cast<int>(pins.size())) railPin_ = -1;

        ImGuiIO& io = ImGui::GetIO();
        const ImVec2 imgMin = view.GetImageMin();
        const ImVec2 imgSize = view.GetGameViewImageSize();
        const Matrix4x4 m = StripScale(ComputeWorldMatrix(*data_, *obj));
        auto toScreen = [&](const Vector3& w, ImVec2& out) -> bool {
            const Vector3 n = Matrix4x4::Transform(w, cam->GetViewProjectionMatrix());
            if (n.z < 0.0f || n.z > 1.0f) return false;
            out = ImVec2(imgMin.x + (n.x * 0.5f + 0.5f) * imgSize.x, imgMin.y + (1.0f - (n.y * 0.5f + 0.5f)) * imgSize.y);
            return true;
        };

        // ---- 丸を描く・マウスの下の丸 ----
        ImDrawList* dl = ImGui::GetWindowDrawList();
        int hovered = -1;
        float best = 10.0f * 10.0f;
        for (int i = 0; i < static_cast<int>(pins.size()); ++i) {
            ImVec2 s;
            if (!toScreen(Matrix4x4::Transform(pins[i], m), s)) continue;
            const float dx = io.MousePos.x - s.x, dy = io.MousePos.y - s.y;
            if (dx * dx + dy * dy < best && view.IsMouseOverGameImage()) { best = dx * dx + dy * dy; hovered = i; }
            const bool selectedPin = i == railPin_;
            const ImU32 color = selectedPin ? IM_COL32(255, 210, 70, 255) : IM_COL32(110, 215, 255, 230);
            if (selectedPin) dl->AddCircleFilled(s, 7.0f, color);
            else dl->AddCircle(s, 6.5f, color, 0, 2.0f);
            char label[16];
            if (rail) std::snprintf(label, sizeof(label), "%d", i);
            else std::snprintf(label, sizeof(label), "Camera");
            dl->AddText(ImVec2(s.x + 9.0f, s.y - 8.0f), color, label);
        }
        bool hot = hovered >= 0;
        if (hovered >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.KeyAlt && !ImGuizmo::IsOver()) {
            railPin_ = hovered;
            railPinObject_ = obj->id;
        }
        if (railPin_ >= 0 && view.IsFocused() && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) railPin_ = -1;
        if (railPin_ < 0) return hot;

        // ---- 選んでいるピンを、ギズモで動かす (ワールドで動かして、エリアの中の座標に戻す) ----
        const Vector3 world = Matrix4x4::Transform(pins[static_cast<size_t>(railPin_)], m);
        Matrix4x4 wmMat = Matrix4x4::MakeTranslateMatrix(world);
        float wm[16];
        std::memcpy(wm, &wmMat, sizeof(wm));
        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetDrawlist();
        ImGuizmo::SetRect(imgMin.x, imgMin.y, imgSize.x, imgSize.y);
        float snap[3] = { 0.5f, 0.5f, 0.5f };
        ImGuizmo::PushID(0x7a11);
        if (ImGuizmo::Manipulate(Ptr(cam->GetViewMatrix()), Ptr(cam->GetProjectionMatrix()),
            ImGuizmo::TRANSLATE, ImGuizmo::WORLD, wm, nullptr, io.KeyCtrl ? snap : nullptr)) {
            const Vector3 moved{ wm[12], wm[13], wm[14] };
            const Vector3 local = Matrix4x4::Transform(moved, Matrix4x4::Inverse(m));
            if (rail) {
                pins[static_cast<size_t>(railPin_)] = local;
                params["rail"] = CameraRigMath::WritePins(pins);
            } else {
                params["cameraPosition"] = nlohmann::json::array({ local.x, local.y, local.z });
            }
            data_->dirty = true;
        }
        hot = hot || ImGuizmo::IsOver() || ImGuizmo::IsUsing();
        ImGuizmo::PopID();
        if (hot) gizmoActiveFrame_ = ImGui::GetFrameCount();
        return hot;
    }

    // ============================================================
    // Puddle の形の点 : 丸をクリックで選ぶ → ギズモで水たまりの面の上 (ローカルの X, Z) だけ動かす
    // ============================================================
    bool SceneEditor::DrawPuddleHandles(GameViewWindow& view) {
        Camera* cam = view.GetCamera();
        SceneObjectData* obj = (data_ && !playing_) ? data_->Find(selected_) : nullptr;
        if (!cam || !obj) { puddlePoint_ = -1; return false; }
        if (puddlePointObject_ != obj->id) { puddlePointObject_ = obj->id; puddlePoint_ = -1; }
        ComponentData* puddle = FindComponentData(*obj, "Puddle");
        if (!puddle) { puddlePoint_ = -1; return false; }
        nlohmann::json& params = puddle->params;
        std::vector<Vector3> points = PuddleShape::ReadPoints(params.value("points", nlohmann::json::array()));
        if (puddlePoint_ >= static_cast<int>(points.size())) puddlePoint_ = -1;
        if (points.empty()) return false;

        ImGuiIO& io = ImGui::GetIO();
        const ImVec2 imgMin = view.GetImageMin();
        const ImVec2 imgSize = view.GetGameViewImageSize();
        const Matrix4x4 world = ComputeWorldMatrix(*data_, *obj);
        auto toScreen = [&](const Vector3& w, ImVec2& out) -> bool {
            const Vector3 n = Matrix4x4::Transform(w, cam->GetViewProjectionMatrix());
            if (n.z < 0.0f || n.z > 1.0f) return false;
            out = ImVec2(imgMin.x + (n.x * 0.5f + 0.5f) * imgSize.x, imgMin.y + (1.0f - (n.y * 0.5f + 0.5f)) * imgSize.y);
            return true;
        };

        // ---- 丸を描く・マウスの下の丸 ----
        ImDrawList* dl = ImGui::GetWindowDrawList();
        int hovered = -1;
        float best = 10.0f * 10.0f;
        for (int i = 0; i < static_cast<int>(points.size()); ++i) {
            ImVec2 s;
            if (!toScreen(Matrix4x4::Transform(points[static_cast<size_t>(i)], world), s)) continue;
            const float dx = io.MousePos.x - s.x, dy = io.MousePos.y - s.y;
            if (dx * dx + dy * dy < best && view.IsMouseOverGameImage()) { best = dx * dx + dy * dy; hovered = i; }
            const bool selectedPoint = i == puddlePoint_;
            const ImU32 color = selectedPoint ? IM_COL32(255, 210, 70, 255) : IM_COL32(110, 200, 255, 230);
            if (selectedPoint) dl->AddCircleFilled(s, 7.0f, color);
            else dl->AddCircle(s, 6.5f, color, 0, 2.0f);
            char label[16];
            std::snprintf(label, sizeof(label), "%d", i);
            dl->AddText(ImVec2(s.x + 9.0f, s.y - 8.0f), color, label);
        }
        bool hot = hovered >= 0;
        if (hovered >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.KeyAlt && !ImGuizmo::IsOver()) {
            puddlePoint_ = hovered;
            puddlePointObject_ = obj->id;
        }
        if (puddlePoint_ >= 0 && view.IsFocused() && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) puddlePoint_ = -1;
        if (puddlePoint_ < 0) return hot;

        // ---- 選んでいる点を、水たまりの面の向き (ローカルの X, Z の矢印) で動かす ----
        const Vector3 point = Matrix4x4::Transform(points[static_cast<size_t>(puddlePoint_)], world);
        Matrix4x4 gizmo = StripScale(world);
        gizmo.m[3][0] = point.x;
        gizmo.m[3][1] = point.y;
        gizmo.m[3][2] = point.z;
        float wm[16];
        std::memcpy(wm, &gizmo, sizeof(wm));
        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetDrawlist();
        ImGuizmo::SetRect(imgMin.x, imgMin.y, imgSize.x, imgSize.y);
        float snap[3] = { 0.1f, 0.1f, 0.1f };
        ImGuizmo::PushID(0x9d1e);
        if (ImGuizmo::Manipulate(Ptr(cam->GetViewMatrix()), Ptr(cam->GetProjectionMatrix()),
            static_cast<ImGuizmo::OPERATION>(ImGuizmo::TRANSLATE_X | ImGuizmo::TRANSLATE_Z), ImGuizmo::LOCAL, wm, nullptr, io.KeyCtrl ? snap : nullptr)) {
            const Vector3 moved{ wm[12], wm[13], wm[14] };
            Vector3 local = Matrix4x4::Transform(moved, Matrix4x4::Inverse(world));
            local.y = 0.0f;
            points[static_cast<size_t>(puddlePoint_)] = local;
            params["points"] = PuddleShape::WritePoints(points);
            data_->dirty = true;
        }
        hot = hot || ImGuizmo::IsOver() || ImGuizmo::IsUsing();
        ImGuizmo::PopID();
        if (hot) gizmoActiveFrame_ = ImGui::GetFrameCount();
        return hot;
    }

    bool SceneEditor::FitPuddleToGround(uint32_t objectId) {
        if (!data_ || playing_ || !manager_) return false;
        SceneObjectData* obj = data_->Find(objectId);
        if (!obj) return false;
        ComponentData* puddle = FindComponentData(*obj, "Puddle");
        if (!puddle) return false;
        const PuddleSettings s = ReadPuddleSettings(puddle->params);
        const uint32_t ground = (s.ground != 0 && s.ground != objectId && data_->Find(s.ground)) ? s.ground : 0;

        // 地形の子にする (見た目の位置はそのまま)
        if (ground != 0 && obj->parentId != ground) SetParent(objectId, ground);
        obj = data_->Find(objectId);
        if (!obj) return false;

        // 真下の地形の面を探す (地形が決まっていれば、ずっと上から。決まっていなければ、少し上から → だめなら上から)
        const Matrix4x4 world = ComputeWorldMatrix(*data_, *obj);
        const Vector3 position = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, world);
        const Vector3 down{ 0.0f, -1.0f, 0.0f };
        Vector3 hit, normal;
        bool found = false;
        if (ground != 0) {
            found = manager_->RaycastModels(position + Vector3{ 0.0f, 100.0f, 0.0f }, down, 400.0f, ground, objectId, hit, normal);
        } else {
            found = manager_->RaycastModels(position + Vector3{ 0.0f, 2.0f, 0.0f }, down, 400.0f, 0, objectId, hit, normal)
                || manager_->RaycastModels(position + Vector3{ 0.0f, 100.0f, 0.0f }, down, 400.0f, 0, objectId, hit, normal);
        }
        if (!found) {
            DebugLog::Warning("[Puddle] 真下に地形のモデルが見つかりませんでした");
            return false;
        }

        // 向き : 坂に合わせる (alignToSlope) か、まっすぐ上。今の向き (前) はできるだけ残す
        const Vector3 up = s.alignToSlope ? normal : Vector3{ 0.0f, 1.0f, 0.0f };
        Vector3 forward = Matrix4x4::TransformNormal(Vector3{ 0.0f, 0.0f, 1.0f }, world);
        forward = forward - up * Vector3::Dot(forward, up);
        if (Vector3::Length(forward) < 1e-4f) {
            forward = Vector3{ 0.0f, 0.0f, 1.0f } - up * up.z;
            if (Vector3::Length(forward) < 1e-4f) forward = Vector3{ 1.0f, 0.0f, 0.0f };
        }
        forward = Vector3::Normalize(forward);
        const Vector3 scale{
            Vector3::Length(Matrix4x4::TransformNormal(Vector3{ 1.0f, 0.0f, 0.0f }, world)),
            Vector3::Length(Matrix4x4::TransformNormal(Vector3{ 0.0f, 1.0f, 0.0f }, world)),
            Vector3::Length(Matrix4x4::TransformNormal(Vector3{ 0.0f, 0.0f, 1.0f }, world)) };
        // 面よりほんの少しだけ上 (面と同じ高さだと、上下の範囲の真ん中にちょうど来る)
        const Matrix4x4 newWorld = Quaternion::MakeAffineMatrix(scale, Quaternion::LookRotation(forward, up), hit + up * 0.01f);
        Matrix4x4 parentWorld = Matrix4x4::MakeIdentity();
        if (const SceneObjectData* parent = data_->Find(obj->parentId)) parentWorld = ComputeWorldMatrix(*data_, *parent);
        DecomposeTRS(Matrix4x4::Multiply(newWorld, Matrix4x4::Inverse(parentWorld)), *obj);
        data_->dirty = true;
        return true;
    }

    // ============================================================
    // Fracture の分割面 : 面を四角で描き (中心の丸 + 向きの線)、丸をクリックで選ぶ → ギズモで動かす・回す
    //   面はオブジェクトのローカル (拡大も込み)。ワールドで動かして、ローカルに戻す
    //   (点は逆行列、向きは法線なので「ワールド行列の逆の転置」で行き来する)
    // ============================================================
    bool SceneEditor::DrawFractureHandles(GameViewWindow& view) {
        Camera* cam = view.GetCamera();
        SceneObjectData* obj = (data_ && !playing_) ? data_->Find(selected_) : nullptr;
        if (!cam || !obj) { fracturePlane_ = -1; return false; }
        if (fracturePlaneObject_ != obj->id) { fracturePlaneObject_ = obj->id; fracturePlane_ = -1; }
        ComponentData* fracture = nullptr;
        for (ComponentData& cd : obj->components) if (cd.type == "Fracture") { fracture = &cd; break; }
        if (!fracture) { fracturePlane_ = -1; return false; }
        nlohmann::json& params = fracture->params;
        std::vector<Fracture::Plane> planes = FractureComponent::ReadPlanes(params.value("planes", nlohmann::json::array()));
        if (fracturePlane_ >= static_cast<int>(planes.size())) fracturePlane_ = -1;
        if (planes.empty()) return false;

        ImGuiIO& io = ImGui::GetIO();
        const ImVec2 imgMin = view.GetImageMin();
        const ImVec2 imgSize = view.GetGameViewImageSize();
        const Matrix4x4 world = ComputeWorldMatrix(*data_, *obj);
        const Matrix4x4 normalToWorld = Matrix4x4::Transpose(Matrix4x4::Inverse(world));
        auto toScreen = [&](const Vector3& w, ImVec2& out) -> bool {
            const Vector3 n = Matrix4x4::Transform(w, cam->GetViewProjectionMatrix());
            if (n.z < 0.0f || n.z > 1.0f) return false;
            out = ImVec2(imgMin.x + (n.x * 0.5f + 0.5f) * imgSize.x, imgMin.y + (1.0f - (n.y * 0.5f + 0.5f)) * imgSize.y);
            return true;
        };
        // 四角の大きさ : オブジェクトの外枠に合わせる
        float half = 1.0f;
        {
            Vector3 mn, mx;
            if (manager_ && manager_->GetTreeBounds(obj->id, mn, mx)) half = (std::max)(0.3f, Vector3::Length(mx - mn) * 0.4f);
        }
        // 面の上の 2 本の向き (u, v)。n と直交
        auto basis = [](const Vector3& n, Vector3& u, Vector3& v) {
            const Vector3 a = std::fabs(n.y) < 0.9f ? Vector3{ 0.0f, 1.0f, 0.0f } : Vector3{ 1.0f, 0.0f, 0.0f };
            u = Vector3::Normalize(Vector3::Cross(a, n));
            v = Vector3::Cross(u, n);
        };

        // ---- 面を描く・マウスの下の丸 ----
        ImDrawList* dl = ImGui::GetWindowDrawList();
        int hovered = -1;
        float best = 10.0f * 10.0f;
        for (int i = 0; i < static_cast<int>(planes.size()); ++i) {
            const Vector3 p = Matrix4x4::Transform(planes[i].point, world);
            const Vector3 n = Vector3::Normalize(Matrix4x4::TransformNormal(planes[i].normal, normalToWorld));
            Vector3 u, v;
            basis(n, u, v);
            const bool selectedPlane = i == fracturePlane_;
            const ImU32 line = selectedPlane ? IM_COL32(255, 210, 70, 255) : IM_COL32(255, 120, 200, 200);
            const ImU32 fill = selectedPlane ? IM_COL32(255, 210, 70, 50) : IM_COL32(255, 120, 200, 28);
            ImVec2 c[4];
            const Vector3 corners[4] = { p + (u + v) * half, p + (u - v) * half, p - (u + v) * half, p - (u - v) * half };
            bool all = true;
            for (int k = 0; k < 4; ++k) all = toScreen(corners[k], c[k]) && all;
            if (all) {
                dl->AddQuadFilled(c[0], c[1], c[2], c[3], fill);
                dl->AddQuad(c[0], c[1], c[2], c[3], line, selectedPlane ? 2.0f : 1.5f);
            }
            ImVec2 s, tip;
            if (!toScreen(p, s)) continue;
            if (toScreen(p + n * (half * 0.35f), tip)) dl->AddLine(s, tip, line, 2.0f);
            const float dx = io.MousePos.x - s.x, dy = io.MousePos.y - s.y;
            if (dx * dx + dy * dy < best && view.IsMouseOverGameImage()) { best = dx * dx + dy * dy; hovered = i; }
            if (selectedPlane) dl->AddCircleFilled(s, 7.0f, line);
            else dl->AddCircle(s, 6.5f, line, 0, 2.0f);
            char label[16];
            std::snprintf(label, sizeof(label), "面 %d", i);
            dl->AddText(ImVec2(s.x + 9.0f, s.y - 8.0f), line, label);
        }
        bool hot = hovered >= 0;
        if (hovered >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.KeyAlt && !ImGuizmo::IsOver()) {
            fracturePlane_ = hovered;
            fracturePlaneObject_ = obj->id;
        }
        if (fracturePlane_ >= 0 && view.IsFocused() && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) fracturePlane_ = -1;
        if (fracturePlane_ < 0) return hot;

        // ---- 選んでいる面を、ギズモで動かす・回す (行列の 2 行目 = 面の向き、4 行目 = 通る点) ----
        Fracture::Plane& plane = planes[static_cast<size_t>(fracturePlane_)];
        const Vector3 p = Matrix4x4::Transform(plane.point, world);
        const Vector3 n = Vector3::Normalize(Matrix4x4::TransformNormal(plane.normal, normalToWorld));
        Vector3 u, v;
        basis(n, u, v);
        const Vector3 w = Vector3::Cross(u, n);
        Matrix4x4 gm = Matrix4x4::MakeIdentity();
        gm.m[0][0] = u.x; gm.m[0][1] = u.y; gm.m[0][2] = u.z;
        gm.m[1][0] = n.x; gm.m[1][1] = n.y; gm.m[1][2] = n.z;
        gm.m[2][0] = w.x; gm.m[2][1] = w.y; gm.m[2][2] = w.z;
        gm.m[3][0] = p.x; gm.m[3][1] = p.y; gm.m[3][2] = p.z;
        float wm[16];
        std::memcpy(wm, &gm, sizeof(wm));
        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetDrawlist();
        ImGuizmo::SetRect(imgMin.x, imgMin.y, imgSize.x, imgSize.y);
        float snapMove[3] = { 0.25f, 0.25f, 0.25f };
        float snapTurn[3] = { 15.0f, 15.0f, 15.0f };
        const ImGuizmo::OPERATION op = (op_ == ImGuizmo::ROTATE) ? ImGuizmo::ROTATE : ImGuizmo::TRANSLATE;
        ImGuizmo::PushID(0x7a12);
        if (ImGuizmo::Manipulate(Ptr(cam->GetViewMatrix()), Ptr(cam->GetProjectionMatrix()),
            op, ImGuizmo::LOCAL, wm, nullptr, io.KeyCtrl ? (op == ImGuizmo::ROTATE ? snapTurn : snapMove) : nullptr)) {
            const Vector3 movedPoint{ wm[12], wm[13], wm[14] };
            const Vector3 movedNormal{ wm[4], wm[5], wm[6] };
            if (Vector3::Length(movedNormal) > 1e-5f) {
                plane.point = Matrix4x4::Transform(movedPoint, Matrix4x4::Inverse(world));
                const Vector3 local = Matrix4x4::TransformNormal(Vector3::Normalize(movedNormal), Matrix4x4::Transpose(world));
                if (Vector3::Length(local) > 1e-6f) plane.normal = Vector3::Normalize(local);
                params["planes"] = FractureComponent::WritePlanes(planes);
                data_->dirty = true;
            }
        }
        hot = hot || ImGuizmo::IsOver() || ImGuizmo::IsUsing();
        ImGuizmo::PopID();
        if (hot) gizmoActiveFrame_ = ImGui::GetFrameCount();
        // 色々な面を見比べられるよう、HUD に操作を出す
        dl->AddText(ImVec2(imgMin.x + 8.0f, imgMin.y + 24.0f), IM_COL32(255, 210, 70, 230),
            op == ImGuizmo::ROTATE ? "分割面 : 回転 ([G] で移動)  Esc でやめる" : "分割面 : 移動 ([R] で回転)  Esc でやめる");
        return hot;
    }

    bool SceneEditor::DrawJointAnchorHandle(GameViewWindow& view) {
        Camera* cam = view.GetCamera();
        SceneObjectData* obj = (data_ && !playing_) ? data_->Find(selected_) : nullptr;
        if (!cam || !manager_ || !obj) { surfaceDragging_ = 0; return false; }

        const ImVec2 imgMin = view.GetImageMin();
        const ImVec2 imgSize = view.GetGameViewImageSize();
        const Matrix4x4 world = ComputeWorldMatrix(*data_, *obj);
        auto toScreen = [&](const Vector3& w, ImVec2& out) -> bool {
            const Vector3 n = Matrix4x4::Transform(w, cam->GetViewProjectionMatrix());
            if (n.z < 0.0f || n.z > 1.0f) return false;
            out = ImVec2(imgMin.x + (n.x * 0.5f + 0.5f) * imgSize.x, imgMin.y + (1.0f - (n.y * 0.5f + 0.5f)) * imgSize.y);
            return true;
        };
        auto readV3 = [](const nlohmann::json& j, const char* key, const Vector3& fallback) {
            const auto it = j.find(key);
            if (it == j.end() || !it->is_array() || it->size() != 3) return fallback;
            return Vector3{ (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>() };
        };

        // マウスのレイを、モデルのローカル座標で面に当てる
        auto pickSurface = [&](Vector3& point, Vector3& normal) -> bool {
            Vector3 origin, direction;
            if (!view.GetMouseWorldRay(origin, direction)) return false;
            const Matrix4x4 inverse = Matrix4x4::Inverse(world);
            const Vector3 localOrigin = Matrix4x4::Transform(origin, inverse);
            const Vector3 localDirection = Matrix4x4::Transform(origin + direction, inverse) - localOrigin;
            return manager_->PickModelSurface(obj->modelPath, localOrigin, localDirection, true, point, normal);
        };

        // 1 つの丸 (index : 1 = Joint, 2 = IK)
        bool anyHot = false;
        auto handle = [&](int index, ComponentData* cd, const char* pointKey, const char* normalKey,
            ImU32 color, ImU32 hoverColor, const char* label) {
            if (!cd) { if (surfaceDragging_ == index) surfaceDragging_ = 0; return; }
            if (surfaceDragging_ == index) {
                if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                    surfaceDragging_ = 0;
                } else {
                    Vector3 point, normal;
                    if (pickSurface(point, normal)) {
                        cd->params[pointKey] = nlohmann::json::array({ point.x, point.y, point.z });
                        if (normalKey) cd->params[normalKey] = nlohmann::json::array({ normal.x, normal.y, normal.z });
                        data_->dirty = true;
                    }
                }
            }
            const Vector3 point = Matrix4x4::Transform(readV3(cd->params, pointKey, Vector3{ 0.0f, 0.0f, 0.0f }), world);
            ImVec2 center{};
            if (!toScreen(point, center)) { anyHot |= surfaceDragging_ == index; return; }
            ImDrawList* dl = ImGui::GetWindowDrawList();
            if (normalKey) {
                Vector3 normal = Matrix4x4::TransformNormal(readV3(cd->params, normalKey, Vector3{ 0.0f, 1.0f, 0.0f }), world);
                const float length = Vector3::Length(normal);
                normal = length > 1e-6f ? normal / length : Vector3{ 0.0f, 1.0f, 0.0f };
                ImVec2 tip{};
                if (toScreen(point + normal * 0.3f, tip)) dl->AddLine(center, tip, color, 2.0f);
            }
            const ImVec2 mouse = ImGui::GetMousePos();
            const float dx = mouse.x - center.x, dy = mouse.y - center.y;
            const bool hovered = surfaceDragging_ == 0 && view.IsMouseOverGameImage() && dx * dx + dy * dy <= 10.0f * 10.0f;
            const bool active = hovered || surfaceDragging_ == index;
            dl->AddCircleFilled(center, 7.0f, active ? hoverColor : color);
            dl->AddCircle(center, 7.0f, IM_COL32(20, 20, 20, 255), 0, 2.0f);
            if (active) dl->AddText(ImVec2(center.x + 10.0f, center.y - 8.0f), hoverColor, label);
            if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::GetIO().KeyAlt) surfaceDragging_ = index;
            anyHot |= active;
        };

        handle(1, FindComponentData(*obj, "Joint"), "anchor", "anchorNormal",
            IM_COL32(255, 200, 40, 230), IM_COL32(255, 240, 120, 255), "Joint (drag on surface)");
        handle(2, FindComponentData(*obj, "IK"), "effector", nullptr,
            IM_COL32(60, 200, 255, 230), IM_COL32(150, 230, 255, 255), "IK effector (drag on surface)");
        return anyHot;
    }

    // ============================================================
    // Game View 上の UI 編集
    //   ・UI があるシーンでは、ゲーム画面の範囲を白い枠で示す(Game View に映っている範囲 = 枠の中)
    //   ・選択中の部品を黄色の枠で囲む。枠の中をドラッグで移動、角の四角をドラッグで大きさ変更
    //   ・部品をクリックで選択
    // ============================================================
    bool SceneEditor::DrawUIOverlay(GameViewWindow& view) {
        if (!data_ || !manager_) return false;
        // UI を隠している間は、UI を選択・移動しない (クリックはそのまま 3D のオブジェクトへ)
        if (!SceneObjectManager::IsUIVisible()) {
            uiDrag.mode = 0;
            return false;
        }
        const ImVec2 imgMin = view.GetImageMin();
        const ImVec2 imgSize = view.GetGameViewImageSize();
        if (imgSize.x <= 0.0f || imgSize.y <= 0.0f) return false;

        ImGuiIO& io = ImGui::GetIO();
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // 基準解像度のピクセル ⇔ Game View 上の位置
        const float kx = imgSize.x / UIPlatform::kReferenceWidth;
        const float ky = imgSize.y / UIPlatform::kReferenceHeight;
        auto toScreen = [&](const Vector2& p) { return ImVec2(imgMin.x + p.x * kx, imgMin.y + p.y * ky); };
        const ImVec2 mouse = ImGui::GetMousePos();
        const Vector2 mouseUI{ (mouse.x - imgMin.x) / kx, (mouse.y - imgMin.y) / ky };

        SceneObjectData* obj = data_->Find(selected_);
        const bool uiSelected = obj && IsUIObject(*data_, *obj);

        // ---------------- 白い枠(ゲーム画面の範囲) ----------------
        bool hasCanvas = false;
        for (const auto& o : data_->objects) {
            if (HasComponentData(o, "UICanvas")) { hasCanvas = true; break; }
        }
        if (hasCanvas || uiSelected) {
            const bool canvasSelected = obj && HasComponentData(*obj, "UICanvas");
            dl->AddRect(ImVec2(imgMin.x + 1.0f, imgMin.y + 1.0f), ImVec2(imgMin.x + imgSize.x - 1.0f, imgMin.y + imgSize.y - 1.0f),
                IM_COL32(255, 255, 255, 255), 0.0f, 0, canvasSelected ? 3.0f : 1.5f);
            char label[96];
            std::snprintf(label, sizeof(label), "UI  %d x %d  (白い枠の中がゲーム画面)",
                static_cast<int>(UIPlatform::kReferenceWidth), static_cast<int>(UIPlatform::kReferenceHeight));
            dl->AddText(ImVec2(imgMin.x + 8.0f, imgMin.y + imgSize.y - 22.0f), IM_COL32(255, 255, 255, 220), label);
        }

        // ---------------- 選択中の部品の枠と、角のつまみ ----------------
        SceneObjectManager::UIRect rect;
        const bool hasRect = uiSelected && manager_->GetUIRect(selected_, rect);
        ComponentData* imageData = (hasRect && !rect.isText) ? FindComponentData(*obj, "UIImage") : nullptr;

        // width / height が 0(= 画像そのものの大きさ)のままだと Inspector で数値が分からないので、実際の数値を入れる
        if (imageData && uiDrag.mode == 0) {
            const float width = imageData->params.value("width", 0.0f);
            const float height = imageData->params.value("height", 0.0f);
            if (width <= 0.0f || height <= 0.0f) {
                const float actualWidth = SafeDivide(rect.halfSize.x * 2.0f, std::fabs(rect.scale.x));
                const float actualHeight = SafeDivide(rect.halfSize.y * 2.0f, std::fabs(rect.scale.y));
                if (actualWidth > 0.0f && actualHeight > 0.0f) {
                    if (width <= 0.0f) imageData->params["width"] = actualWidth;
                    if (height <= 0.0f) imageData->params["height"] = actualHeight;
                    data_->dirty = true;
                }
            }
        }

        static const float cornerSignX[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
        static const float cornerSignY[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
        int hotCorner = -1;
        bool insideSelected = false;
        if (hasRect) {
            ImVec2 corners[4];
            for (int i = 0; i < 4; ++i) {
                const Vector2 local{ cornerSignX[i] * rect.halfSize.x, cornerSignY[i] * rect.halfSize.y };
                const Vector2 offset = Rotate2D(local, rect.rotation);
                corners[i] = toScreen(Vector2{ rect.center.x + offset.x, rect.center.y + offset.y });
            }
            dl->AddQuad(corners[0], corners[1], corners[2], corners[3], IM_COL32(255, 220, 60, 255), 2.0f);

            const Vector2 fromCenter = Rotate2D(Vector2{ mouseUI.x - rect.center.x, mouseUI.y - rect.center.y }, -rect.rotation);
            insideSelected = std::fabs(fromCenter.x) <= rect.halfSize.x && std::fabs(fromCenter.y) <= rect.halfSize.y;

            if (imageData) {
                constexpr float kHandle = 5.0f;
                for (int i = 0; i < 4; ++i) {
                    const ImVec2 a(corners[i].x - kHandle, corners[i].y - kHandle);
                    const ImVec2 b(corners[i].x + kHandle, corners[i].y + kHandle);
                    dl->AddRectFilled(a, b, IM_COL32(255, 255, 255, 255));
                    dl->AddRect(a, b, IM_COL32(0, 0, 0, 255));
                    if (std::fabs(mouse.x - corners[i].x) <= kHandle + 2.0f && std::fabs(mouse.y - corners[i].y) <= kHandle + 2.0f) hotCorner = i;
                }
            }
        }

        // ---------------- ボタンのつながり(ワイヤ) ----------------
        //   ボタンを選ぶと、同じ画面(UIScreen)のボタンの枠に、上下左右のピン(各辺の中点)が出る。
        //   ピンから別のボタンへドラッグ = 「その方向を押したら、そのボタンへ移る」(navUp など)。
        //   ワイヤを右クリック = どの方向の入力で移るかを選ぶ / 逆向きも作る / 消す
        if (DrawButtonWires(view, dl, kx, ky, imgMin, mouse, mouseUI)) {
            gizmoActiveFrame_ = ImGui::GetFrameCount();
            return true;
        }

        // ---------------- マウス操作 ----------------
        const bool overImage = view.IsMouseOverGameImage();

        // 押した直後の状態: 動かしたら移動、動かさずに離したら「クリック」としてその位置の部品を選ぶ
        if (uiDrag.mode == 3) {
            const ImVec2 drag = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f);
            if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                if (const uint32_t hit = manager_->PickUI(mouseUI)) selected_ = hit;
                uiDrag.mode = 0;
            } else if (drag.x * drag.x + drag.y * drag.y > 9.0f) {
                uiDrag.mode = 1;
            }
        }
        if (uiDrag.mode != 0 && (!ImGui::IsMouseDown(ImGuiMouseButton_Left) || uiDrag.id != selected_ || !obj)) {
            uiDrag.mode = 0;
        }

        if (uiDrag.mode == 0 && overImage && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.KeyAlt) {
            if (hotCorner >= 0) {
                uiDrag.mode = 2;
                uiDrag.id = selected_;
                uiDrag.cornerX = cornerSignX[hotCorner];
                uiDrag.cornerY = cornerSignY[hotCorner];
            } else if (insideSelected) {
                uiDrag.mode = 3;
                uiDrag.id = selected_;
            } else if (const uint32_t hit = manager_->PickUI(mouseUI)) {
                // 選択していない部品を押した: 選択して、そのまま動かせるようにする
                selected_ = hit;
                uiDrag.mode = 1;
                uiDrag.id = hit;
            }
        }

        const Vector2 deltaUI{ io.MouseDelta.x / kx, io.MouseDelta.y / ky };
        const bool moved = deltaUI.x != 0.0f || deltaUI.y != 0.0f;
        if ((uiDrag.mode == 1 || uiDrag.mode == 2) && moved) {
            if (SceneObjectData* target = data_->Find(uiDrag.id)) {
                float parentRotation = 0.0f;
                Vector2 parentScale{ 1.0f, 1.0f };
                ParentUITransform(*data_, *target, parentRotation, parentScale);
                // 画面上の移動量を、親から見た移動量(Position に足せる値)へ直す
                auto toParentLocal = [&](const Vector2& worldDelta) {
                    const Vector2 unrotated = Rotate2D(worldDelta, -parentRotation);
                    return Vector2{ SafeDivide(unrotated.x, parentScale.x), SafeDivide(unrotated.y, parentScale.y) };
                    };

                if (uiDrag.mode == 1) {
                    const Vector2 local = toParentLocal(deltaUI);
                    target->translate.x += local.x;
                    target->translate.y += local.y;
                } else if (ComponentData* image = FindComponentData(*target, "UIImage")) {
                    // 掴んだ角だけが動き、反対側の角はその場に残るように、大きさと中心を一緒に変える
                    const float rotation = parentRotation + target->GetEulerDegrees().z * kDegToRad;
                    const Vector2 scale{ parentScale.x * target->scale.x, parentScale.y * target->scale.y };
                    const Vector2 unrotated = Rotate2D(deltaUI, -rotation);
                    const Vector2 localDelta{ SafeDivide(unrotated.x, scale.x), SafeDivide(unrotated.y, scale.y) };

                    const float width = image->params.value("width", 0.0f);
                    const float height = image->params.value("height", 0.0f);
                    const float newWidth = (std::max)(1.0f, width + uiDrag.cornerX * localDelta.x);
                    const float newHeight = (std::max)(1.0f, height + uiDrag.cornerY * localDelta.y);
                    const Vector2 centerShiftLocal{
                        uiDrag.cornerX * (newWidth - width) * 0.5f * scale.x,
                        uiDrag.cornerY * (newHeight - height) * 0.5f * scale.y };
                    const Vector2 shift = toParentLocal(Rotate2D(centerShiftLocal, rotation));
                    image->params["width"] = newWidth;
                    image->params["height"] = newHeight;
                    target->translate.x += shift.x;
                    target->translate.y += shift.y;
                }
                data_->dirty = true;
                NotifyPoseEdited();
            }
        }

        // UI の上にマウスがある / 操作中は、3D 側(選択・カメラ)に反応させない
        bool hot = uiDrag.mode != 0;
        if (overImage && (hotCorner >= 0 || insideSelected || manager_->PickUI(mouseUI) != 0)) hot = true;
        if (hot) {
            gizmoActiveFrame_ = ImGui::GetFrameCount();
            if (hotCorner >= 0 || uiDrag.mode == 2) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
            else if (insideSelected || uiDrag.mode == 1) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        }
        return hot;
    }

    // ---------------- ボタンのつながり(ワイヤ) ----------------
    bool SceneEditor::DrawButtonWires(GameViewWindow& view, ImDrawList* dl, float kx, float ky, const ImVec2& imgMin,
        const ImVec2& mouse, const Vector2& mouseUI) {
        auto toScreen = [&](const Vector2& p) { return ImVec2(imgMin.x + p.x * kx, imgMin.y + p.y * ky); };
        auto buttonOf = [&](uint32_t id) -> uint32_t {     // id か、その親の中で UIButton を持つもの
            for (int guard = 0; guard < 64 && id != 0; ++guard) {
                const SceneObjectData* o = data_->Find(id);
                if (!o) return 0;
                if (HasComponentData(*o, "UIButton")) return id;
                id = o->parentId;
            }
            return 0;
        };
        auto screenOf = [&](uint32_t id) -> uint32_t {     // id を含む画面(UIScreen)
            for (int guard = 0; guard < 64 && id != 0; ++guard) {
                const SceneObjectData* o = data_->Find(id);
                if (!o) return 0;
                if (HasComponentData(*o, "UIScreen")) return id;
                id = o->parentId;
            }
            return 0;
        };
        auto navOf = [&](uint32_t id, int d) -> uint32_t {
            SceneObjectData* o = data_->Find(id);
            ComponentData* c = o ? FindComponentData(*o, "UIButton") : nullptr;
            if (!c) return 0;
            const auto it = c->params.find(kNavKeys[d]);
            return (it != c->params.end() && it->is_number()) ? it->get<uint32_t>() : 0u;
        };
        auto setNav = [&](uint32_t id, int d, uint32_t target) {
            SceneObjectData* o = data_->Find(id);
            ComponentData* c = o ? FindComponentData(*o, "UIButton") : nullptr;
            if (!c) return;
            c->params[kNavKeys[d]] = target;
            data_->dirty = true;
        };
        auto nameOf = [&](uint32_t id) -> std::string {
            const SceneObjectData* o = data_->Find(id);
            return o ? o->name : std::string("?");
        };

        // ---- 対象: 選んでいるボタン(か、その子)と同じ画面のボタン ----
        const uint32_t selectedButton = buttonOf(selected_);
        const uint32_t anchor = uiWire.dragging ? uiWire.from : selectedButton;
        const bool menuOpen = ImGui::IsPopupOpen("##ButtonWire");
        if (anchor == 0 && !menuOpen) return false;
        const uint32_t screen = screenOf(anchor);

        struct Box { uint32_t id; SceneObjectManager::UIRect rect; Vector2 pin[4]; Vector2 normal[4]; };
        std::vector<Box> boxes;
        for (const auto& o : data_->objects) {
            if (!HasComponentData(o, "UIButton") || screenOf(o.id) != screen) continue;
            Box box{ o.id, {}, {}, {} };
            if (!manager_->GetUIRect(o.id, box.rect)) continue;
            static const Vector2 kDir[4] = { { 0.0f, -1.0f }, { 0.0f, 1.0f }, { -1.0f, 0.0f }, { 1.0f, 0.0f } };
            for (int d = 0; d < 4; ++d) {
                const Vector2 local{ kDir[d].x * box.rect.halfSize.x, kDir[d].y * box.rect.halfSize.y };
                const Vector2 offset = Rotate2D(local, box.rect.rotation);
                box.pin[d] = Vector2{ box.rect.center.x + offset.x, box.rect.center.y + offset.y };
                box.normal[d] = Rotate2D(kDir[d], box.rect.rotation);
            }
            boxes.push_back(box);
        }
        auto findBox = [&](uint32_t id) -> const Box* {
            for (const auto& b : boxes) if (b.id == id) return &b;
            return nullptr;
        };

        // ベジェ曲線(ピンから外向きに出て、相手のピンへ入る)。当たり判定用に点列も返す
        auto bezier = [&](const ImVec2& p0, const ImVec2& n0, const ImVec2& p3, const ImVec2& n3, std::vector<ImVec2>* points) {
            const float dx = p3.x - p0.x, dy = p3.y - p0.y;
            const float reach = (std::clamp)(std::sqrt(dx * dx + dy * dy) * 0.4f, 30.0f, 160.0f);
            const ImVec2 p1(p0.x + n0.x * reach, p0.y + n0.y * reach);
            const ImVec2 p2(p3.x + n3.x * reach, p3.y + n3.y * reach);
            if (points) {
                points->clear();
                for (int i = 0; i <= 24; ++i) {
                    const float t = static_cast<float>(i) / 24.0f, u = 1.0f - t;
                    points->push_back(ImVec2(u * u * u * p0.x + 3 * u * u * t * p1.x + 3 * u * t * t * p2.x + t * t * t * p3.x,
                                             u * u * u * p0.y + 3 * u * u * t * p1.y + 3 * u * t * t * p2.y + t * t * t * p3.y));
                }
            }
            return std::make_pair(p1, p2);
        };
        auto arrowHead = [&](const ImVec2& tip, const ImVec2& from, ImU32 color) {
            const float lx = tip.x - from.x, ly = tip.y - from.y;
            const float len = std::sqrt(lx * lx + ly * ly);
            if (len < 0.5f) return;
            const float ux = lx / len, uy = ly / len;
            dl->AddTriangleFilled(tip, ImVec2(tip.x - ux * 11.0f - uy * 5.5f, tip.y - uy * 11.0f + ux * 5.5f),
                ImVec2(tip.x - ux * 11.0f + uy * 5.5f, tip.y - uy * 11.0f - ux * 5.5f), color);
        };

        // ---- ワイヤ(指定されたつながり)を描く。右クリックの当たり判定用に、点列を覚えておく ----
        struct Wire { uint32_t from, to; std::vector<ImVec2> points; };
        std::vector<Wire> wires;
        for (const Box& box : boxes) {
            // 同じ相手へのつながりは 1 本のワイヤにまとめる(乗っている方向を全部ラベルに出す)
            uint32_t targets[4];
            for (int d = 0; d < 4; ++d) targets[d] = navOf(box.id, d);
            for (int d = 0; d < 4; ++d) {
                const uint32_t to = targets[d];
                if (to == 0 || to == box.id) continue;
                bool first = true;
                for (int e = 0; e < d; ++e) if (targets[e] == to) first = false;
                if (!first) continue;
                const Box* target = findBox(to);
                if (!target) continue;
                // 出るピン: 乗っている方向のピンのうち相手に一番近いもの / 入るピン: 出るピンに一番近い相手のピン
                int outPin = d;
                float bestDistance = FLT_MAX;
                std::string label;
                for (int e = 0; e < 4; ++e) {
                    if (targets[e] != to) continue;
                    label += (label.empty() ? "" : " / ") + std::string(kNavNames[e]);
                    const float ddx = box.pin[e].x - target->rect.center.x, ddy = box.pin[e].y - target->rect.center.y;
                    const float distance = ddx * ddx + ddy * ddy;
                    if (distance < bestDistance) { bestDistance = distance; outPin = e; }
                }
                int inPin = 0;
                bestDistance = FLT_MAX;
                for (int e = 0; e < 4; ++e) {
                    const float ddx = target->pin[e].x - box.pin[outPin].x, ddy = target->pin[e].y - box.pin[outPin].y;
                    const float distance = ddx * ddx + ddy * ddy;
                    if (distance < bestDistance) { bestDistance = distance; inPin = e; }
                }
                Wire wire{ box.id, to, {} };
                const ImVec2 p0 = toScreen(box.pin[outPin]), p3 = toScreen(target->pin[inPin]);
                const auto controls = bezier(p0, ImVec2(box.normal[outPin].x, box.normal[outPin].y),
                    p3, ImVec2(target->normal[inPin].x, target->normal[inPin].y), &wire.points);
                const bool strong = box.id == selectedButton || (menuOpen && uiWire.menuFrom == box.id && uiWire.menuTo == to);
                const ImU32 color = strong ? IM_COL32(255, 210, 60, 255) : IM_COL32(255, 210, 60, 110);
                dl->AddBezierCubic(p0, controls.first, controls.second, p3, color, strong ? 2.5f : 1.5f);
                arrowHead(p3, controls.second, color);
                if (strong || boxes.size() <= 6) {
                    const ImVec2& mid = wire.points[wire.points.size() / 2];
                    const ImVec2 size = ImGui::CalcTextSize(label.c_str());
                    dl->AddRectFilled(ImVec2(mid.x - 3.0f, mid.y - 2.0f), ImVec2(mid.x + size.x + 3.0f, mid.y + size.y + 2.0f), IM_COL32(20, 20, 20, 190), 3.0f);
                    dl->AddText(mid, color, label.c_str());
                }
                wires.push_back(std::move(wire));
            }
        }

        // ---- 選んでいるボタンの、指定していない方向は「自動で移る先」を細い水色の線で見せる ----
        if (const Box* self = findBox(selectedButton)) {
            static const int kDX[4] = { 0, 0, -1, 1 };
            static const int kDY[4] = { -1, 1, 0, 0 };
            for (int d = 0; d < 4; ++d) {
                if (navOf(self->id, d) != 0) continue;
                const uint32_t target = manager_->FindUINavigation(self->id, kDX[d], kDY[d]);
                const Box* to = findBox(target);
                if (!to) continue;
                const ImVec2 from = toScreen(self->pin[d]), end = toScreen(to->rect.center);
                const ImU32 color = IM_COL32(90, 210, 255, 170);
                dl->AddLine(from, end, color, 1.0f);
                arrowHead(end, from, color);
                dl->AddText(ImVec2((from.x + end.x) * 0.5f + 4.0f, (from.y + end.y) * 0.5f - 14.0f), color, (std::string(kNavNames[d]) + " (auto)").c_str());
            }
        }

        // ---- ピン ----
        constexpr float kPinRadius = 5.0f;
        int hoveredPin = -1;
        uint32_t hoveredPinButton = 0;
        for (const Box& box : boxes) {
            for (int d = 0; d < 4; ++d) {
                const ImVec2 p = toScreen(box.pin[d]);
                const float ddx = mouse.x - p.x, ddy = mouse.y - p.y;
                const bool hover = !uiWire.dragging && ddx * ddx + ddy * ddy <= (kPinRadius + 4.0f) * (kPinRadius + 4.0f);
                if (hover) { hoveredPin = d; hoveredPinButton = box.id; }
                const bool active = uiWire.dragging && uiWire.from == box.id && uiWire.pin == d;
                const bool connected = navOf(box.id, d) != 0;
                const ImU32 fill = (hover || active) ? IM_COL32(255, 255, 255, 255)
                    : (connected ? IM_COL32(255, 210, 60, 255) : IM_COL32(70, 70, 80, 230));
                dl->AddCircleFilled(p, (hover || active) ? kPinRadius + 2.0f : kPinRadius, fill);
                dl->AddCircle(p, (hover || active) ? kPinRadius + 2.0f : kPinRadius, IM_COL32(255, 255, 255, 220), 0, 1.5f);
            }
        }
        if (hoveredPin >= 0) {
            ImGui::SetTooltip("%s: drag to another button = \"%s\" moves there", nameOf(hoveredPinButton).c_str(), kNavNames[hoveredPin]);
        }

        bool used = false;
        const bool overImage = view.IsMouseOverGameImage();

        // ---- ワイヤを引く ----
        if (!uiWire.dragging && hoveredPin >= 0 && overImage && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            uiWire.dragging = true;
            uiWire.from = hoveredPinButton;
            uiWire.pin = hoveredPin;
        }
        if (uiWire.dragging) {
            used = true;
            const Box* from = findBox(uiWire.from);
            // 離した所のボタン(文字などの子を掴んでも、そのボタン)
            uint32_t target = buttonOf(manager_->PickUI(mouseUI));
            if (target == uiWire.from || !findBox(target)) target = 0;
            if (from) {
                const ImVec2 p0 = toScreen(from->pin[uiWire.pin]);
                ImVec2 p3 = mouse, n3(0.0f, 0.0f);
                if (const Box* to = findBox(target)) {
                    // 相手の枠を光らせて、一番近いピンへ吸い付ける
                    int inPin = 0;
                    float best = FLT_MAX;
                    for (int e = 0; e < 4; ++e) {
                        const float ddx = to->pin[e].x - from->pin[uiWire.pin].x, ddy = to->pin[e].y - from->pin[uiWire.pin].y;
                        if (ddx * ddx + ddy * ddy < best) { best = ddx * ddx + ddy * ddy; inPin = e; }
                    }
                    p3 = toScreen(to->pin[inPin]);
                    n3 = ImVec2(to->normal[inPin].x, to->normal[inPin].y);
                    const Vector2 h = to->rect.halfSize;
                    ImVec2 c[4];
                    static const float sx[4] = { -1, 1, 1, -1 }, sy[4] = { -1, -1, 1, 1 };
                    for (int i = 0; i < 4; ++i) {
                        const Vector2 o = Rotate2D(Vector2{ sx[i] * h.x, sy[i] * h.y }, to->rect.rotation);
                        c[i] = toScreen(Vector2{ to->rect.center.x + o.x, to->rect.center.y + o.y });
                    }
                    dl->AddQuad(c[0], c[1], c[2], c[3], IM_COL32(255, 210, 60, 255), 3.0f);
                }
                const auto controls = bezier(p0, ImVec2(from->normal[uiWire.pin].x, from->normal[uiWire.pin].y), p3, n3, nullptr);
                dl->AddBezierCubic(p0, controls.first, controls.second, p3, IM_COL32(255, 255, 255, 230), 2.5f);
                arrowHead(p3, controls.second, IM_COL32(255, 255, 255, 230));
                const std::string hint = std::string(kNavNames[uiWire.pin]) + (target ? " -> " + nameOf(target) : std::string("  (drop on a button)"));
                dl->AddText(ImVec2(mouse.x + 14.0f, mouse.y + 4.0f), IM_COL32(255, 255, 255, 255), hint.c_str());
            }
            if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                if (target != 0 && from) setNav(uiWire.from, uiWire.pin, target);
                uiWire.dragging = false;
            } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsKeyPressed(ImGuiKey_Escape) || !from) {
                uiWire.dragging = false;    // やめる
            }
        }

        // ---- ワイヤを右クリック ----
        if (!uiWire.dragging && overImage && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            const Wire* hit = nullptr;
            float best = 7.0f * 7.0f;
            for (const Wire& wire : wires) {
                for (size_t i = 0; i + 1 < wire.points.size(); ++i) {
                    const ImVec2 a = wire.points[i], b = wire.points[i + 1];
                    const float vx = b.x - a.x, vy = b.y - a.y;
                    const float t = (std::clamp)(((mouse.x - a.x) * vx + (mouse.y - a.y) * vy) / (std::max)(vx * vx + vy * vy, 1e-4f), 0.0f, 1.0f);
                    const float px = a.x + vx * t - mouse.x, py = a.y + vy * t - mouse.y;
                    if (px * px + py * py < best) { best = px * px + py * py; hit = &wire; }
                }
            }
            if (hit) {
                uiWire.menuFrom = hit->from;
                uiWire.menuTo = hit->to;
                ImGui::OpenPopup("##ButtonWire");
                used = true;
            }
        }
        if (ImGui::BeginPopup("##ButtonWire")) {
            used = true;
            const uint32_t from = uiWire.menuFrom, to = uiWire.menuTo;
            ImGui::Text("%s  ->  %s", nameOf(from).c_str(), nameOf(to).c_str());
            ImGui::TextDisabled("Which input moves the selection here");
            ImGui::Separator();
            static const char* kInputs[4] = {
                "Up     (Up arrow / W / D-pad up / stick up)",
                "Down   (Down arrow / S / D-pad down / stick down)",
                "Left   (Left arrow / A / D-pad left / stick left)",
                "Right  (Right arrow / D / D-pad right / stick right)" };
            for (int d = 0; d < 4; ++d) {
                const uint32_t current = navOf(from, d);
                bool on = current == to;
                if (ImGui::Checkbox(kInputs[d], &on)) setNav(from, d, on ? to : 0u);
                // 別のボタンへ行っていた方向を付け替えるときは、どこから外れるかを見せる
                if (!on && current != 0 && ImGui::IsItemHovered()) ImGui::SetTooltip("Now goes to \"%s\" (will be replaced)", nameOf(current).c_str());
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Make it two-way (add the opposite wire)")) {
                // 逆向き: こちらのワイヤの方向の反対(右 → 左 など)で、相手からこちらへ
                for (int d = 0; d < 4; ++d) if (navOf(from, d) == to) setNav(to, kOppositeDirection[d], from);
            }
            if (ImGui::MenuItem("Delete wire")) {
                for (int d = 0; d < 4; ++d) if (navOf(from, d) == to) setNav(from, d, 0u);
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }

        if (hoveredPin >= 0) used = true;   // ピンの上では、部品の選択・移動をしない
        return used;
    }

    // ---------------- Explorer からの取り込み ----------------
    void SceneEditor::ImportFiles(const std::vector<fs::path>& files) {
        std::error_code ec;
        fs::create_directories(importDir_, ec);

        for (const auto& src : files) {
            if (fs::is_directory(src, ec)) {
                fs::copy(src, importDir_ / src.filename(),
                    fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
                continue;
            }
            fs::copy_file(src, importDir_ / src.filename(), fs::copy_options::skip_existing, ec);
            if (Lower(src.extension().string()) == ".obj") ImportObjDependencies(src);
            if (Lower(src.extension().string()) == ".gltf") ImportGltfDependencies(src);
            if (Lower(src.extension().string()) == ".fbx") {
                // FBX と同じ場所の「<名前>.fbm」(埋め込みテクスチャ)と textures フォルダも一緒に取り込む
                for (const fs::path& extra : { src.parent_path() / (src.stem().string() + ".fbm"), src.parent_path() / "textures" }) {
                    if (fs::is_directory(extra, ec)) {
                        fs::copy(extra, importDir_ / extra.filename(), fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
                    }
                }
            }
        }
        ++importSerial_;   // Project ウィンドウにリフレッシュを促す
    }

    // glTF (.gltf) が参照するバッファ (.bin) と画像を、元のフォルダから一緒にコピー (data: で埋め込まれている物は不要)
    void SceneEditor::ImportGltfDependencies(const fs::path& srcGltf) {
        std::error_code ec;
        std::ifstream file(srcGltf);
        if (!file.is_open()) return;
        const nlohmann::json root = nlohmann::json::parse(file, nullptr, false);
        if (root.is_discarded()) return;
        for (const char* key : { "buffers", "images" }) {
            if (!root.contains(key) || !root[key].is_array()) continue;
            for (const auto& entry : root[key]) {
                const std::string uri = entry.value("uri", std::string());
                if (uri.empty() || uri.rfind("data:", 0) == 0) continue;
                const fs::path relative(std::u8string(uri.begin(), uri.end()));
                const fs::path from = srcGltf.parent_path() / relative;
                const fs::path to = importDir_ / relative;
                if (!fs::exists(from, ec)) continue;
                if (to.has_parent_path()) fs::create_directories(to.parent_path(), ec);
                fs::copy_file(from, to, fs::copy_options::skip_existing, ec);
            }
        }
    }

    // obj が参照する mtl と、mtl が参照するテクスチャ(map_Kd)を元フォルダから一緒にコピー
    void SceneEditor::ImportObjDependencies(const fs::path& srcObj) {
        std::error_code ec;
        const fs::path srcDir = srcObj.parent_path();

        auto copyRel = [&](const std::string& rel) {
            if (rel.empty()) return;
            fs::path from = srcDir / rel;
            fs::path to = importDir_ / rel;
            if (!fs::exists(from, ec)) return;
            if (to.has_parent_path()) fs::create_directories(to.parent_path(), ec);
            fs::copy_file(from, to, fs::copy_options::skip_existing, ec);
            };

        std::ifstream obj(srcObj);
        std::string line;
        while (std::getline(obj, line)) {
            std::istringstream s(line);
            std::string id;
            s >> id;
            if (id != "mtllib") continue;
            std::string mtl;
            s >> mtl;
            copyRel(mtl);

            std::ifstream mf(srcDir / mtl);
            std::string ml;
            while (std::getline(mf, ml)) {
                std::istringstream ms(ml);
                std::string mid;
                ms >> mid;
                if (mid != "map_Kd") continue;
                std::string tok, tex;
                while (ms >> tok) {
                    if (tok == "-o" || tok == "-s") { float a, b, c; ms >> a >> b >> c; } else tex = tok;
                }
                copyRel(tex);
            }
        }
    }

    // ============================================================
    // Hierarchy
    // ============================================================
    void HierarchyWindow::Draw() {
        if (!ImGui::Begin(GetName(), &isOpen_)) { ImGui::End(); return; }
        auto* ed = SceneEditor::GetInstance();
        if (!ed->HasScene()) {
            ImGui::TextDisabled("No scene data");
            ImGui::End();
            return;
        }
        SceneData* data = ed->GetData();

        // 「+」: オブジェクトの追加メニュー(Play 中は追加しても Stop で消えるので押せなくする)
        ImGui::BeginDisabled(ed->IsPlaying());
        if (ImGui::Button(" + ")) ImGui::OpenPopup("AddObjectPopup");
        ImGui::EndDisabled();
        if (ImGui::BeginPopup("AddObjectPopup")) {
            ImGui::TextDisabled("UI");
            if (ImGui::MenuItem("UI")) ed->AddCanvas();
            if (ImGui::MenuItem("Image")) ed->AddUIElement("Image");
            if (ImGui::MenuItem("Text")) ed->AddUIElement("Text");
            if (ImGui::MenuItem("Button")) ed->AddUIElement("Button");
            if (ImGui::MenuItem("Gauge")) ed->AddUIElement("Gauge");
            ImGui::Separator();
            ImGui::TextDisabled("画面 (状況に応じて出る UI)");
            if (ImGui::MenuItem("Pause Menu")) ed->AddScreen(true);
            if (ImGui::MenuItem("Screen")) ed->AddScreen(false);
            ImGui::Separator();
            ImGui::TextDisabled("3D");
            // 形を選ぶウィンドウ (プレビュー付き) を開く
            if (ImGui::MenuItem("Primitive...")) PrimitiveWindow::GetInstance()->Open();
            if (ImGui::MenuItem("Empty")) ed->AddPrimitive("Empty");
            if (ImGui::BeginMenu("PBR Sphere")) {
                // なめらかな球 + Material (PBR) のプリセット。質感の確認用
                for (const std::string& preset : MaterialPresets()) {
                    if (preset == "-") continue;
                    if (!ImGui::MenuItem(preset.c_str())) continue;
                    PrimitiveMesh::Spec spec = PrimitiveMesh::MakeDefault("Sphere");
                    spec.values["segments"] = 64.0f;
                    spec.values["rings"] = 32.0f;
                    PrimitiveMesh::Validate(spec);
                    const uint32_t id = ed->AddPrimitiveModel("PBR Sphere", PrimitiveMesh::ToPath(spec));
                    if (SceneObjectData* o = ed->GetData() ? ed->GetData()->Find(id) : nullptr) {
                        MaterialSettings settings;
                        ApplyMaterialPreset(preset, settings);
                        JsonWriteVisitor writer;
                        ReflectMaterialSettings(writer, settings);
                        ComponentData cd;
                        cd.type = "Material";
                        cd.params = writer.Result();
                        o->components.push_back(cd);
                    }
                }
                ImGui::EndMenu();
            }
            ImGui::Separator();
            ImGui::TextDisabled("Light");
            if (ImGui::MenuItem("Point Light")) {
                // 空のオブジェクト + PointLight コンポーネント (位置がライトの位置になる)
                if (SceneData* d = ed->GetData(); d && !ed->IsPlaying()) {
                    const uint32_t id = d->AddNamed("Point Light", "", Vector3{ 0.0f, 2.0f, 0.0f });
                    if (SceneObjectData* o = d->Find(id)) {
                        PointLightSettings settings;
                        JsonWriteVisitor writer;
                        ReflectPointLightSettings(writer, settings);
                        ComponentData cd;
                        cd.type = "PointLight";
                        cd.params = writer.Result();
                        o->components.push_back(cd);
                    }
                    d->dirty = true;
                    ed->Select(id);
                }
            }
            if (ImGui::MenuItem("Spot Light")) {
                // 空のオブジェクト + SpotLight コンポーネント (位置がライトの位置、オブジェクトの回転で向きが変わる。初めは真下向き)
                if (SceneData* d = ed->GetData(); d && !ed->IsPlaying()) {
                    const uint32_t id = d->AddNamed("Spot Light", "", Vector3{ 0.0f, 3.0f, 0.0f });
                    if (SceneObjectData* o = d->Find(id)) {
                        SpotLightSettings settings;
                        JsonWriteVisitor writer;
                        ReflectSpotLightSettings(writer, settings);
                        ComponentData cd;
                        cd.type = "SpotLight";
                        cd.params = writer.Result();
                        o->components.push_back(cd);
                    }
                    d->dirty = true;
                    ed->Select(id);
                }
            }
            ImGui::Separator();
            ImGui::TextDisabled("Particle");
            if (ImGui::BeginMenu("Particle Emitter")) {
                for (const std::string& p : ParticleEditing::EmitterPresets()) if (ImGui::MenuItem(p.c_str())) ParticleEditing::CreateEmitter(p);
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Particle Field")) {
                for (const std::string& p : ParticleEditing::FieldPresets()) if (ImGui::MenuItem(p.c_str())) ParticleEditing::CreateField(p);
                ImGui::EndMenu();
            }
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        // (Play / 一時停止 / Stop は Game View の上部のボタン)
        if (ImGui::Button(data->dirty ? "Save*" : "Save")) ed->Save();
        ImGui::SameLine();
        if (ImGui::Button("Duplicate")) ed->DuplicateSelected();
        ImGui::SameLine();
        if (ImGui::Button("Delete")) ed->DeleteSelected();

        // 選択中のオブジェクトを、同じ親の兄弟の中で上 / 下へ動かす
        ImGui::BeginDisabled(ed->IsPlaying() || ed->GetSelected() == 0);
        if (ImGui::Button("Up")) data->MoveAmongSiblings(ed->GetSelected(), -1);
        ImGui::SameLine();
        if (ImGui::Button("Down")) data->MoveAmongSiblings(ed->GetSelected(), 1);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("並び順 (UI は下にあるほど手前)");

        // ---- 画面(UIScreen)の一覧: どの画面を Game View に出して編集するかを選ぶ ----
        std::vector<const SceneObjectData*> screens;
        for (const auto& o : data->objects) if (HasComponentData(o, "UIScreen")) screens.push_back(&o);
        if (!screens.empty() && ImGui::CollapsingHeader("Screens (状況に応じて出る画面)", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::BeginDisabled(ed->IsPlaying());
            if (ImGui::SmallButton("全部隠す")) ed->SoloScreen(0);
            ImGui::SameLine();
            ImGui::TextDisabled("「見る」にした画面だけ Game View に出る (ゲームには影響しない)");
            for (const SceneObjectData* s : screens) {
                ImGui::PushID(static_cast<int>(s->id));
                std::string mode = "Overlay";
                bool startOpen = false;
                for (const auto& cd : s->components) {
                    if (cd.type != "UIScreen") continue;
                    if (cd.params.contains("mode") && cd.params["mode"].is_string()) mode = cd.params["mode"].get<std::string>();
                    if (cd.params.contains("startOpen") && cd.params["startOpen"].is_boolean()) startOpen = cd.params["startOpen"].get<bool>();
                }
                bool show = startOpen || ed->IsScreenPreviewed(s->id);
                ImGui::BeginDisabled(startOpen);    // 最初から開いている画面は、いつも見えている
                if (ImGui::Checkbox("見る", &show)) ed->SetScreenPreview(s->id, show);
                ImGui::EndDisabled();
                ImGui::SameLine();
                if (ImGui::SmallButton("これだけ")) { ed->SoloScreen(s->id); ed->Select(s->id); }
                ImGui::SameLine();
                if (ImGui::Selectable(s->name.c_str(), s->id == ed->GetSelected(), 0, ImVec2(160.0f, 0.0f))) ed->Select(s->id);
                ImGui::SameLine();
                ImGui::TextDisabled("%s%s", mode == "Pause" ? "ポーズ(ゲームを止める)" : "重ねて表示", startOpen ? " / 最初から開く" : "");
                ImGui::PopID();
            }
            ImGui::EndDisabled();
        }
        ImGui::Separator();

        // 親子をインデントで表示(親が見つからないオブジェクトはルート扱い)
        // 画像を UI のオブジェクトへドロップすると、その子の UIImage になる。
        // 描画中に objects を増やすと走査が壊れるので、ここでは覚えるだけにして最後に追加する
        uint32_t dropParent = 0;
        std::string dropTexture;
        // 右クリックメニューの描画順の変更も、走査が終わってから反映する
        uint32_t orderTarget = 0;
        DrawOrder orderRequest = DrawOrder::None;

        // 親 → 子の一覧 (ヒエラルキーの順)
        std::unordered_map<uint32_t, std::vector<const SceneObjectData*>> childrenOf;
        for (const auto& o : data->objects) {
            if (o.parentId != 0 && o.parentId != o.id && data->Find(o.parentId)) childrenOf[o.parentId].push_back(&o);
        }
        // 選んだ物が閉じた親の中にあるときは、選んだ瞬間だけ親を開いて見せる (シーンのビューで選んだときなど)
        static uint32_t revealedSelection = 0;
        const uint32_t selectedId = ed->GetSelected();
        const bool revealSelection = selectedId != 0 && selectedId != revealedSelection;

        // 子があるオブジェクトは ▶ で開いたり閉じたりできる。子が多い物 (DemoField のマスなど) は最初は閉じておく
        std::function<void(const SceneObjectData&, int)> drawNode = [&](const SceneObjectData& o, int depth) {
            char label[160];
            // 画面(UIScreen)は目印を付ける
            std::snprintf(label, sizeof(label), "%s%s##%u", o.name.c_str(), HasComponentData(o, "UIScreen") ? "  [画面]" : "", o.id);
            const auto found = childrenOf.find(o.id);
            const bool hasChildren = found != childrenOf.end() && !found->second.empty();
            ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanAvailWidth |
                ImGuiTreeNodeFlags_FramePadding;
            if (!hasChildren) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_Bullet;
            if (o.id == selectedId) flags |= ImGuiTreeNodeFlags_Selected;
            if (hasChildren) {
                ImGui::SetNextItemOpen(found->second.size() <= 16, ImGuiCond_Once);
                if (revealSelection && data->IsDescendant(selectedId, o.id)) ImGui::SetNextItemOpen(true);
            }
            // 無効(非表示)のオブジェクトは薄く表示する
            const bool dimmed = !data->IsActiveInHierarchy(o);
            if (dimmed) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.0f, 1.0f));
            const bool open = ImGui::TreeNodeEx(label, flags);
            ImGui::PopStyleVar();
            if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) ed->Select(o.id);
            if (dimmed) ImGui::PopStyleColor();
            // UI は右クリックで描画順を変えられる
            if (!ed->IsPlaying() && IsUIObject(*data, o) && ImGui::BeginPopupContextItem()) {
                ImGui::TextDisabled("描画順");
                const DrawOrder order = DrawOrderMenuItems();
                if (order != DrawOrder::None) { orderTarget = o.id; orderRequest = order; }
                ImGui::EndPopup();
            }
            if (!ed->IsPlaying() && ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(ImGuiPropertyVisitor::kTexturePayload)) {
                    dropParent = o.id;
                    dropTexture = static_cast<const char*>(p->Data);
                }
                ImGui::EndDragDropTarget();
            }
            if (hasChildren && open) {
                if (depth < 32) {
                    for (const SceneObjectData* child : found->second) drawNode(*child, depth + 1);
                }
                ImGui::TreePop();
            }
            };
        for (const auto& o : data->objects) {
            if (o.parentId == 0 || !data->Find(o.parentId)) drawNode(o, 0);
        }
        if (revealSelection) revealedSelection = selectedId;

        if (orderTarget != 0) ApplyDrawOrder(*data, orderTarget, orderRequest);

        if (dropParent != 0) {
            const SceneObjectData* parent = data->Find(dropParent);
            if (parent && IsUIObject(*data, *parent)) {
                // 親の中心に置く
                const Vector3 center = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, ComputeWorldMatrix(*data, *parent));
                const bool wholeScreen = HasComponentData(*parent, "UICanvas") && !HasComponentData(*parent, "UIImage");
                ed->AddUIImageFromFile(dropTexture, dropParent, wholeScreen
                    ? Vector3{ UIPlatform::kReferenceWidth * 0.5f, UIPlatform::kReferenceHeight * 0.5f, 0.0f } : center);
            } else {
                // UI でない物に落とした: UI(UICanvas)の直下、画面の中央に置く
                ed->AddUIImageFromFile(dropTexture, ed->EnsureCanvas(),
                    Vector3{ UIPlatform::kReferenceWidth * 0.5f, UIPlatform::kReferenceHeight * 0.5f, 0.0f });
            }
        }
        ImGui::End();
    }

    // ============================================================
    // Inspector
    // ============================================================
    void InspectorWindow::Draw() {
        if (!ImGui::Begin(GetName(), &isOpen_)) { ImGui::End(); return; }
        auto* ed = SceneEditor::GetInstance();
        SceneData* data = ed->GetData();
        if (data) {
            ImGui::TextUnformatted("Scene Lighting");
            ImGui::TextDisabled("Applies to models placed from the Project window too.");
            bool lightingChanged = false;
            lightingChanged |= ImGui::Checkbox("Directional light", &data->lighting.enabled);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Off: the sun light is removed and only Point / Spot lights light the scene.\nMin brightness still works as ambient light (set it to 0 for full darkness).");
            ImGui::BeginDisabled(!data->lighting.enabled);
            lightingChanged |= ImGui::SliderFloat3("Light direction", &data->lighting.direction.x, -1.0f, 1.0f);
            lightingChanged |= ImGui::ColorEdit4("Light color", &data->lighting.color.x);
            lightingChanged |= ImGui::SliderFloat("Light intensity", &data->lighting.intensity, 0.0f, 10.0f);
            ImGui::EndDisabled();
            const char* lightingModes[] = { "Lambert", "Half-Lambert", "Unlit" };
            lightingChanged |= ImGui::Combo("Lighting mode", &data->lighting.mode, lightingModes, 3);
            lightingChanged |= ImGui::SliderFloat("Min brightness", &data->lighting.minBrightness, 0.0f, 1.0f);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("World minimum brightness. Faces the light never reaches keep this much of their color.");
            // 鏡面反射 (フォンの反射モデル)。光と視線の向きでハイライトが出て、金属やプラスチックのような光沢になる
            const char* specularModes[] = { "None", "Phong", "Blinn-Phong" };
            lightingChanged |= ImGui::Combo("Specular", &data->lighting.specularMode, specularModes, 3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Phong: highlight from the reflected light and view direction.\nBlinn-Phong: uses the half vector between light and view (closer to real materials).");
            ImGui::BeginDisabled(data->lighting.specularMode == 0);
            if (ImGui::DragFloat("Shininess", &data->lighting.shininess, 0.5f, 1.0f, 512.0f, "%.1f")) {
                data->lighting.shininess = (std::max)(data->lighting.shininess, 1.0f);
                lightingChanged = true;
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Larger = smaller, sharper highlight. Used by models whose material shininess is 0.");
            ImGui::EndDisabled();
            if (Vector3::Length(data->lighting.direction) <= 0.001f) {
                ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.2f, 1.0f), "Direction cannot be zero; a default direction is used.");
            }
            // ボクセル (シーン全体) : 全部のモデルを立方体のドットにして、ライト・影もドットにする
            if (ImGui::CollapsingHeader("Voxel (シーン全体をドットに)")) {
                lightingChanged |= ImGui::Checkbox("全部のモデルをドットにする", &data->lighting.voxelEnabled);
                ImGui::BeginDisabled(!data->lighting.voxelEnabled);
                if (ImGui::DragFloat("ドットの大きさ", &data->lighting.voxelSize, 0.005f, 0.02f, 4.0f, "%.3f")) {
                    data->lighting.voxelSize = (std::max)(data->lighting.voxelSize, 0.01f);
                    lightingChanged = true;
                }
                lightingChanged |= ImGui::SliderFloat("しきい値", &data->lighting.voxelThreshold, 0.0f, 1.0f);
                lightingChanged |= ImGui::Checkbox("ライト・影もドットにする", &data->lighting.voxelLighting);
                ImGui::EndDisabled();
                ImGui::TextDisabled("ドットの大きさはワールドの長さ。Voxelize の付いた物はそちらの設定で作る");
                ImGui::TextDisabled("ボーン付き (アニメーション) と UI の中の物は、形はそのまま (ライトだけドット)");
                ImGui::TextDisabled("いじった後、手を止めて少したってから作り直します (Console に時間)");
            }
            if (lightingChanged) data->dirty = true;

            // ---- 環境 (IBL)・背景・画作り : PBR (Material コンポーネント) の物とスカイボックスに効く ----
            if (ImGui::CollapsingHeader("Environment / Post (PBR)")) {
                SceneEnvironmentData& env = data->environment;
                bool envChanged = false;
                ImGui::TextDisabled("Affects objects with a Material component, and the Skybox.");

                ImGui::SeparatorText("Environment (reflections / ambient)");
                const char* sources[] = { "Procedural", "HDRI" };
                int source = env.source == "HDRI" ? 1 : 0;
                if (ImGui::Combo("Source", &source, sources, 2)) { env.source = sources[source]; envChanged = true; }
                ImGui::SetItemTooltip("Procedural : 空の色から作る\nHDRI : パノラマ画像 (正距円筒図法、横 2 : 縦 1) から作る。.hdr がおすすめ (明るさの幅が広く、金属の映り込みがきれい)");
                if (source == 1) {
                    ImGuiPropertyVisitor picker;
                    picker.Asset("HDRI", env.hdri, ".hdr;.dds;.png;.jpg;.jpeg");
                    envChanged |= picker.Changed();
                    if (env.hdri.empty()) ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.2f, 1.0f), "Choose a panorama (resources/...). Procedural sky is used until then.");
                } else {
                    envChanged |= ImGui::ColorEdit3("Sky (zenith)", &env.skyZenith.x);
                    envChanged |= ImGui::ColorEdit3("Sky (horizon)", &env.skyHorizon.x);
                    envChanged |= ImGui::ColorEdit3("Ground", &env.ground.x);
                    envChanged |= ImGui::Checkbox("Sun in sky", &env.sunInSky);
                    ImGui::SetItemTooltip("平行光源の向き・色で、空に太陽を描く (金属に太陽が映り込む)。平行光源がオフなら出ない");
                    ImGui::BeginDisabled(!env.sunInSky);
                    envChanged |= ImGui::SliderFloat("Sun size", &env.sunSize, 0.2f, 10.0f, "%.1f deg");
                    envChanged |= ImGui::DragFloat("Sun intensity", &env.sunIntensity, 0.5f, 0.0f, 500.0f, "%.1f");
                    ImGui::EndDisabled();
                }
                envChanged |= ImGui::SliderFloat("Ambient intensity", &env.diffuseIntensity, 0.0f, 4.0f, "%.2f");
                ImGui::SetItemTooltip("環境光 (周りの景色から来る、柔らかい光) の強さ");
                envChanged |= ImGui::SliderFloat("Reflection intensity", &env.specularIntensity, 0.0f, 4.0f, "%.2f");
                ImGui::SetItemTooltip("環境の映り込みの強さ (金属・ツルツルの物ほどよく映る)");
                envChanged |= ImGui::SliderFloat("Rotation", &env.rotation, -180.0f, 180.0f, "%.0f deg");
                const Environment& environment = Environment::Get();
                if (!environment.GetError().empty()) {
                    ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.3f, 1.0f), "%s", environment.GetError().c_str());
                } else if (environment.IsBaking()) {
                    ImGui::TextDisabled("Baking environment...");
                } else if (environment.GetLastBakeSeconds() > 0.0f) {
                    ImGui::TextDisabled("Environment baked (%.2f s)", environment.GetLastBakeSeconds());
                }

                ImGui::SeparatorText("Background");
                const char* backgrounds[] = { "Color", "Skybox" };
                int background = env.background == "Skybox" ? 1 : 0;
                if (ImGui::Combo("Background", &background, backgrounds, 2)) { env.background = backgrounds[background]; envChanged = true; }
                ImGui::SetItemTooltip("Color : 今まで通り (画面のクリア色)\nSkybox : 環境 (空 / HDRI) をそのまま背景に描く");
                ImGui::BeginDisabled(background != 1);
                envChanged |= ImGui::SliderFloat("Skybox intensity", &env.skyboxIntensity, 0.0f, 4.0f, "%.2f");
                envChanged |= ImGui::SliderFloat("Skybox blur", &env.skyboxBlur, 0.0f, 1.0f, "%.2f");
                ImGui::EndDisabled();

                ImGui::SeparatorText("Post (exposure / tonemap)");
                envChanged |= ImGui::SliderFloat("Exposure (EV)", &env.exposure, -5.0f, 5.0f, "%.2f");
                ImGui::SetItemTooltip("明るさ。+1 で 2 倍、-1 で半分。\nPost Processing が有効なら、シーンの 3D の物すべてに掛かる (無効なら PBR の物とスカイボックスだけ)");
                const char* tonemaps[] = { "None", "ACES", "Neutral", "Reinhard" };
                int tonemap = 0;
                for (int i = 0; i < 4; ++i) if (env.tonemap == tonemaps[i]) tonemap = i;
                if (ImGui::Combo("Tonemap", &tonemap, tonemaps, 4)) { env.tonemap = tonemaps[tonemap]; envChanged = true; }
                ImGui::SetItemTooltip("明るすぎる所を白飛びさせずに収める方法\nACES : 映画のようなコントラスト (RE ENGINE などの実写寄りの画作り)\nNeutral : 色味をほとんど変えない (素材・製品の見た目)\nReinhard : 柔らかく、全体が少し眠くなる");
                if (envChanged) data->dirty = true;
            }

            // ---- ポストプロセス (HDR + ブルーム + 色の調整) ----
            if (ImGui::CollapsingHeader("Post Processing (HDR / Bloom / Color)")) {
                ScenePostProcessData& pp = data->postProcess;
                bool ppChanged = false;
                ppChanged |= ImGui::Checkbox("Enable post processing", &pp.enabled);
                ImGui::SetItemTooltip("シーンに置いた 3D の物を HDR (1 を超える明るさ) で描き、ブルーム・色の調整をしてから画面に出す。\n"
                    "有効な間は、Environment の Exposure / Tonemap が PBR 以外の物にも掛かる。UI・パーティクル・半透明の物には掛からない");
                ImGui::BeginDisabled(!pp.enabled);
                ImGui::SeparatorText("Bloom");
                ppChanged |= ImGui::Checkbox("Bloom", &pp.bloom);
                ImGui::BeginDisabled(!pp.bloom);
                ppChanged |= ImGui::SliderFloat("Intensity##bloom", &pp.bloomIntensity, 0.0f, 3.0f, "%.2f");
                ppChanged |= ImGui::SliderFloat("Threshold", &pp.bloomThreshold, 0.0f, 4.0f, "%.2f");
                ImGui::SetItemTooltip("この明るさより明るい所がにじむ。1 = 真っ白より明るい所だけ (光る物・太陽の映り込みなど)");
                ppChanged |= ImGui::SliderFloat("Soft knee", &pp.bloomSoftKnee, 0.0f, 1.0f, "%.2f");
                ppChanged |= ImGui::SliderFloat("Scatter", &pp.bloomScatter, 0.0f, 1.0f, "%.2f");
                ImGui::SetItemTooltip("にじみの広がり。大きいほど遠くまでふわっと広がる");
                ppChanged |= ImGui::ColorEdit3("Tint##bloom", &pp.bloomTint.x);
                ImGui::EndDisabled();
                ImGui::SeparatorText("Color grading");
                ppChanged |= ImGui::SliderFloat("Temperature", &pp.temperature, -1.0f, 1.0f, "%.2f");
                ImGui::SetItemTooltip("- : 青っぽく (冷たい) / + : 黄色っぽく (暖かい)");
                ppChanged |= ImGui::SliderFloat("Tint##grading", &pp.tint, -1.0f, 1.0f, "%.2f");
                ImGui::SetItemTooltip("- : 緑っぽく / + : マゼンタっぽく");
                ppChanged |= ImGui::SliderFloat("Contrast", &pp.contrast, -1.0f, 1.0f, "%.2f");
                ppChanged |= ImGui::SliderFloat("Saturation", &pp.saturation, -1.0f, 1.0f, "%.2f");
                ppChanged |= ImGui::ColorEdit3("Color filter", &pp.colorFilter.x);
                ppChanged |= ImGui::DragFloat3("Lift (shadows)", &pp.lift.x, 0.002f, -0.5f, 0.5f, "%.3f");
                ImGui::SetItemTooltip("暗い所に足す色。例 : (0, 0.02, 0.04) で影が少し青緑に (映画っぽい色味)");
                ppChanged |= ImGui::DragFloat3("Gamma (midtones)", &pp.gamma.x, 0.005f, 0.2f, 3.0f, "%.3f");
                ImGui::SetItemTooltip("中間の明るさ。1 より大きいと明るく、小さいと暗く");
                ppChanged |= ImGui::DragFloat3("Gain (highlights)", &pp.gain.x, 0.005f, 0.0f, 3.0f, "%.3f");
                ImGui::SetItemTooltip("明るい所に掛ける色。例 : (1.05, 1.0, 0.95) で明るい所を少し暖かく");
                ImGui::SeparatorText("Finish");
                ppChanged |= ImGui::SliderFloat("Vignette", &pp.vignetteIntensity, 0.0f, 1.0f, "%.2f");
                ppChanged |= ImGui::SliderFloat("Vignette smoothness", &pp.vignetteSmoothness, 0.0f, 1.0f, "%.2f");
                ppChanged |= ImGui::SliderFloat("Film grain", &pp.grain, 0.0f, 1.0f, "%.2f");
                if (ImGui::Button("Reset color grading")) {
                    const ScenePostProcessData defaults;
                    pp.temperature = defaults.temperature; pp.tint = defaults.tint;
                    pp.contrast = defaults.contrast; pp.saturation = defaults.saturation;
                    pp.colorFilter = defaults.colorFilter;
                    pp.lift = defaults.lift; pp.gamma = defaults.gamma; pp.gain = defaults.gain;
                    pp.vignetteIntensity = defaults.vignetteIntensity; pp.vignetteSmoothness = defaults.vignetteSmoothness;
                    pp.grain = defaults.grain;
                    ppChanged = true;
                }
                ImGui::EndDisabled();
                if (ppChanged) data->dirty = true;
            }

            // ---- 平行光源の影 (シャドウマップ) ----
            if (ImGui::CollapsingHeader("Shadows")) {
                SceneShadowData& sh = data->shadows;
                bool shadowChanged = false;
                shadowChanged |= ImGui::Checkbox("Enable shadows", &sh.enabled);
                ImGui::SetItemTooltip("影のマスタースイッチ。オブジェクトごとの Cast / Receive Shadows は Inspector の Active の下。\n"
                    "ポイントライト・スポットライトの影は、ライトのコンポーネントの shadows をオンにする");
                ImGui::BeginDisabled(!sh.enabled);
                shadowChanged |= ImGui::SliderFloat("Strength", &sh.strength, 0.0f, 1.0f, "%.2f");
                shadowChanged |= ImGui::SliderFloat("Softness", &sh.softness, 0.0f, 8.0f, "%.1f");
                ImGui::SetItemTooltip("影のふちのぼかし (平行光源・ポイント・スポット共通。濃さも共通)");
                ImGui::SeparatorText("Directional light");
                shadowChanged |= ImGui::Checkbox("Directional shadows", &sh.directional);
                ImGui::BeginDisabled(!sh.directional);
                const char* resolutions[] = { "1024", "2048", "4096" };
                int resolution = sh.resolution <= 1024 ? 0 : (sh.resolution <= 2048 ? 1 : 2);
                if (ImGui::Combo("Resolution", &resolution, resolutions, 3)) { sh.resolution = 1024 << resolution; shadowChanged = true; }
                ImGui::SetItemTooltip("シャドウマップの大きさ。大きいほど影がくっきりするが、重くなる");
                shadowChanged |= ImGui::DragFloat("Distance", &sh.distance, 0.5f, 1.0f, 1000.0f, "%.1f");
                ImGui::SetItemTooltip("カメラの前のどこまで影を出すか。狭いほど影がくっきりする (範囲の端では影が薄れて消える)");
                shadowChanged |= ImGui::DragFloat("Depth bias", &sh.depthBias, 0.0001f, 0.0f, 0.05f, "%.4f");
                ImGui::SetItemTooltip("面に縞模様 (シャドウアクネ) が出たら上げる。上げすぎると影が物から離れて浮く");
                shadowChanged |= ImGui::DragFloat("Normal bias", &sh.normalBias, 0.05f, 0.0f, 10.0f, "%.2f");
                ImGui::SetItemTooltip("斜めの面の縞模様を防ぐ (シャドウマップのピクセル数)");
                ImGui::EndDisabled();
                ImGui::SeparatorText("Point / Spot lights");
                ImGui::TextDisabled("Turn on 'shadows' in a PointLight / SpotLight component (up to 4 each).");
                const char* spotResolutions[] = { "512", "1024", "2048" };
                int spotResolution = sh.spotResolution <= 512 ? 0 : (sh.spotResolution <= 1024 ? 1 : 2);
                if (ImGui::Combo("Spot resolution", &spotResolution, spotResolutions, 3)) { sh.spotResolution = 512 << spotResolution; shadowChanged = true; }
                const char* pointResolutions[] = { "256", "512", "1024" };
                int pointResolution = sh.pointResolution <= 256 ? 0 : (sh.pointResolution <= 512 ? 1 : 2);
                if (ImGui::Combo("Point resolution", &pointResolution, pointResolutions, 3)) { sh.pointResolution = 256 << pointResolution; shadowChanged = true; }
                ImGui::SetItemTooltip("ポイントライトは 6 方向 (キューブ) に描くので、スポットライトより重い");
                shadowChanged |= ImGui::DragFloat("Local depth bias", &sh.localDepthBias, 0.00005f, 0.0f, 0.05f, "%.5f");
                ImGui::SetItemTooltip("ポイント / スポットの影で、面に縞模様が出たら上げる");
                shadowChanged |= ImGui::DragFloat("Local normal bias", &sh.localNormalBias, 0.05f, 0.0f, 10.0f, "%.2f");
                ImGui::EndDisabled();
                if (shadowChanged) data->dirty = true;
            }
            ImGui::Separator();
        }
        SceneObjectData* obj = data ? data->Find(ed->GetSelected()) : nullptr;
        if (!obj) {
            ImGui::TextDisabled("Nothing selected");
            ImGui::End();
            return;
        }

        bool changed = false;
        char buf[128];
        std::snprintf(buf, sizeof(buf), "%s", obj->name.c_str());
        if (ImGui::InputText("Name", buf, sizeof(buf))) { obj->name = buf; changed = true; }

        char tagBuf[64];
        std::snprintf(tagBuf, sizeof(tagBuf), "%s", obj->tag.c_str());
        if (ImGui::InputText("Tag", tagBuf, sizeof(tagBuf))) { obj->tag = tagBuf; changed = true; }
        changed |= ImGui::Checkbox("Active", &obj->active);
        if (!obj->modelPath.empty()) {
            // 影 (シーンの Shadows が有効なとき)
            changed |= ImGui::Checkbox("Cast Shadows", &obj->castShadows);
            ImGui::SameLine();
            changed |= ImGui::Checkbox("Receive Shadows", &obj->receiveShadows);
        }
        if (PrimitiveMesh::IsPrimitivePath(obj->modelPath)) {
            // プリミティブ : 形の設定 (半径・大きさ・分割数など)。変えると modelPath が変わり、形を作り直す
            PrimitiveMesh::Spec spec;
            if (PrimitiveMesh::Parse(obj->modelPath, spec)) {
                const PrimitiveMesh::TypeDef* def = PrimitiveMesh::FindType(spec.type);
                if (ImGui::CollapsingHeader((std::string("Primitive : ") + (def ? def->label : spec.type.c_str())).c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
                    bool primitiveChanged = PrimitiveWindow::DrawShapeParameters(spec);
                    ImGui::SeparatorText("見た目 (テクスチャ・半透明)");
                    primitiveChanged |= PrimitiveWindow::DrawMaterialParameters(spec);
                    if (ImGui::TreeNode("UV Layout")) {
                        // UV の並びと、貼っているテクスチャ (形の UV のどこに画像のどこが来るか)
                        const float side = (std::min)(ImGui::GetContentRegionAvail().x, 260.0f);
                        ImGui::Dummy(ImVec2(side, side));
                        auto* window = PrimitiveWindow::GetInstance();
                        PrimitiveWindow::DrawUVLayout(ImGui::GetWindowDrawList(), window->CachedPreview(spec), spec,
                            ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
                        ImGui::TreePop();
                    }
                    if (primitiveChanged) {
                        obj->modelPath = PrimitiveMesh::ToPath(spec);
                        changed = true;
                    }
                }
            } else {
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.3f, 1.0f), "知らないプリミティブ: %s", obj->modelPath.c_str());
            }
        } else {
            ImGui::TextDisabled("%s", obj->modelPath.c_str());
        }

        // UI の描画順。並べ替えると obj が別のオブジェクトを指してしまうので、Inspector の最後に反映する
        DrawOrder orderRequest = DrawOrder::None;
        const uint32_t selectedId = obj->id;
        if (IsUIObject(*data, *obj)) {
            ImGui::BeginDisabled(ed->IsPlaying());
            ImGui::TextUnformatted("描画順");
            ImGui::SameLine();
            if (ImGui::SmallButton("最前面へ")) orderRequest = DrawOrder::ToFront;
            ImGui::SameLine();
            if (ImGui::SmallButton("前面へ")) orderRequest = DrawOrder::Forward;
            ImGui::SameLine();
            if (ImGui::SmallButton("背面へ")) orderRequest = DrawOrder::Backward;
            ImGui::SameLine();
            if (ImGui::SmallButton("最背面へ")) orderRequest = DrawOrder::ToBack;
            ImGui::EndDisabled();
        }

        // 親の指定(子側で、シーン内の他オブジェクトから選ぶ。自分と自分の子孫は循環になるので出さない)
        {
            const SceneObjectData* cur = data->Find(obj->parentId);
            if (ImGui::BeginCombo("Parent", cur ? cur->name.c_str() : "(none)")) {
                if (ImGui::Selectable("(none)", obj->parentId == 0)) ed->SetParent(obj->id, 0);
                for (const auto& cand : data->objects) {
                    if (cand.id == obj->id || data->IsDescendant(cand.id, obj->id)) continue;
                    char label[160];
                    std::snprintf(label, sizeof(label), "%s##parent%u", cand.name.c_str(), cand.id);
                    if (ImGui::Selectable(label, cand.id == obj->parentId)) ed->SetParent(obj->id, cand.id);
                }
                ImGui::EndCombo();
            }
        }

        bool poseChanged = false;
        poseChanged |= ImGui::DragFloat3("Position", &obj->translate.x, 0.05f);
        // 回転の本体はクォータニオン。ここではオイラー角 (度) で見せて、変えたらクォータニオンに直す
        Vector3 euler = obj->GetEulerDegrees();
        if (ImGui::DragFloat3("Rotation", &euler.x, 0.5f)) {
            obj->SetEulerDegrees(euler);
            poseChanged = true;
        }
        poseChanged |= ImGui::DragFloat3("Scale", &obj->scale.x, 0.01f);
        if (poseChanged) { changed = true; ed->NotifyPoseEdited(); }

        ImGui::Separator();
        ImGui::TextUnformatted("Colliders");

        if (ImGui::Button("Add AABB (fit model)")) {
            ColliderData c;
            Vector3 mn, mx;
            if (ed->GetManager() && ed->GetManager()->GetLocalBounds(obj->modelPath, mn, mx)) {
                c.center = Vector3{ (mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f, (mn.z + mx.z) * 0.5f };
                c.size = Vector3{ mx.x - mn.x, mx.y - mn.y, mx.z - mn.z };
            }
            obj->colliders.push_back(c);
            changed = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Add Sphere")) {
            ColliderData c;
            c.type = "Sphere";
            obj->colliders.push_back(c);
            changed = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Add Capsule")) {
            ColliderData c;
            c.type = "Capsule";
            obj->colliders.push_back(c);
            changed = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Add Cylinder (fit model)")) {
            // 縦向きの円柱。円形の床・台に。モデルがあれば、その大きさに合わせる
            ColliderData c;
            c.type = "Cylinder";
            Vector3 mn, mx;
            if (ed->GetManager() && ed->GetManager()->GetLocalBounds(obj->modelPath, mn, mx)) {
                c.center = Vector3{ (mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f, (mn.z + mx.z) * 0.5f };
                c.radius = (std::max)(mx.x - mn.x, mx.z - mn.z) * 0.5f;
                c.height = mx.y - mn.y;
            }
            obj->colliders.push_back(c);
            changed = true;
        }

        int removeIndex = -1;
        for (int i = 0; i < (int)obj->colliders.size(); ++i) {
            ColliderData& c = obj->colliders[i];
            ImGui::PushID(i);
            ImGui::Separator();
            static const char* const kColliderTypes[] = { "AABB", "Sphere", "Capsule", "Cylinder" };
            int typeIdx = (c.type == "Sphere") ? 1 : (c.type == "Capsule") ? 2 : (c.type == "Cylinder") ? 3 : 0;
            if (ImGui::Combo("Type", &typeIdx, kColliderTypes, 4)) { c.type = kColliderTypes[typeIdx]; changed = true; }
            changed |= ImGui::Checkbox("Is Trigger", &c.isTrigger);
            changed |= ImGui::DragFloat3("Center", &c.center.x, 0.02f);
            if (c.type == "AABB") {
                changed |= ImGui::DragFloat3("Size", &c.size.x, 0.02f);
            } else {
                changed |= ImGui::DragFloat("Radius", &c.radius, 0.02f, 0.0f, 1000.0f);
            }
            if (c.type == "Capsule") {
                // 全長は両端の半球を含む長さ。直径より短くすると球と同じになる
                changed |= ImGui::DragFloat("Height", &c.height, 0.02f, 0.0f, 1000.0f);
                changed |= ImGui::Combo("Direction", &c.direction, "X-Axis\0Y-Axis\0Z-Axis\0");
            }
            if (c.type == "Cylinder") {
                // 縦向き (Y 軸) の円柱。Center は円柱の真ん中 (上面 = Center.y + Height / 2)
                changed |= ImGui::DragFloat("Height", &c.height, 0.02f, 0.0f, 1000.0f);
            }
            if (ImGui::Button("Remove")) removeIndex = i;
            ImGui::PopID();
        }
        if (removeIndex >= 0) {
            obj->colliders.erase(obj->colliders.begin() + removeIndex);
            changed = true;
        }

        // ---------------- Components ----------------
        // 編集中は実体を持たず、型名から一時インスタンスを作って
        //   JSON → (Reflect/Read) → ImGui 編集 → (Reflect/Write) → JSON
        // と往復させる。
        ImGui::Separator();
        ImGui::TextUnformatted("Components");

        int removeComp = -1;
        for (int i = 0; i < (int)obj->components.size(); ++i) {
            ComponentData& cd = obj->components[i];
            ImGui::PushID(1000 + i);
            if (ImGui::CollapsingHeader(cd.type.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
                auto comp = ComponentRegistry::Get().Create(cd.type);
                if (!comp) {
                    if (ScriptEngine::GetInstance()->HasScriptFile(cd.type)) {
                        ImGui::TextDisabled("スクリプトがまだ読み込まれていません (コンパイルエラー? Console を見てください)");
                    } else {
                        ImGui::TextDisabled("Unknown component type (未登録)");
                    }
                } else {
                    comp->typeName = cd.type;
                    comp->owner = GameObject(data, obj->id);   // KeyInput の target 候補(兄弟の動作一覧)に必要
                    JsonReadVisitor reader(cd.params);
                    comp->Reflect(reader);
                    ImGuiPropertyVisitor editor(data, obj->id);
                    comp->Reflect(editor);
                    if (editor.Changed()) {
                        JsonWriteVisitor writer;
                        comp->Reflect(writer);
                        cd.params = writer.Result();
                        changed = true;

                        // Play 中の編集は、実行中のコンポーネントにもその場で反映する
                        // (反映しないと、チェックを入れても Stop で元に戻るだけで何も起きない)
                        if (ed->IsPlaying() && ed->GetManager()) {
                            ed->GetManager()->ReloadComponentParams(obj->id, static_cast<size_t>(i), cd.params);
                        }

                        // スターティングカメラは常に1つだけ: このカメラが開始カメラになったら、他のカメラの指定を外す
                        if (cd.type == "CameraComponent" && cd.params.value("isStarting", false)) {
                            EnforceSingleStartingCamera(*data, &cd);
                        }
                    }
                    if (cd.type == "ModelAnimator") DrawModelAnimatorPreview(ed->GetManager(), obj->id);
                    if (cd.type == "CameraArea" && DrawCameraAreaPinList(ed, obj->id, cd)) {
                        changed = true;
                        if (ed->IsPlaying() && ed->GetManager()) ed->GetManager()->ReloadComponentParams(obj->id, static_cast<size_t>(i), cd.params);
                    }
                    if (cd.type == "Puddle" && DrawPuddlePointList(ed, obj->id, cd)) {
                        changed = true;
                        if (ed->IsPlaying() && ed->GetManager()) ed->GetManager()->ReloadComponentParams(obj->id, static_cast<size_t>(i), cd.params);
                    }
                    if (cd.type == "Fracture") {
                        // モデルの真ん中 (ローカル)。新しい面はここを通す
                        Vector3 localCenter{ 0.0f, 0.0f, 0.0f };
                        Vector3 mn, mx;
                        if (ed->GetManager() && ed->GetManager()->GetTreeBounds(obj->id, mn, mx)) {
                            localCenter = Matrix4x4::Transform((mn + mx) * 0.5f, Matrix4x4::Inverse(ComputeWorldMatrix(*data, *obj)));
                        }
                        if (DrawFracturePlaneList(ed, obj->id, cd, localCenter)) {
                            changed = true;
                            if (ed->IsPlaying() && ed->GetManager()) ed->GetManager()->ReloadComponentParams(obj->id, static_cast<size_t>(i), cd.params);
                        }
                    }
                }
                if (cd.type == "UIImage") {
                    // 0 にしておくと、画像そのものの大きさが使われる(選択中なので、すぐ実際の数値に置き換わる)
                    if (ImGui::Button("Set Native Size")) {
                        cd.params["width"] = 0.0f;
                        cd.params["height"] = 0.0f;
                        changed = true;
                        if (ed->IsPlaying() && ed->GetManager()) {
                            ed->GetManager()->ReloadComponentParams(obj->id, static_cast<size_t>(i), cd.params);
                        }
                    }
                    ImGui::SameLine();
                }
                if (ScriptEngine::GetInstance()->HasScriptFile(cd.type)) {
                    if (ImGui::Button("Edit Script")) ScriptEngine::GetInstance()->OpenScript(cd.type);
                    ImGui::SameLine();
                }
                if (ImGui::Button("Remove Component")) removeComp = i;
            }
            ImGui::PopID();
        }
        if (removeComp >= 0) {
            obj->components.erase(obj->components.begin() + removeComp);
            changed = true;
        }

        ScriptEngine::GetInstance()->DrawInspectorStatus();
        // ---- Add Component : 見出し (カメラ / UI / スクリプト …) ごとのメニュー。文字を入れると名前で探す ----
        bool openNewScript = false;
        std::string addType;
        if (ImGui::Button("Add Component", ImVec2(ImGui::GetContentRegionAvail().x, 0.0f))) {
            ImGui::OpenPopup("##AddComponentPopup");
        }
        if (ImGui::BeginPopup("##AddComponentPopup")) {
            static char filter[64] = "";
            if (ImGui::IsWindowAppearing()) {
                filter[0] = '\0';
                ImGui::SetKeyboardFocusHere();
            }
            ImGui::SetNextItemWidth(260.0f);
            ImGui::InputTextWithHint("##addComponentFilter", "検索 (名前の一部)", filter, sizeof(filter));
            // スクリプト (AngelScript) で新しいコンポーネントを書く (Assets/Scripts に .as を作って VSCode で開く)
            if (ImGui::Selectable("+ New Script Component...")) openNewScript = true;
            ImGui::Separator();

            auto lower = [](std::string text) {
                for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                return text;
            };
            const std::string needle = lower(filter);
            ScriptEngine* scripts = ScriptEngine::GetInstance();
            std::map<std::string, std::vector<std::string>> byCategory;                  // 見出し → コンポーネント
            std::map<std::string, std::vector<std::string>> scriptsByFolder;             // Assets/Scripts の中のフォルダ → スクリプト
            std::vector<std::pair<std::string, std::string>> matches;                     // 検索中 : (名前, 見出し)
            for (const auto& type : ComponentRegistry::Get().Types()) {
                const bool isScript = scripts->IsScriptType(type);
                std::string category = ComponentRegistry::Get().CategoryOf(type);
                if (category.empty()) category = isScript ? kScriptCategory : kGameCategory;
                if (!needle.empty()) {
                    if (lower(type).find(needle) != std::string::npos || lower(category).find(needle) != std::string::npos) matches.emplace_back(type, category);
                    continue;
                }
                if (isScript && category == kScriptCategory) {
                    std::string folder;
                    if (const ScriptTypeInfo* info = scripts->FindType(type)) {
                        // info->file は "Assets/Scripts/Kit/Health.as" (UTF-8)。Assets/Scripts の後ろのフォルダを見出しにする
                        const std::string prefix = std::string(ScriptEngine::kScriptsDir) + "/";
                        if (info->file.rfind(prefix, 0) == 0) {
                            const std::string rest = info->file.substr(prefix.size());
                            const size_t slash = rest.rfind('/');
                            if (slash != std::string::npos) folder = rest.substr(0, slash);
                        }
                    }
                    scriptsByFolder[folder].push_back(type);
                } else {
                    byCategory[category].push_back(type);
                }
            }

            if (!needle.empty()) {
                if (matches.empty()) ImGui::TextDisabled("見つかりません");
                for (const auto& [type, category] : matches) {
                    if (ImGui::Selectable((type + "##find").c_str())) addType = type;
                    ImGui::SameLine(200.0f);
                    ImGui::TextDisabled("%s", category.c_str());
                }
            } else {
                // 決まった並び → それ以外の見出し (SetCategory で足された物) の順
                std::vector<std::string> order = ComponentCategoryOrder();
                for (const auto& [category, list] : byCategory) {
                    if (std::find(order.begin(), order.end(), category) == order.end()) order.insert(order.end() - 2, category);
                }
                for (const std::string& category : order) {
                    if (category == kScriptCategory) {
                        if (scriptsByFolder.empty()) continue;
                        if (ImGui::BeginMenu(category.c_str())) {
                            for (const auto& [folder, list] : scriptsByFolder) {
                                if (folder.empty()) continue;
                                if (ImGui::BeginMenu(folder.c_str())) {
                                    for (const auto& type : list) if (ImGui::MenuItem(type.c_str())) addType = type;
                                    ImGui::EndMenu();
                                }
                            }
                            auto top = scriptsByFolder.find("");
                            if (top != scriptsByFolder.end()) {
                                if (scriptsByFolder.size() > 1) ImGui::Separator();
                                for (const auto& type : top->second) if (ImGui::MenuItem(type.c_str())) addType = type;
                            }
                            ImGui::EndMenu();
                        }
                        continue;
                    }
                    auto it = byCategory.find(category);
                    if (it == byCategory.end() || it->second.empty()) continue;
                    if (ImGui::BeginMenu(category.c_str())) {
                        for (const auto& type : it->second) if (ImGui::MenuItem(type.c_str())) addType = type;
                        ImGui::EndMenu();
                    }
                }
            }
            if (openNewScript || !addType.empty()) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        if (!addType.empty()) {
            const std::string& type = addType;
            ComponentData cd;
            cd.type = type;
            if (auto comp = ComponentRegistry::Get().Create(type)) {
                JsonWriteVisitor writer;            // コード側の初期値を JSON 化
                comp->Reflect(writer);
                cd.params = writer.Result();
            }
            if (type == "CameraComponent") {
                cd.params["cameraIndex"] = NextCameraIndex(*data);          // 使われていない番号を自動で振る
                cd.params["isStarting"] = !HasStartingCamera(*data);        // シーン最初のカメラは自動で開始カメラにする
            }
            obj->components.push_back(std::move(cd));
            changed = true;
        }
        if (openNewScript) ImGui::OpenPopup(ScriptEngine::kNewScriptPopupId);
        std::string createdScript;
        if (ScriptEngine::GetInstance()->DrawNewScriptPopup(createdScript)) {
            // コンパイルが終わると、このコンポーネントがスクリプトの型として使えるようになる
            ComponentData cd;
            cd.type = createdScript;
            obj->components.push_back(std::move(cd));
            changed = true;
        }

        if (changed) data->dirty = true;
        if (orderRequest != DrawOrder::None) ApplyDrawOrder(*data, selectedId, orderRequest);   // ここから先で obj は使わない
        ImGui::End();
    }

    // ============================================================
    // Project ウィンドウ(旧 Asset Browser)
    // ============================================================
    namespace {
        // ---- Project ウィンドウのアイコン (EngineResources/Textures/Editor) ----
        constexpr const char* kEditorIconDirectory = "EngineResources/Textures/Editor/";

        // ファイルの種類に合うアイコンの画像
        const char* ProjectIconFile(const fs::path& path, bool isDir) {
            if (isDir) return "directory.png";
            const std::string e = Lower(path.extension().string());
            if (e == ".png") return "pngImage.png";
            if (e == ".jpg" || e == ".jpeg" || e == ".bmp" || e == ".gif" || e == ".tga" || e == ".dds" || e == ".tif" || e == ".tiff") return "ImageFileImage.png";
            if (e == ".wav" || e == ".mp3" || e == ".m4a" || e == ".aac" || e == ".wma" || e == ".ogg") return "SoundFileImage.png";
            if (e == ".cs" || e == ".as") return "csFileImage.png";
            if (e == ".json") return "jsonFileImage.png";
            return "anyFileImage.png";
        }

        ImTextureID ProjectIcon(const fs::path& path, bool isDir) {
            const std::string file = std::string(kEditorIconDirectory) + ProjectIconFile(path, isDir);
            std::error_code ec;
            static std::map<std::string, bool> exists;      // 毎フレーム探さないように覚えておく
            auto it = exists.find(file);
            if (it == exists.end()) it = exists.emplace(file, fs::exists(file, ec)).first;
            return it->second ? EditorImageCache::GetOrLoad(file) : ImTextureID{};
        }

        // 見せないフォルダ (ビルドの出力・隠しフォルダ)
        bool HiddenInProject(const fs::path& path, bool isDir) {
            const std::string name = path.filename().string();
            if (!name.empty() && name[0] == '.') return true;
            if (isDir && (name == "x64" || name == "Debug" || name == "Release")) return true;
            return false;
        }
    }

    void ProjectWindow::Refresh() {
        entries_.clear();
        std::error_code ec;
        for (fs::directory_iterator it(current_, ec), end; !ec && it != end; it.increment(ec)) {
            const bool isDir = it->is_directory(ec);
            // "./resources" → "resources" (ほかの所と同じ、プロジェクトのフォルダからの相対パスにする)
            const fs::path path = it->path().lexically_normal();
            if (HiddenInProject(path, isDir)) continue;
            entries_.push_back({ path, isDir });
        }
        std::sort(entries_.begin(), entries_.end(), [](const Entry& a, const Entry& b) {
            if (a.isDir != b.isDir) return a.isDir;
            return Lower(a.path.filename().string()) < Lower(b.path.filename().string());
            });
        needRefresh_ = false;
    }

    void ProjectWindow::Draw() {
        // "###" の後ろは ImGui 内部の識別名。前の名前のままにして、ドッキングの配置(imgui.ini)を引き継ぐ
        if (!ImGui::Begin("Project###Asset Browser", &isOpen_)) { ImGui::End(); return; }
        auto* ed = SceneEditor::GetInstance();

        if (importSerial_ != ed->GetImportSerial()) {
            importSerial_ = ed->GetImportSerial();
            needRefresh_ = true;
        }
        // Explorer からのドロップ / 新しいシーンは、resources の中だけに作る (resources の外を見ているときは resources 直下)
        const std::string currentGeneric = current_.lexically_normal().generic_string();
        const bool inResources = currentGeneric == "resources" || currentGeneric.rfind("resources/", 0) == 0;
        const fs::path importDirectory = inResources ? current_ : fs::path("resources");
        ed->SetImportDirectory(importDirectory);
        // 新しいシーンは resources/scenes に作る (resources/scenes の中のフォルダを見ているときは、そのフォルダ)
        const bool inScenes = currentGeneric == "resources/scenes" || currentGeneric.rfind("resources/scenes/", 0) == 0;
        const fs::path sceneDirectory = inScenes ? current_ : fs::path("resources/scenes");
        if (needRefresh_) Refresh();

        // 「+」: 今見ているフォルダに新しく作る物のメニュー(今はシーンだけ)
        if (ImGui::Button(" + ")) ImGui::OpenPopup("ProjectAddPopup");
        if (ImGui::BeginPopup("ProjectAddPopup")) {
            if (ImGui::MenuItem("Scene")) {
                openNewScenePopup_ = true;      // 名前の入力は、このメニューを閉じた後に別のダイアログで行う
                newSceneMessage_.clear();
            }
            ImGui::EndPopup();
        }
        if (openNewScenePopup_) {
            ImGui::OpenPopup("New Scene");
            openNewScenePopup_ = false;
        }
        if (ImGui::BeginPopupModal("New Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("作成先: %s", sceneDirectory.generic_string().c_str());
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            const bool entered = ImGui::InputText("Name", newSceneName_, sizeof(newSceneName_), ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::TextDisabled("最初のデモシーンと同じ物 (フィールド・Cube・カメラ・ライト・空) が置かれます。同じ名前があれば末尾に 001 が付きます。");
            if (!newSceneMessage_.empty()) ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.3f, 1.0f), "%s", newSceneMessage_.c_str());
            if (ImGui::Button("Create") || entered) {
                std::string created = SceneManager::CreateDataScene(sceneDirectory.generic_string(), newSceneName_);
                // 中身は、新しいプロジェクトの DemoScene と同じにする (CreateDataScene はカメラだけなので上書きする)
                if (!created.empty() && !ProjectLauncher::WriteDemoScene(created)) created.clear();
                if (created.empty()) {
                    newSceneMessage_ = "作成できませんでした";
                } else {
                    // 作ったシーンのフォルダを開いて、そのファイルを選んだ状態にする
                    current_ = sceneDirectory;
                    selected_ = created;
                    needRefresh_ = true;
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        // 右クリック →「グラフを消す」: 確認してからごみ箱へ
        if (openDeleteGraphPopup_) {
            ImGui::OpenPopup("グラフを消す###projectDeleteGraph");
            openDeleteGraphPopup_ = false;
        }
        if (MaterialGraphWindow::DrawDeleteGraphPopup("グラフを消す###projectDeleteGraph", deleteGraphPath_, deleteGraphError_)) {
            if (selected_ == deleteGraphPath_) selected_.clear();
            needRefresh_ = true;
        }
        ImGui::SameLine();

        const bool atRoot = current_.lexically_normal() == root_.lexically_normal();
        ImGui::BeginDisabled(atRoot);
        if (ImGui::Button("..")) {
            const fs::path parent = current_.lexically_normal().parent_path();
            current_ = parent.empty() ? root_ : parent;
            needRefresh_ = true;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Refresh")) needRefresh_ = true;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110.0f);
        ImGui::SliderFloat("##IconSize", &iconSize_, 16.0f, 96.0f, "Icon %.0f");
        ImGui::SetItemTooltip("アイコンの大きさ (40 以上で並べて表示)");
        ImGui::SameLine();
        // 今いる場所 (パンくず) : 押すとそのフォルダへ
        if (ImGui::SmallButton("Project")) { current_ = root_; needRefresh_ = true; }
        if (!atRoot) {
            fs::path walked;
            for (const auto& part : current_.lexically_normal()) {
                walked /= part;
                ImGui::SameLine(0.0f, 2.0f);
                ImGui::TextUnformatted("/");
                ImGui::SameLine(0.0f, 2.0f);
                const std::string label = part.string() + "##crumb" + walked.generic_string();
                if (ImGui::SmallButton(label.c_str())) { current_ = walked; needRefresh_ = true; }
            }
        }
        if (ImGui::CollapsingHeader("使い方", ImGuiTreeNodeFlags_None)) {
            ImGui::TextDisabled("Explorer から .obj/.mtl/.gltf/.glb/画像をドロップで取り込み (resources の外を見ているときは resources へ)");
            ImGui::TextDisabled(".obj / .fbx / .gltf / .glb は Game View へドラッグで配置 / 画像は Game View か Hierarchy へドラッグで UI に");
            ImGui::TextDisabled("フォント (.ttf / .otf) は Text の Inspector の fontFile へドラッグ");
            ImGui::TextDisabled("ダブルクリック : フォルダに入る / [Scene] を開く / json・スクリプトは VSCode、画像はフォト、ほかは既定のアプリで開く");
            ImGui::TextDisabled("右クリック : 開き方を選ぶ / エクスプローラーで表示 / パスをコピー");
            ImGui::TextDisabled("[+] → Scene でシーンを作成");
        }
        ImGui::Separator();

        ImGui::BeginChild("##ProjectEntries");
        const bool grid = iconSize_ >= 40.0f;
        if (grid) {
            const float cell = iconSize_ + 24.0f;
            const int columns = (std::max)(1, static_cast<int>((ImGui::GetContentRegionAvail().x + ImGui::GetStyle().ItemSpacing.x) / (cell + ImGui::GetStyle().ItemSpacing.x)));
            int column = 0;
            for (const auto& e : entries_) {
                if (column > 0) ImGui::SameLine();
                if (DrawEntry(e, true)) break;     // entries_ を作り直すのでループを抜ける
                column = (column + 1) % columns;
            }
        } else {
            for (const auto& e : entries_) {
                if (DrawEntry(e, false)) break;
            }
        }
        ImGui::EndChild();
        ImGui::End();
    }

    // Input Actions のファイル (*.inputactions.json) か
    static bool IsInputActionsFile(const std::string& path) {
        const std::string ext = InputActions::kExtension;
        if (path.size() <= ext.size()) return false;
        std::string tail = path.substr(path.size() - ext.size());
        for (char& c : tail) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        return tail == ext;
    }

    bool ProjectWindow::DrawEntry(const Entry& e, bool grid) {
        const std::string name = e.path.filename().string();
        const std::string path = e.path.generic_string();
        const std::string extension = Lower(e.path.extension().string());
        const bool isScene = !e.isDir && SceneManager::IsDataSceneFile(name);
        // ドラッグして使えるのは、モデル(→ 3D オブジェクト)・画像(→ UI の画像)・フォント(→ UIText の fontFile)
        const bool isModel = extension == ".obj" || extension == ".fbx" || extension == ".gltf" || extension == ".glb";
        const bool isImage = !e.isDir && ImGuiPropertyVisitor::MatchesExtension(path, UIPlatform::kImageExtensions);
        const bool isFont = !e.isDir && ImGuiPropertyVisitor::MatchesExtension(path, UIPlatform::kFontExtensions);
        const bool isCurrentScene = isScene && SceneSwitcher::GetInstance()->GetCurrentDataScenePath() == path;
        const std::string label = isScene ? "[Scene] " + SceneManager::DataSceneName(name) : name;

        ImGui::PushID(path.c_str());
        const ImTextureID icon = ProjectIcon(e.path, e.isDir);
        const ImGuiStyle& style = ImGui::GetStyle();
        const float icon_ = iconSize_;
        ImVec2 size;
        if (grid) size = ImVec2(icon_ + 24.0f, icon_ + ImGui::GetTextLineHeight() * 2.0f + 8.0f);
        else size = ImVec2(0.0f, (std::max)(icon_, ImGui::GetTextLineHeight()));
        const bool selected = selected_ == path || isCurrentScene;
        const bool clicked = ImGui::Selectable("##entry", selected, ImGuiSelectableFlags_AllowDoubleClick, size);
        const ImVec2 itemMin = ImGui::GetItemRectMin(), itemMax = ImGui::GetItemRectMax();
        const bool hovered = ImGui::IsItemHovered();
        if (clicked) selected_ = path;
        const bool doubleClicked = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);

        // ---- 見た目 (アイコンと名前) ----
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);
        if (grid) {
            const ImVec2 iconMin(itemMin.x + (itemMax.x - itemMin.x - icon_) * 0.5f, itemMin.y + 4.0f);
            if (icon) dl->AddImage(icon, iconMin, ImVec2(iconMin.x + icon_, iconMin.y + icon_));
            // 名前 : セルの幅で折り返して 2 行まで (はみ出す分は「…」)
            const float width = itemMax.x - itemMin.x - 4.0f;
            std::string shown = label;
            const float textY = iconMin.y + icon_ + 2.0f;
            ImGui::PushClipRect(ImVec2(itemMin.x, textY), ImVec2(itemMax.x, itemMax.y), true);
            const ImVec2 textSize = ImGui::CalcTextSize(shown.c_str(), nullptr, false, width);
            const float textX = itemMin.x + 2.0f + (textSize.x < width ? (width - textSize.x) * 0.5f : 0.0f);
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(textX, textY), textColor, shown.c_str(), nullptr, width);
            ImGui::PopClipRect();
        } else {
            const float h = itemMax.y - itemMin.y;
            const ImVec2 iconMin(itemMin.x, itemMin.y + (h - icon_) * 0.5f);
            if (icon) dl->AddImage(icon, iconMin, ImVec2(iconMin.x + icon_, iconMin.y + icon_));
            dl->AddText(ImVec2(itemMin.x + icon_ + style.ItemInnerSpacing.x, itemMin.y + (h - ImGui::GetTextLineHeight()) * 0.5f), textColor, label.c_str());
        }
        if (grid && hovered) ImGui::SetTooltip("%s", path.c_str());

        // ---- ドラッグ (モデル・画像・フォント) ----
        if ((isModel || isImage || isFont) && ImGui::BeginDragDropSource()) {
            const char* payloadType = isModel ? "ASSET_MODEL"
                : (isImage ? ImGuiPropertyVisitor::kTexturePayload : ImGuiPropertyVisitor::kAssetPayload);
            ImGui::SetDragDropPayload(payloadType, path.c_str(), path.size() + 1);
            ImGui::Text("%s", name.c_str());
            ImGui::EndDragDropSource();
        }

        // ---- 右クリック ----
        if (ImGui::BeginPopupContextItem("##entryMenu")) {
            selected_ = path;
            DrawEntryMenu(e);
            ImGui::EndPopup();
        }
        ImGui::PopID();

        // ---- ダブルクリック ----
        if (doubleClicked) {
            if (e.isDir) {
                current_ = e.path;
                needRefresh_ = true;
                return true;
            }
            if (isScene) {
                // データシーン: 開く(Scene メニューと同じく、未保存の変更があれば確認が出る)
                if (!isCurrentScene) SceneSwitcher::GetInstance()->RequestDataScene(path);
            } else if (IsInputActionsFile(path)) {
                // Input Actions : 専用のウィンドウで開く
                InputActionsWindow::GetInstance()->Open(path);
            } else if (Anim::IsClipFile(path) && AnimationClipWindow::Instance()) {
                AnimationClipWindow::Instance()->OpenClip(path);              // アニメーションクリップ
            } else if (Anim::IsControllerFile(path) && AnimationClipWindow::Instance()) {
                AnimationClipWindow::Instance()->OpenController(path);        // アニメーターコントローラー
            } else {
                FileLauncher::Open(e.path);
            }
        }
        return false;
    }

    void ProjectWindow::DrawEntryMenu(const Entry& e) {
        const std::string path = e.path.generic_string();
        ImGui::TextDisabled("%s", path.c_str());
        ImGui::Separator();
        if (e.isDir) {
            if (ImGui::MenuItem("Open Folder")) { current_ = e.path; needRefresh_ = true; }
            if (ImGui::MenuItem("Open in VSCode")) FileLauncher::OpenInVSCode(e.path);
        } else {
            if (SceneManager::IsDataSceneFile(e.path.filename().string()) && ImGui::MenuItem("Open Scene")) {
                SceneSwitcher::GetInstance()->RequestDataScene(path);
            }
            if (IsInputActionsFile(path) && ImGui::MenuItem("Input Actions で開く")) InputActionsWindow::GetInstance()->Open(path);
            if (Anim::IsClipFile(path) && AnimationClipWindow::Instance() && ImGui::MenuItem("Animation ウィンドウで開く")) AnimationClipWindow::Instance()->OpenClip(path);
            if (Anim::IsControllerFile(path) && AnimationClipWindow::Instance() && ImGui::MenuItem("Animator (Animation ウィンドウ) で開く")) AnimationClipWindow::Instance()->OpenController(path);
            if (ImGui::MenuItem("Open")) FileLauncher::Open(e.path);
            if (ImGui::MenuItem("Open in VSCode")) FileLauncher::OpenInVSCode(e.path);
            if (FileLauncher::IsPhotoFile(e.path) && ImGui::MenuItem("Open in Photos")) FileLauncher::OpenInPhotos(e.path);
            if (ImGui::MenuItem("Open with Default App")) FileLauncher::OpenWithDefaultApp(e.path);
            if (MaterialGraphWindow::IsGraphFile(path)) {
                ImGui::Separator();
                if (ImGui::MenuItem("グラフを消す (ごみ箱へ)…")) {
                    deleteGraphPath_ = path;
                    deleteGraphError_.clear();
                    openDeleteGraphPopup_ = true;   // 確認のダイアログは、このメニューを閉じた後に出す
                }
            }
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Show in Explorer")) FileLauncher::ShowInExplorer(e.path);
        if (ImGui::MenuItem("Copy Path")) ImGui::SetClipboardText(path.c_str());
    }

    // ============================================================
    // 親子 / アニメーションプレビュー
    // ============================================================
    void SceneEditor::SetParent(uint32_t id, uint32_t newParentId) {
        if (!data_) return;
        SceneObjectData* obj = data_->Find(id);
        if (!obj || obj->parentId == newParentId) return;
        if (newParentId == id) return;
        if (newParentId != 0 && data_->IsDescendant(newParentId, id)) return;   // 循環禁止

        // 見た目(ワールド姿勢)を保ったまま付け替える: 新ローカル = 現ワールド × 新しい親ワールドの逆
        const Matrix4x4 world = ComputeWorldMatrix(*data_, *obj);
        Matrix4x4 newParentWorld = Matrix4x4::MakeIdentity();
        if (const SceneObjectData* np = data_->Find(newParentId)) {
            newParentWorld = ComputeWorldMatrix(*data_, *np);
        }
        const Matrix4x4 local = Matrix4x4::Multiply(world, Matrix4x4::Inverse(newParentWorld));

        DecomposeTRS(local, *obj);
        obj->parentId = newParentId;
        data_->dirty = true;
    }

    bool SceneEditor::BeginAnimPreview(uint32_t id) {
        if (!data_ || playing_) return false;
        EndAnimPreview();
        SceneObjectData* o = data_->Find(id);
        if (!o) return false;
        previewId_ = id;
        previewBasePos_ = o->translate;
        previewBaseRot_ = o->GetEulerDegrees();
        previewBaseScale_ = o->scale;
        previewHasJoint_ = false;
        if (ComponentData* joint = FindComponentData(*o, "Joint")) {
            const auto it = joint->params.find("angle");
            previewHasJoint_ = true;
            previewBaseJoint_ = (it != joint->params.end() && it->is_array() && it->size() == 3)
                ? Vector3{ (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>() } : Vector3{ 0.0f, 0.0f, 0.0f };
        }
        poseEdited_ = false;
        return true;
    }

    bool SceneEditor::BeginTreePreview(uint32_t rootId) {
        if (!data_ || playing_) return false;
        EndAnimPreview();
        if (!data_->Find(rootId)) return false;
        previewTree_.clear();
        // rootId と子孫
        std::vector<uint32_t> stack{ rootId };
        while (!stack.empty()) {
            const uint32_t id = stack.back();
            stack.pop_back();
            const SceneObjectData* o = data_->Find(id);
            if (!o) continue;
            previewTree_.push_back(PreviewPose{ o->id, o->translate, o->rotation, o->eulerHint, o->scale, o->active });
            for (const auto& c : data_->objects) if (c.parentId == id && c.id != id) stack.push_back(c.id);
        }
        previewId_ = rootId;
        treePreview_ = true;
        poseEdited_ = false;
        return true;
    }

    void SceneEditor::EndAnimPreview() {
        if (previewId_ == 0) return;
        if (treePreview_) {
            if (data_) {
                for (const auto& p : previewTree_) {
                    if (SceneObjectData* o = data_->Find(p.id)) {
                        o->translate = p.translate;
                        o->rotation = p.rotation;
                        o->eulerHint = p.eulerHint;
                        o->scale = p.scale;
                        o->active = p.active;
                    }
                }
            }
            previewTree_.clear();
            treePreview_ = false;
            previewId_ = 0;
            poseEdited_ = false;
            return;
        }
        if (data_) {
            if (SceneObjectData* o = data_->Find(previewId_)) {
                o->translate = previewBasePos_;
                o->SetEulerDegrees(previewBaseRot_);
                o->scale = previewBaseScale_;
                if (previewHasJoint_) {
                    if (ComponentData* joint = FindComponentData(*o, "Joint")) {
                        joint->params["angle"] = nlohmann::json::array({ previewBaseJoint_.x, previewBaseJoint_.y, previewBaseJoint_.z });
                    }
                }
            }
        }
        previewId_ = 0;
        poseEdited_ = false;
    }

    // ============================================================
    // Animation ウィンドウ
    // ============================================================
    void AnimationWindow::Draw() {
        if (!ImGui::Begin(GetName(), &isOpen_)) { ImGui::End(); return; }
        auto* ed = SceneEditor::GetInstance();
        if (ed->IsTreePreview()) {
            // Animation ウィンドウ (クリップ) がプレビュー中 : こちらは触らない
            ImGui::TextDisabled("Animation ウィンドウでクリップをプレビュー中です");
            ImGui::End();
            return;
        }
        SceneData* data = ed->GetData();
        SceneObjectData* obj = data ? data->Find(ed->GetSelected()) : nullptr;

        // 選択が変わった / Play 開始 / オブジェクト消失 → プレビュー解除(元のポーズに戻す)
        if (ed->IsAnimPreviewing() && (!obj || obj->id != ed->GetAnimPreviewId() || ed->IsPlaying())) {
            ed->EndAnimPreview();
            previewPlaying_ = false;
        }
        if (!obj) {
            ImGui::TextDisabled("オブジェクトを選択してください");
            ImGui::End();
            return;
        }
        if (ed->IsPlaying()) {
            ImGui::TextDisabled("Play 中は編集できません");
            ImGui::End();
            return;
        }

        // 最初の TransformAnimation を編集対象にする
        ComponentData* cd = nullptr;
        for (auto& c : obj->components) {
            if (c.type == "TransformAnimation") { cd = &c; break; }
        }
        if (!cd) {
            ed->EndAnimPreview();
            previewPlaying_ = false;
            ImGui::TextDisabled("%s に TransformAnimation が付いていません", obj->name.c_str());
            if (ImGui::Button("Add TransformAnimation")) {
                ComponentData nc;
                nc.type = "TransformAnimation";
                if (auto comp = ComponentRegistry::Get().Create(nc.type)) {
                    JsonWriteVisitor writer;
                    comp->Reflect(writer);
                    nc.params = writer.Result();
                }
                // 関節の部品は、位置・回転・拡縮ではなく関節の角度で動かすのが普通なので、最初から角度だけにしておく
                if (FindComponentData(*obj, "Joint")) {
                    nc.params["animatePosition"] = false;
                    nc.params["animateRotation"] = false;
                    nc.params["animateScale"] = false;
                    nc.params["animateJoint"] = true;
                }
                obj->components.push_back(std::move(nc));
                data->dirty = true;
            }
            ImGui::End();
            return;
        }

        AnimationClip clip = AnimationClip::FromJson(cd->params.value("keys", nlohmann::json::array()));
        const bool smooth = cd->params.value("interpolation", std::string("Linear")) == "Smooth";
        // 関節: 同じオブジェクトの Joint の角度 (Inspector の angle) をキーにする
        ComponentData* jointData = FindComponentData(*obj, "Joint");
        auto readJointAngle = [&]() {
            if (!jointData) return Vector3{ 0.0f, 0.0f, 0.0f };
            const auto it = jointData->params.find("angle");
            if (it == jointData->params.end() || !it->is_array() || it->size() != 3) return Vector3{ 0.0f, 0.0f, 0.0f };
            return Vector3{ (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>() };
        };
        auto writeJointAngle = [&](const Vector3& a) {
            if (jointData) jointData->params["angle"] = nlohmann::json::array({ a.x, a.y, a.z });
        };
        const bool loop = cd->params.value("loop", false);
        bool clipChanged = false;

        ImGui::TextUnformatted(obj->name.c_str());

        // ---------------- 操作バー ----------------
        bool previewing = ed->IsAnimPreviewing();
        if (ImGui::Checkbox("Preview / Edit", &previewing)) {
            if (previewing) ed->BeginAnimPreview(obj->id);
            else { ed->EndAnimPreview(); previewPlaying_ = false; }
        }
        ImGui::SameLine();
        ImGui::Checkbox("Auto Key", &autoKey_);
        ImGui::SameLine();
        if (ImGui::Button(previewPlaying_ ? "Pause" : "Play")) {
            previewPlaying_ = !previewPlaying_;
            if (previewPlaying_ && !ed->IsAnimPreviewing()) ed->BeginAnimPreview(obj->id);
        }
        ImGui::DragFloat("View Length (s)", &viewLength_, 0.1f, 0.5f, 600.0f);

        // プレビュー再生で時間を進める
        if (previewPlaying_ && ed->IsAnimPreviewing()) {
            time_ += ImGui::GetIO().DeltaTime;
            const float d = clip.Duration();
            if (d <= 0.0f) {
                previewPlaying_ = false;
            } else if (time_ > d) {
                if (loop) time_ = std::fmod(time_, d);
                else { time_ = d; previewPlaying_ = false; }
            }
        }
        time_ = std::clamp(time_, 0.0f, viewLength_);
        ImGui::DragFloat("Time", &time_, 0.01f, 0.0f, viewLength_);

        // ---------------- タイムライン ----------------
        {
            const float kHeight = 48.0f;
            const ImVec2 p0 = ImGui::GetCursorScreenPos();
            const float w = (std::max)(ImGui::GetContentRegionAvail().x, 50.0f);
            ImGui::InvisibleButton("##timeline", ImVec2(w, kHeight));
            const ImVec2 mouse = ImGui::GetMousePos();
            auto timeToX = [&](float t) { return p0.x + (t / viewLength_) * w; };
            const float keyCenterY = p0.y + kHeight * 0.62f;

            if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
                int hit = -1;
                for (int i = 0; i < static_cast<int>(clip.keys.size()); ++i) {
                    if (std::fabs(mouse.x - timeToX(clip.keys[i].time)) < 7.0f &&
                        std::fabs(mouse.y - keyCenterY) < 9.0f) {
                        hit = i;
                    }
                }
                selectedKey_ = hit;
                if (hit >= 0) { time_ = clip.keys[hit].time; draggingPlayhead_ = false; } else draggingPlayhead_ = true;     // キー以外を押したらスクラブ開始
            }
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) draggingPlayhead_ = false;
            if (draggingPlayhead_) {
                time_ = std::clamp((mouse.x - p0.x) / w * viewLength_, 0.0f, viewLength_);
                time_ = std::round(time_ * 100.0f) / 100.0f;   // 0.01秒刻み
                previewPlaying_ = false;
            }

            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(p0, ImVec2(p0.x + w, p0.y + kHeight), IM_COL32(30, 30, 30, 255));
            for (float sec = 0.0f; sec <= viewLength_ + 1e-4f; sec += 1.0f) {   // 1秒ごとの目盛り
                const float x = timeToX(sec);
                dl->AddLine(ImVec2(x, p0.y), ImVec2(x, p0.y + kHeight), IM_COL32(70, 70, 70, 255));
                char buf[16];
                std::snprintf(buf, sizeof(buf), "%.0f", sec);
                dl->AddText(ImVec2(x + 3.0f, p0.y + 1.0f), IM_COL32(150, 150, 150, 255), buf);
            }
            for (int i = 0; i < static_cast<int>(clip.keys.size()); ++i) {      // キー(ひし形)
                if (clip.keys[i].time > viewLength_ + 1e-4f) continue;
                const float x = timeToX(clip.keys[i].time);
                const float rad = 6.0f;
                const ImU32 col = (i == selectedKey_) ? IM_COL32(255, 170, 40, 255) : IM_COL32(230, 230, 230, 255);
                dl->AddQuadFilled(ImVec2(x - rad, keyCenterY), ImVec2(x, keyCenterY - rad),
                    ImVec2(x + rad, keyCenterY), ImVec2(x, keyCenterY + rad), col);
            }
            const float px = timeToX(time_);                                     // 再生ヘッド
            dl->AddLine(ImVec2(px, p0.y), ImVec2(px, p0.y + kHeight), IM_COL32(255, 80, 80, 255), 2.0f);
        }

        // ---------------- キー操作 ----------------
        if (selectedKey_ >= static_cast<int>(clip.keys.size())) selectedKey_ = -1;

        if (ImGui::Button("Add Key (current pose)")) {
            Keyframe k;
            k.time = time_;
            k.position = obj->translate;
            k.rotation = obj->GetEulerDegrees();
            k.scale = obj->scale;
            k.hasJoint = jointData != nullptr;
            k.joint = readJointAngle();
            selectedKey_ = clip.SetKey(k);
            clipChanged = true;
        }
        if (jointData) {
            ImGui::SameLine();
            ImGui::TextDisabled("(Joint の角度もキーに入る)");
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete Key") && selectedKey_ >= 0) {
            clip.RemoveKey(selectedKey_);
            selectedKey_ = -1;
            clipChanged = true;
        }

        if (selectedKey_ >= 0) {
            Keyframe& k = clip.keys[selectedKey_];
            ImGui::Separator();
            bool keyChanged = false;
            float newTime = k.time;
            if (ImGui::DragFloat("Key Time", &newTime, 0.01f, 0.0f, 600.0f)) {
                k.time = (std::max)(newTime, 0.0f);
                keyChanged = true;
            }
            keyChanged |= ImGui::DragFloat3("Key Position", &k.position.x, 0.05f);
            keyChanged |= ImGui::DragFloat3("Key Rotation", &k.rotation.x, 0.5f);
            keyChanged |= ImGui::DragFloat3("Key Scale", &k.scale.x, 0.01f);
            if (jointData || k.hasJoint) {
                keyChanged |= ImGui::Checkbox("Key Joint", &k.hasJoint);
                if (k.hasJoint) {
                    ImGui::SameLine();
                    keyChanged |= ImGui::DragFloat3("##KeyJointAngle", &k.joint.x, 0.5f);
                }
            }
            if (keyChanged) {
                const float t = k.time;
                clip.Sort();                                   // 時刻を動かしたら並べ直す
                selectedKey_ = clip.FindKey(t, 1e-6f);
                clipChanged = true;
            }
        }

        // ---------------- Auto Key とプレビュー反映 ----------------
        bool poseEdited = ed->ConsumePoseEdited();             // このフレーム、ギズモ / Inspector で動かされたか
        // Joint の角度が、前のフレームにプレビューで書いた値から変わっていたら、Inspector で動かされた
        const Vector3 jointNow = readJointAngle();
        if (jointData && ed->IsAnimPreviewing() && hasLastJoint_ &&
            (jointNow.x != lastJoint_.x || jointNow.y != lastJoint_.y || jointNow.z != lastJoint_.z)) {
            poseEdited = true;
        }
        if (ed->IsAnimPreviewing()) {
            if (poseEdited && autoKey_) {
                Keyframe k;
                k.time = time_;
                k.position = obj->translate;
                k.rotation = obj->GetEulerDegrees();
                k.scale = obj->scale;
                k.hasJoint = jointData != nullptr;
                k.joint = jointNow;
                selectedKey_ = clip.SetKey(k);
                clipChanged = true;
            }
            Keyframe cur;
            if (clip.Evaluate(time_, smooth, cur)) {           // 時刻 time_ のポーズで上書き表示
                obj->translate = cur.position;
                obj->SetEulerDegrees(cur.rotation);
                obj->scale = cur.scale;
                if (cur.hasJoint) writeJointAngle(cur.joint);
            }
            lastJoint_ = readJointAngle();
            hasLastJoint_ = jointData != nullptr;
        } else {
            hasLastJoint_ = false;
        }
        {
            if (ed->IsAnimPreviewing() && !autoKey_) {
                ImGui::TextDisabled("Auto Key が OFF の間は、動かしてもプレビューのポーズに戻されます");
            }
        }

        if (clipChanged) {
            cd->params["keys"] = clip.ToJson();
            data->dirty = true;
        }
        ImGui::End();
    }

} // namespace EGGEngine

#endif
