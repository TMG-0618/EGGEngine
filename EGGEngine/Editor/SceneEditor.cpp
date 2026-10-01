#ifdef _DEBUG

#include "SceneEditor.h"
#include "EGGEngine/SceneData/SceneObjectManager.h"
#include "EGGEngine/Editor/Windows/GameViewWindow.h"
#include "EGGEngine/Camera/Camera.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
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
        if (playing_) Stop();
        data_ = nullptr;
        manager_ = nullptr;
        selected_ = 0;
    }

    void SceneEditor::Save() {
        if (playing_) return;   // Play 中の動いた後のデータを保存しない
        if (data_ && !savePath_.empty()) data_->SaveToFile(savePath_);
    }

    void SceneEditor::Play() {
        if (!data_ || !manager_ || playing_) return;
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
            Matrix4x4 inv = Matrix4x4::Inverse(MakeWorldMatrix(obj));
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

            ImGuizmo::SetOrthographic(false);
            ImGuizmo::SetDrawlist();
            ImGuizmo::SetRect(imgMin.x, imgMin.y, imgSize.x, imgSize.y);

            float snapValue = (op_ == ImGuizmo::TRANSLATE) ? 0.5f : (op_ == ImGuizmo::ROTATE ? 15.0f : 0.1f);
            float snap[3] = { snapValue, snapValue, snapValue };

            if (ImGuizmo::Manipulate(Ptr(cam->GetViewMatrix()), Ptr(cam->GetProjectionMatrix()),
                op_, mode_, m, nullptr, io.KeyCtrl ? snap : nullptr)) {
                ImGuizmo::DecomposeMatrixToComponents(m, t, r, s);
                obj->translate = Vector3{ t[0], t[1], t[2] };
                obj->rotate = Vector3{ r[0], r[1], r[2] };
                obj->scale = Vector3{ s[0], s[1], s[2] };
                data_->dirty = true;
            }

            // ImGuizmo::IsOver/IsUsing は「直近の Manipulate の状態」を返すので、
            // 選択中(Manipulate を呼んだフレーム)にだけ参照する
            gizmoHot = ImGuizmo::IsOver() || ImGuizmo::IsUsing();
            if (gizmoHot) gizmoActiveFrame_ = ImGui::GetFrameCount();

            // ---------------- (4) コライダー(AABB)ワイヤー表示 ----------------
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const Matrix4x4 world = MakeWorldMatrix(*obj);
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
                for (auto& e : edges) dl->AddLine(sp[e[0]], sp[e[1]], IM_COL32(80, 255, 80, 255), 1.5f);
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

        for (const auto& o : data->objects) {
            char label[160];
            std::snprintf(label, sizeof(label), "%s##%u", o.name.c_str(), o.id);
            if (ImGui::Selectable(label, o.id == ed->GetSelected())) ed->Select(o.id);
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
        ImGui::TextDisabled("%s", obj->modelPath.c_str());

        changed |= ImGui::DragFloat3("Position", &obj->translate.x, 0.05f);
        changed |= ImGui::DragFloat3("Rotation", &obj->rotate.x, 0.5f);
        changed |= ImGui::DragFloat3("Scale", &obj->scale.x, 0.01f);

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
                    JsonReadVisitor reader(cd.params);
                    comp->Reflect(reader);
                    ImGuiPropertyVisitor editor;
                    comp->Reflect(editor);
                    if (editor.Changed()) {
                        JsonWriteVisitor writer;
                        comp->Reflect(writer);
                        cd.params = writer.Result();
                        changed = true;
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

} // namespace EGGEngine

#endif