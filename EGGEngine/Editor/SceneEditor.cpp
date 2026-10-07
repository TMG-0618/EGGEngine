#ifdef _DEBUG

#include "SceneEditor.h"
#include "EGGEngine/SceneData/SceneObjectManager.h"
#include "EGGEngine/Animation/AnimationClip.h"
#include "EGGEngine/Editor/Windows/GameViewWindow.h"
#include "EGGEngine/Camera/Camera.h"

#include <algorithm>
#include <cctype>
#include <functional>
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

    } // namespace

    // ============================================================
    // SceneEditor
    // ============================================================
    SceneEditor* SceneEditor::GetInstance() {
        static SceneEditor instance;
        return &instance;
    }

    void SceneEditor::SetScene(SceneData* data, SceneObjectManager* manager, const std::string& savePath) {
        data_ = data;
        manager_ = manager;
        savePath_ = savePath;
        selected_ = 0;
    }

    void SceneEditor::ClearScene() {
        EndAnimPreview();
        if (playing_) Stop();
        data_ = nullptr;
        manager_ = nullptr;
        selected_ = 0;
    }

    void SceneEditor::Save() {
        if (playing_) return;   // Play 中の動いた後のデータを保存しない
        EndAnimPreview();       // プレビュー中のアニメ姿勢ではなく、元のポーズを保存する
        if (data_ && !savePath_.empty()) data_->SaveToFile(savePath_);
    }

    void SceneEditor::Play() {
        if (!data_ || !manager_ || playing_) return;
        EndAnimPreview();                   // 元のポーズに戻してからスナップショットを取る
        snapshot_ = *data_;                 // 編集中の状態を退避
        manager_->StartPlay(*data_);
        playing_ = true;
    }

    void SceneEditor::Stop() {
        if (!playing_) return;
        if (manager_) manager_->StopPlay();
        if (data_) *data_ = snapshot_;      // Play 中の変更(移動・追加・削除)を全部戻す
        playing_ = false;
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
            if (auto* o = data_->Find(id)) o->translate.x += 1.0f;   // 少しずらす
            selected_ = id;
        }
    }

    uint32_t SceneEditor::Pick(const Vector3& rayOrigin, const Vector3& rayDir) const {
        if (!data_ || !manager_) return 0;
        float best = FLT_MAX;
        uint32_t bestId = 0;
        for (const auto& obj : data_->objects) {
            Vector3 bmin, bmax;
            if (!manager_->GetLocalBounds(obj.modelPath, bmin, bmax)) continue;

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

    void SceneEditor::DrawGameViewOverlay(GameViewWindow& view) {
        Camera* cam = view.GetCamera();
        if (!data_ || !cam) return;

        ImGuiIO& io = ImGui::GetIO();
        const ImVec2 imgMin = view.GetImageMin();
        const ImVec2 imgSize = view.GetGameViewImageSize();

        // プレイヤーとボスの攻撃コライダーを常時重ねて、攻撃の届く範囲を確認できるようにする。
        for (const auto& attack : data_->objects) {
            const bool playerAttack = attack.tag == "PlayerAttack";
            const bool bossAttack = attack.tag == "BossAttack";
            if ((!playerAttack && !bossAttack) || (!playing_ && attack.id == selected_)) continue;
            const Matrix4x4 world = ComputeWorldMatrix(*data_, attack);
            auto toScreen = [&](const Vector3& local, ImVec2& out) -> bool {
                const Vector3 w = Matrix4x4::Transform(local, world);
                const Vector3 n = Matrix4x4::Transform(w, cam->GetViewProjectionMatrix());
                if (n.z < 0.0f || n.z > 1.0f) return false;
                out = ImVec2(imgMin.x + (n.x * 0.5f + 0.5f) * imgSize.x,
                    imgMin.y + (1.0f - (n.y * 0.5f + 0.5f)) * imgSize.y);
                return true;
            };
            static const int edges[12][2] = { { 0,1 },{ 1,3 },{ 3,2 },{ 2,0 },{ 4,5 },{ 5,7 },{ 7,6 },{ 6,4 },{ 0,4 },{ 1,5 },{ 2,6 },{ 3,7 } };
            for (const auto& collider : attack.colliders) {
                if (collider.type != "AABB") continue;
                const Vector3 h{ collider.size.x * 0.5f, collider.size.y * 0.5f, collider.size.z * 0.5f };
                ImVec2 points[8];
                bool visible = true;
                for (int i = 0; i < 8 && visible; ++i) {
                    const Vector3 corner{ collider.center.x + ((i & 1) ? h.x : -h.x),
                        collider.center.y + ((i & 2) ? h.y : -h.y),
                        collider.center.z + ((i & 4) ? h.z : -h.z) };
                    visible = toScreen(corner, points[i]);
                }
                if (!visible) continue;
                ImDrawList* drawList = ImGui::GetWindowDrawList();
                const ImU32 color = bossAttack ? IM_COL32(230, 70, 255, 255) : IM_COL32(255, 100, 35, 255);
                const ImU32 labelColor = bossAttack ? IM_COL32(245, 150, 255, 255) : IM_COL32(255, 150, 70, 255);
                for (const auto& edge : edges) drawList->AddLine(points[edge[0]], points[edge[1]], color, 2.5f);
                drawList->AddText(points[0], labelColor, bossAttack ? "Boss attack range" : "Player attack range");
            }
        }

        // Play 中はゲーム入力(WASD 等)を優先するため、編集機能(ギズモ・G/R/S・選択・ドロップ)は全部止める
        if (playing_) {
            ImGui::GetWindowDrawList()->AddText(ImVec2(imgMin.x + 8, imgMin.y + 6),
                IM_COL32(255, 200, 80, 255), "PLAYING  (Stop で編集に戻る)");
            return;
        }

        // ---------------- (1) AssetBrowser からのドロップ ----------------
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

        // ---------------- (3) ギズモ ----------------
        bool gizmoHot = false;   // このフレーム、ギズモにマウスが乗っている/操作中
        if (SceneObjectData* obj = data_->Find(selected_)) {
            float t[3] = { obj->translate.x, obj->translate.y, obj->translate.z };
            float r[3] = { obj->rotate.x, obj->rotate.y, obj->rotate.z };     // 度
            float s[3] = { obj->scale.x, obj->scale.y, obj->scale.z };
            float m[16];
            ImGuizmo::RecomposeMatrixFromComponents(t, r, s, m);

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

            if (ImGuizmo::Manipulate(Ptr(cam->GetViewMatrix()), Ptr(cam->GetProjectionMatrix()),
                op_, mode_, wm, nullptr, io.KeyCtrl ? snap : nullptr)) {
                // ワールド → 親からの相対(ローカル)へ戻してから TRS に分解
                Matrix4x4 newWorld;
                std::memcpy(&newWorld, wm, sizeof(newWorld));
                const Matrix4x4 newLocal = Matrix4x4::Multiply(newWorld, Matrix4x4::Inverse(parentWorld));
                std::memcpy(m, &newLocal, sizeof(m));
                ImGuizmo::DecomposeMatrixToComponents(m, t, r, s);
                obj->translate = Vector3{ t[0], t[1], t[2] };
                obj->rotate = Vector3{ r[0], r[1], r[2] };
                obj->scale = Vector3{ s[0], s[1], s[2] };
                data_->dirty = true;
                NotifyPoseEdited();
            }

            // ImGuizmo::IsOver/IsUsing は「直近の Manipulate の状態」を返すので、
            // 選択中(Manipulate を呼んだフレーム)にだけ参照する
            gizmoHot = ImGuizmo::IsOver() || ImGuizmo::IsUsing();
            if (gizmoHot) gizmoActiveFrame_ = ImGui::GetFrameCount();

            // ---------------- (4) コライダー(AABB)ワイヤー表示 ----------------
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const Matrix4x4 world = ComputeWorldMatrix(*data_, *obj);
            auto toScreen = [&](const Vector3& local, ImVec2& out) -> bool {
                Vector3 w = Matrix4x4::Transform(local, world);
                Vector3 n = Matrix4x4::Transform(w, cam->GetViewProjectionMatrix());
                if (n.z < 0.0f || n.z > 1.0f) return false;
                out = ImVec2(imgMin.x + (n.x * 0.5f + 0.5f) * imgSize.x,
                    imgMin.y + (1.0f - (n.y * 0.5f + 0.5f)) * imgSize.y);
                return true;
                };
            static const int edges[12][2] = { { 0,1 },{ 1,3 },{ 3,2 },{ 2,0 },{ 4,5 },{ 5,7 },{ 7,6 },{ 6,4 },{ 0,4 },{ 1,5 },{ 2,6 },{ 3,7 } };
            for (const auto& c : obj->colliders) {
                const ImU32 color = c.isTrigger ? IM_COL32(255, 160, 40, 255) : IM_COL32(80, 255, 80, 255);
                if (c.type == "Sphere") {
                    constexpr int segments = 32;
                    for (int plane = 0; plane < 3; ++plane) {
                        ImVec2 previous{};
                        bool previousValid = false;
                        for (int step = 0; step <= segments; ++step) {
                            const float angle = 6.28318530718f * step / segments;
                            const float a = std::cos(angle) * c.radius;
                            const float b = std::sin(angle) * c.radius;
                            Vector3 point = c.center;
                            if (plane == 0) { point.x += a; point.y += b; }
                            else if (plane == 1) { point.x += a; point.z += b; }
                            else { point.y += a; point.z += b; }
                            ImVec2 screen{};
                            const bool valid = toScreen(point, screen);
                            if (valid && previousValid) dl->AddLine(previous, screen, color, 1.5f);
                            previous = screen;
                            previousValid = valid;
                        }
                    }
                    continue;
                }
                if (c.type != "AABB") continue;
                Vector3 h{ c.size.x * 0.5f, c.size.y * 0.5f, c.size.z * 0.5f };
                ImVec2 sp[8];
                bool ok = true;
                for (int i = 0; i < 8 && ok; ++i) {
                    Vector3 corner{ c.center.x + ((i & 1) ? h.x : -h.x),
                                    c.center.y + ((i & 2) ? h.y : -h.y),
                                    c.center.z + ((i & 4) ? h.z : -h.z) };
                    ok = toScreen(corner, sp[i]);
                }
                if (!ok) continue;
                for (auto& e : edges) dl->AddLine(sp[e[0]], sp[e[1]], color, 1.5f);
            }
        }

        // ---------------- (5) クリックで選択 ----------------
        // 左ドラッグでカメラを回しただけで選択が外れないよう、
        // 「押した位置からほぼ動かさずに離した」ときだけクリックとみなす。
        // ギズモを掴んだクリックは選択処理に回さない。
        if (view.IsMouseOverGameImage() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)
            && !gizmoHot && !io.KeyAlt) {
            pickPending_ = true;
        }
        if (pickPending_ && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            pickPending_ = false;
            const ImVec2 drag = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f);
            if (drag.x * drag.x + drag.y * drag.y < 16.0f && view.IsMouseOverGameImage()) {
                Vector3 o, d;
                if (view.GetMouseWorldRay(o, d)) selected_ = Pick(o, d);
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
        }
        ++importSerial_;   // AssetBrowser にリフレッシュを促す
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

        if (ed->IsPlaying()) {
            if (ImGui::Button("Stop")) ed->Stop();
        } else {
            if (ImGui::Button("Play")) ed->Play();
        }
        ImGui::SameLine();
        if (ImGui::Button(data->dirty ? "Save*" : "Save")) ed->Save();
        ImGui::SameLine();
        if (ImGui::Button("Duplicate")) ed->DuplicateSelected();
        ImGui::SameLine();
        if (ImGui::Button("Delete")) ed->DeleteSelected();
        ImGui::Separator();

        // 親子をインデントで表示(親が見つからないオブジェクトはルート扱い)
        std::function<void(const SceneObjectData&, int)> drawNode = [&](const SceneObjectData& o, int depth) {
            char label[160];
            std::snprintf(label, sizeof(label), "%s##%u", o.name.c_str(), o.id);
            if (depth > 0) ImGui::Indent(14.0f * depth);
            if (ImGui::Selectable(label, o.id == ed->GetSelected())) ed->Select(o.id);
            if (depth > 0) ImGui::Unindent(14.0f * depth);
            if (depth < 32) {
                for (const auto& child : data->objects) {
                    if (child.parentId == o.id) drawNode(child, depth + 1);
                }
            }
            };
        for (const auto& o : data->objects) {
            if (o.parentId == 0 || !data->Find(o.parentId)) drawNode(o, 0);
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
        ImGui::TextDisabled("%s", obj->modelPath.c_str());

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
        poseChanged |= ImGui::DragFloat3("Rotation", &obj->rotate.x, 0.5f);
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

        int removeIndex = -1;
        for (int i = 0; i < (int)obj->colliders.size(); ++i) {
            ColliderData& c = obj->colliders[i];
            ImGui::PushID(i);
            ImGui::Separator();
            int typeIdx = (c.type == "Sphere") ? 1 : 0;
            if (ImGui::Combo("Type", &typeIdx, "AABB\0Sphere\0")) { c.type = typeIdx ? "Sphere" : "AABB"; changed = true; }
            changed |= ImGui::Checkbox("Is Trigger", &c.isTrigger);
            changed |= ImGui::DragFloat3("Center", &c.center.x, 0.02f);
            if (c.type == "AABB") changed |= ImGui::DragFloat3("Size", &c.size.x, 0.02f);
            else changed |= ImGui::DragFloat("Radius", &c.radius, 0.02f, 0.0f, 1000.0f);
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
                    ImGui::TextDisabled("Unknown component type (未登録)");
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

                        // スターティングカメラは常に1つだけ: このカメラが開始カメラになったら、他のカメラの指定を外す
                        if (cd.type == "CameraComponent" && cd.params.value("isStarting", false)) {
                            EnforceSingleStartingCamera(*data, &cd);
                        }
                    }
                }
                if (ImGui::Button("Remove Component")) removeComp = i;
            }
            ImGui::PopID();
        }
        if (removeComp >= 0) {
            obj->components.erase(obj->components.begin() + removeComp);
            changed = true;
        }

        if (ImGui::BeginCombo("##AddComponent", "Add Component...")) {
            for (const auto& type : ComponentRegistry::Get().Types()) {
                if (!ImGui::Selectable(type.c_str())) continue;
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
            ImGui::EndCombo();
        }

        if (changed) data->dirty = true;
        ImGui::End();
    }

    // ============================================================
    // Asset Browser
    // ============================================================
    void AssetBrowserWindow::Refresh() {
        entries_.clear();
        std::error_code ec;
        for (fs::directory_iterator it(current_, ec), end; !ec && it != end; it.increment(ec)) {
            entries_.push_back({ it->path(), it->is_directory(ec) });
        }
        std::sort(entries_.begin(), entries_.end(), [](const Entry& a, const Entry& b) {
            if (a.isDir != b.isDir) return a.isDir;
            return a.path.filename().string() < b.path.filename().string();
            });
        needRefresh_ = false;
    }

    void AssetBrowserWindow::Draw() {
        if (!ImGui::Begin(GetName(), &isOpen_)) { ImGui::End(); return; }
        auto* ed = SceneEditor::GetInstance();

        if (importSerial_ != ed->GetImportSerial()) {
            importSerial_ = ed->GetImportSerial();
            needRefresh_ = true;
        }
        ed->SetImportDirectory(current_);
        if (needRefresh_) Refresh();

        ImGui::BeginDisabled(current_ == root_);
        if (ImGui::Button("..")) { current_ = current_.parent_path(); needRefresh_ = true; }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Refresh")) needRefresh_ = true;
        ImGui::SameLine();
        ImGui::TextUnformatted(current_.generic_string().c_str());
        ImGui::TextDisabled("Explorer から .obj/.mtl/画像をドロップで、このフォルダに取り込み");
        ImGui::Separator();

        for (const auto& e : entries_) {
            const std::string name = e.path.filename().string();
            if (e.isDir) {
                std::string label = "[D] " + name;
                if (ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick)
                    && ImGui::IsMouseDoubleClicked(0)) {
                    current_ = e.path;
                    needRefresh_ = true;
                    break;   // entries_ を作り直すのでループを抜ける
                }
            } else {
                const bool isObj = Lower(e.path.extension().string()) == ".obj";
                if (!isObj) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::Selectable(name.c_str());
                if (!isObj) ImGui::PopStyleColor();

                if (isObj && ImGui::BeginDragDropSource()) {
                    std::string s = e.path.generic_string();
                    ImGui::SetDragDropPayload("ASSET_MODEL", s.c_str(), s.size() + 1);
                    ImGui::Text("%s", name.c_str());
                    ImGui::EndDragDropSource();
                }
            }
        }
        ImGui::End();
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

        float m[16], t[3], r[3], s[3];
        std::memcpy(m, &local, sizeof(m));
        ImGuizmo::DecomposeMatrixToComponents(m, t, r, s);
        obj->translate = Vector3{ t[0], t[1], t[2] };
        obj->rotate = Vector3{ r[0], r[1], r[2] };
        obj->scale = Vector3{ s[0], s[1], s[2] };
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
        previewBaseRot_ = o->rotate;
        previewBaseScale_ = o->scale;
        poseEdited_ = false;
        return true;
    }

    void SceneEditor::EndAnimPreview() {
        if (previewId_ == 0) return;
        if (data_) {
            if (SceneObjectData* o = data_->Find(previewId_)) {
                o->translate = previewBasePos_;
                o->rotate = previewBaseRot_;
                o->scale = previewBaseScale_;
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
                obj->components.push_back(std::move(nc));
                data->dirty = true;
            }
            ImGui::End();
            return;
        }

        AnimationClip clip = AnimationClip::FromJson(cd->params.value("keys", nlohmann::json::array()));
        const bool smooth = cd->params.value("interpolation", std::string("Linear")) == "Smooth";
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
            k.rotation = obj->rotate;
            k.scale = obj->scale;
            selectedKey_ = clip.SetKey(k);
            clipChanged = true;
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
            if (keyChanged) {
                const float t = k.time;
                clip.Sort();                                   // 時刻を動かしたら並べ直す
                selectedKey_ = clip.FindKey(t, 1e-6f);
                clipChanged = true;
            }
        }

        // ---------------- Auto Key とプレビュー反映 ----------------
        const bool poseEdited = ed->ConsumePoseEdited();       // このフレーム、ギズモ / Inspector で動かされたか
        if (ed->IsAnimPreviewing()) {
            if (poseEdited && autoKey_) {
                Keyframe k;
                k.time = time_;
                k.position = obj->translate;
                k.rotation = obj->rotate;
                k.scale = obj->scale;
                selectedKey_ = clip.SetKey(k);
                clipChanged = true;
            }
            Keyframe cur;
            if (clip.Evaluate(time_, smooth, cur)) {           // 時刻 time_ のポーズで上書き表示
                obj->translate = cur.position;
                obj->rotate = cur.rotation;
                obj->scale = cur.scale;
            }
            if (!autoKey_) {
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
