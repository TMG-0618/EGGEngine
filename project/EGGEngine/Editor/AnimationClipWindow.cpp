#ifdef EGG_EDITOR
#include "AnimationClipWindow.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>

#include "EGGEngine/Editor/SceneEditor.h"
#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/PropertyVisitor.h"

namespace EGGEngine {

    namespace {
        AnimationClipWindow* g_instance = nullptr;

        constexpr float kLabelWidth = 240.0f;
        constexpr float kRowHeight = 20.0f;
        constexpr float kRulerHeight = 22.0f;
        constexpr float kEventRowHeight = 18.0f;
        constexpr float kKeyHalf = 5.0f;

        const ImU32 kColKey = IM_COL32(200, 200, 205, 255);
        const ImU32 kColKeySel = IM_COL32(90, 170, 255, 255);
        const ImU32 kColSummary = IM_COL32(150, 150, 155, 255);
        const ImU32 kColEvent = IM_COL32(255, 170, 60, 255);
        const ImU32 kColPlayhead = IM_COL32(255, 70, 70, 255);
        const ImU32 kColRecord = IM_COL32(220, 40, 40, 255);

        bool InputString(const char* label, std::string& s, ImGuiInputTextFlags flags = 0) {
            char buf[256];
            std::snprintf(buf, sizeof(buf), "%s", s.c_str());
            if (ImGui::InputText(label, buf, sizeof(buf), flags)) { s = buf; return true; }
            return false;
        }

        void Diamond(ImDrawList* dl, float x, float y, float r, ImU32 col, bool outline) {
            dl->AddQuadFilled(ImVec2(x, y - r), ImVec2(x + r, y), ImVec2(x, y + r), ImVec2(x - r, y), col);
            if (outline) dl->AddQuad(ImVec2(x, y - r), ImVec2(x + r, y), ImVec2(x, y + r), ImVec2(x - r, y), IM_COL32(255, 255, 255, 220), 1.5f);
        }

        std::string FileStem(const std::string& path) {
            std::string name = std::filesystem::path(path).filename().string();
            for (const char* ext : { Anim::kClipExtension, Anim::kControllerExtension }) {
                const size_t n = std::strlen(ext);
                if (name.size() > n && Anim::EndsWith(name, ext)) return name.substr(0, name.size() - n);
            }
            return name;
        }

        bool QuatEqual(const Quaternion& a, const Quaternion& b) {
            const float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
            return std::fabs(d) > 1.0f - 1.0e-6f;
        }
        bool VecEqual(const Vector3& a, const Vector3& b) {
            return std::fabs(a.x - b.x) < 1.0e-5f && std::fabs(a.y - b.y) < 1.0e-5f && std::fabs(a.z - b.z) < 1.0e-5f;
        }

        Anim::Value CurrentValue(const SceneObjectData& o, Anim::Prop prop) {
            switch (prop) {
            case Anim::Prop::Position: return Anim::Value::FromVector(o.translate);
            case Anim::Prop::Rotation: return Anim::Value::FromQuat(o.rotation);
            case Anim::Prop::Scale: return Anim::Value::FromVector(o.scale);
            default: return Anim::Value::FromBool(o.active);
            }
        }
        void WriteValue(SceneObjectData& o, Anim::Prop prop, const Anim::Value& v) {
            switch (prop) {
            case Anim::Prop::Position: o.translate = v.AsVector(); break;
            case Anim::Prop::Rotation: o.SetRotation(v.AsQuat()); break;
            case Anim::Prop::Scale: o.scale = v.AsVector(); break;
            default: o.active = v.AsBool(); break;
            }
        }

        const char* kPropLabels[] = { "Position", "Rotation", "Scale", "Active" };
    }

    AnimationClipWindow::AnimationClipWindow() {
        g_instance = this;
        isOpen_ = false;
    }
    AnimationClipWindow::~AnimationClipWindow() {
        if (g_instance == this) g_instance = nullptr;
    }
    AnimationClipWindow* AnimationClipWindow::Instance() { return g_instance; }

    void AnimationClipWindow::Finalize() {
        EndMyPreview();
        SaveClipIfChanged(false);
        SaveControllerIfChanged(false);
    }

    // ============================================================
    // ファイル
    // ============================================================
    std::vector<std::string> AnimationClipWindow::ScanFiles(const char* extension) {
        std::vector<std::string> out;
        std::error_code ec;
        for (auto it = std::filesystem::recursive_directory_iterator("resources", ec);
            !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::string p = it->path().generic_string();
            if (Anim::EndsWith(p, extension)) out.push_back(p);
        }
        std::sort(out.begin(), out.end());
        return out;
    }

    std::string AnimationClipWindow::UniquePath(const std::string& folder, const std::string& name, const char* extension) {
        std::error_code ec;
        std::string path = folder + "/" + name + extension;
        for (int i = 2; std::filesystem::exists(std::filesystem::path(path), ec) && i < 1000; ++i) {
            path = folder + "/" + name + "_" + std::to_string(i) + extension;
        }
        return path;
    }

    void AnimationClipWindow::OpenClip(const std::string& path) {
        isOpen_ = true;
        requestTab_ = 0;
        LoadClipFile(path);
        ImGui::SetWindowFocus(GetName());
    }

    void AnimationClipWindow::OpenController(const std::string& path) {
        isOpen_ = true;
        requestTab_ = 1;
        LoadControllerFile(path);
        ImGui::SetWindowFocus(GetName());
    }

    std::filesystem::file_time_type AnimationClipWindow::FileTime(const std::string& path) {
        std::error_code ec;
        if (path.empty()) return std::filesystem::file_time_type{};
        const auto t = std::filesystem::last_write_time(std::filesystem::path(path), ec);
        return ec ? std::filesystem::file_time_type{} : t;
    }

    // 開いているクリップ・コントローラーのファイルが外で書き換わっていたら読み直す (こちらに保存していない変更が無いときだけ)
    void AnimationClipWindow::WatchFiles() {
        watchTimer_ -= ImGui::GetIO().DeltaTime;
        if (watchTimer_ > 0.0f) return;
        watchTimer_ = 0.5f;
        if (clipLoaded_ && !clipChanged_ && drag_ == Drag::None && FileTime(clipPath_) != clipFileTime_) {
            const float keepTime = time_;
            Anim::Clip c;
            if (Anim::LoadClip(clipPath_, c)) {
                clip_ = c;
                clipHistory_.Reset();
                selKeys_.clear();
                selEvents_.clear();
                time_ = keepTime;
                forceApply_ = true;
            }
            clipFileTime_ = FileTime(clipPath_);
        }
        if (ctrlLoaded_ && !ctrlChanged_ && FileTime(controllerPath_) != ctrlFileTime_) {
            Anim::Controller c;
            if (Anim::LoadController(controllerPath_, c)) {
                ctrl_ = c;
                ctrlHistory_.Reset();
            }
            ctrlFileTime_ = FileTime(controllerPath_);
        }
    }

    void AnimationClipWindow::LoadClipFile(const std::string& path) {
        SaveClipIfChanged(false);
        clipPath_ = path;
        clipLoaded_ = !path.empty() && Anim::LoadClip(path, clip_);
        if (!clipLoaded_) clip_ = Anim::Clip{};
        clipFileTime_ = FileTime(path);
        clipHistory_.Reset();
        clipChanged_ = false;
        selKeys_.clear();
        selEvents_.clear();
        time_ = 0.0f;
        playing_ = false;
        viewStart_ = 0.0f;
        viewEnd_ = (std::max)(clip_.length, 0.5f) * 1.1f;
        forceApply_ = true;
    }

    void AnimationClipWindow::SaveClipIfChanged(bool busy) {
        if (!clipChanged_ || busy || !clipLoaded_ || clipPath_.empty()) return;
        clip_.RemoveEmptyTracks();
        Anim::SaveClip(clipPath_, clip_);
        clipFileTime_ = FileTime(clipPath_);
        clipChanged_ = false;
    }

    void AnimationClipWindow::LoadControllerFile(const std::string& path) {
        SaveControllerIfChanged(false);
        controllerPath_ = path;
        ctrlLoaded_ = !path.empty() && Anim::LoadController(path, ctrl_);
        if (!ctrlLoaded_) ctrl_ = Anim::Controller{};
        ctrlFileTime_ = FileTime(path);
        ctrlHistory_.Reset();
        ctrlChanged_ = false;
    }

    void AnimationClipWindow::SaveControllerIfChanged(bool busy) {
        if (!ctrlChanged_ || busy || !ctrlLoaded_ || controllerPath_.empty()) return;
        Anim::SaveController(controllerPath_, ctrl_);
        ctrlFileTime_ = FileTime(controllerPath_);
        ctrlChanged_ = false;
    }

    // ============================================================
    // 対象 (一番上のオブジェクト)
    // ============================================================
    ComponentData* AnimationClipWindow::AnimatorData(SceneData& data) const {
        SceneObjectData* o = data.Find(rootId_);
        if (!o) return nullptr;
        for (auto& c : o->components) if (c.type == "Animator") return &c;
        return nullptr;
    }

    void AnimationClipWindow::UpdateRoot(SceneData& data) {
        SceneEditor* ed = SceneEditor::GetInstance();
        if (rootId_ != 0 && !data.Find(rootId_)) { EndMyPreview(); rootId_ = 0; rootLocked_ = false; }
        if (rootLocked_ && rootId_ != 0) return;
        const uint32_t sel = ed->GetSelected();
        if (sel == 0) return;                                  // 何も選んでいなければ、今のまま
        // 選んだ物か、その親に Animator があれば、それが一番上
        for (const SceneObjectData* o = data.Find(sel); o; o = o->parentId ? data.Find(o->parentId) : nullptr) {
            for (const auto& c : o->components) {
                if (c.type == "Animator") { if (o->id != rootId_) SetRoot(data, o->id); return; }
            }
            if (o->parentId == 0) break;
        }
        // Animator が無い : 今の一番上の子を選んだなら、そのまま。違えば選んだ物
        if (rootId_ != 0 && InSubtree(sel)) return;
        if (sel != rootId_) SetRoot(data, sel);
    }

    void AnimationClipWindow::SetRoot(SceneData& data, uint32_t id) {
        EndMyPreview();
        SaveClipIfChanged(false);
        rootId_ = id;
        selKeys_.clear();
        selEvents_.clear();
        BuildHierarchy(data);
        // Animator のコントローラーを開き、今のクリップが入っていなければ、最初のステートのクリップを開く
        std::string ctrlPath;
        ComponentData* animator = AnimatorData(data);
        if (animator) ctrlPath = animator->params.value("controller", std::string());
        if (ctrlPath != controllerPath_) LoadControllerFile(ctrlPath);
        if (!animator) {
            // Animator が無いオブジェクト : 前の対象のクリップは閉じる (トラックが全部「見つからない」になるので)
            LoadClipFile("");
            forceApply_ = true;
            return;
        }
        bool clipInController = false;
        for (const auto& s : ctrl_.states) if (!clipPath_.empty() && s.clip == clipPath_) clipInController = true;
        if (!clipInController) {
            std::string first;
            for (const auto& s : ctrl_.states) if (!s.clip.empty()) { first = s.clip; break; }
            if (!first.empty() || ctrlLoaded_) LoadClipFile(first);
        }
        forceApply_ = true;
    }

    void AnimationClipWindow::BuildHierarchy(SceneData& data) {
        children_.clear();
        subtree_.clear();
        paths_.clear();
        pathToId_.clear();
        if (!data.Find(rootId_)) return;
        for (const auto& o : data.objects) if (o.parentId != 0 && o.parentId != o.id) children_[o.parentId].push_back(o.id);
        std::function<void(uint32_t, const std::string&)> walk = [&](uint32_t id, const std::string& path) {
            subtree_.push_back(id);
            paths_[id] = path;
            if (!pathToId_.count(path)) pathToId_[path] = id;
            const auto it = children_.find(id);
            if (it == children_.end()) return;
            // 同じ名前の子は、最初の 1 つだけが path で選ばれる (Animator と同じ)
            std::set<std::string> seen;
            for (uint32_t c : it->second) {
                const SceneObjectData* co = data.Find(c);
                if (!co) continue;
                const std::string childPath = path.empty() ? co->name : path + "/" + co->name;
                if (seen.count(co->name)) { subtree_.push_back(c); paths_[c] = childPath; continue; }
                seen.insert(co->name);
                walk(c, childPath);
            }
        };
        walk(rootId_, "");
    }

    std::string AnimationClipWindow::PathOf(uint32_t id) const {
        const auto it = paths_.find(id);
        return it != paths_.end() ? it->second : std::string();
    }
    uint32_t AnimationClipWindow::Resolve(const std::string& path) const {
        const auto it = pathToId_.find(path);
        return it != pathToId_.end() ? it->second : 0;
    }
    bool AnimationClipWindow::InSubtree(uint32_t id) const {
        return std::find(subtree_.begin(), subtree_.end(), id) != subtree_.end();
    }

    // ============================================================
    // プレビュー
    // ============================================================
    void AnimationClipWindow::EndMyPreview() {
        SceneEditor* ed = SceneEditor::GetInstance();
        if (previewMine_ && ed->IsTreePreview()) ed->EndAnimPreview();
        previewMine_ = false;
        applied_.clear();
        held_.clear();
        forceApply_ = true;
    }

    void AnimationClipWindow::UpdatePreview(SceneData& data) {
        SceneEditor* ed = SceneEditor::GetInstance();
        if (!clipLoaded_ || !data.Find(rootId_) || ed->IsPlaying()) { EndMyPreview(); return; }
        if (!ed->IsTreePreview() || ed->GetAnimPreviewId() != rootId_) {
            // 誰か (保存・Play・元に戻す) が終わらせた / まだ始めていない
            ed->BeginTreePreview(rootId_);
            previewMine_ = true;
            applied_.clear();
            held_.clear();
            forceApply_ = true;
        }

        // ---- Inspector / ギズモで動かされたか ----
        for (uint32_t id : subtree_) {
            SceneObjectData* o = data.Find(id);
            const auto it = applied_.find(id);
            if (!o || it == applied_.end()) continue;
            const Applied& a = it->second;
            bool changed[4] = { !VecEqual(o->translate, a.pos), !QuatEqual(o->rotation, a.rot), !VecEqual(o->scale, a.scale), o->active != a.active };
            if (!(changed[0] || changed[1] || changed[2] || changed[3])) continue;
            const std::string path = PathOf(id);
            for (int p = 0; p < 4; ++p) {
                if (!changed[p]) continue;
                const Anim::Prop prop = static_cast<Anim::Prop>(p);
                const bool hasTrack = clip_.Find(path, prop) != nullptr;
                if (recording_) {
                    const Vector3 euler = o->GetEulerDegrees();
                    clip_.SetKey(path, prop, clip_.Snap(time_), CurrentValue(*o, prop), defaultInterp_, prop == Anim::Prop::Rotation ? &euler : nullptr);
                    clipChanged_ = true;
                } else if (hasTrack) {
                    held_.insert(id);                          // 時間を動かすまでそのまま
                } else if (SceneEditor::PreviewPose* base = ed->FindPreviewBase(id)) {
                    // キーの無い値 : シーンの値として残す (プレビューを終えても戻さない)
                    switch (prop) {
                    case Anim::Prop::Position: base->translate = o->translate; break;
                    case Anim::Prop::Rotation: base->rotation = o->rotation; base->eulerHint = o->eulerHint; break;
                    case Anim::Prop::Scale: base->scale = o->scale; break;
                    default: base->active = o->active; break;
                    }
                    data.dirty = true;
                }
            }
        }

        // ---- クリップのポーズを書く ----
        const bool timeChanged = std::fabs(time_ - lastAppliedTime_) > 1.0e-6f;
        if (timeChanged) held_.clear();
        for (uint32_t id : subtree_) {
            if (held_.count(id)) continue;
            SceneObjectData* o = data.Find(id);
            if (!o) continue;
            // 先に元の姿勢へ (キーを消したトラックが元に戻るように)
            if (const SceneEditor::PreviewPose* base = ed->FindPreviewBase(id)) {
                o->translate = base->translate;
                o->rotation = base->rotation;
                o->eulerHint = base->eulerHint;
                o->scale = base->scale;
                o->active = base->active;
            }
        }
        for (const Anim::Track& t : clip_.tracks) {
            const uint32_t id = Resolve(t.path);
            if (id == 0 || held_.count(id)) continue;
            SceneObjectData* o = data.Find(id);
            Anim::Value v;
            if (o && t.Sample(time_, v)) WriteValue(*o, t.prop, v);
        }
        applied_.clear();
        for (uint32_t id : subtree_) {
            if (const SceneObjectData* o = data.Find(id)) applied_[id] = Applied{ o->translate, o->rotation, o->scale, o->active };
        }
        lastAppliedTime_ = time_;
        forceApply_ = false;
    }

    // ============================================================
    // Draw
    // ============================================================
    void AnimationClipWindow::Draw() {
        ImGui::SetNextWindowSize(ImVec2(900, 420), ImGuiCond_FirstUseEver);
        const bool visible = ImGui::Begin(GetName(), &isOpen_);
        SceneEditor* ed = SceneEditor::GetInstance();
        SceneData* data = ed->GetData();
        if (!visible || !isOpen_ || !data) {
            EndMyPreview();
            SaveClipIfChanged(false);
            SaveControllerIfChanged(false);
            ImGui::End();
            return;
        }
        if (ed->IsPlaying()) {
            EndMyPreview();
            playing_ = false;
            ImGui::TextDisabled("Play 中は編集できません (止めると元に戻ります)");
            ImGui::End();
            return;
        }

        UpdateRoot(*data);
        BuildHierarchy(*data);
        WatchFiles();
        SceneObjectData* root = data->Find(rootId_);
        if (!root) {
            EndMyPreview();
            ImGui::TextDisabled("Hierarchy で、動かすオブジェクト (Animator が付いた物か、その子) を選んでください");
            ImGui::End();
            return;
        }

        // ---- 一番上 ----
        ImGui::AlignTextToFramePadding();
        ImGui::Text("対象 : %s", root->name.c_str());
        ImGui::SameLine();
        ImGui::Checkbox("固定", &rootLocked_);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("オンの間は、ほかのオブジェクトを選んでも対象を変えない");
        if (!AnimatorData(*data)) {
            ImGui::SameLine();
            ImGui::TextDisabled("(Animator が付いていません)");
        }

        if (ImGui::BeginTabBar("##animTabs")) {
            ImGuiTabItemFlags f0 = requestTab_ == 0 ? ImGuiTabItemFlags_SetSelected : 0;
            ImGuiTabItemFlags f1 = requestTab_ == 1 ? ImGuiTabItemFlags_SetSelected : 0;
            requestTab_ = -1;
            if (ImGui::BeginTabItem("クリップ", nullptr, f0)) { tab_ = 0; DrawClipTab(*data); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Animator", nullptr, f1)) { tab_ = 1; DrawAnimatorTab(*data); ImGui::EndTabItem(); }
            ImGui::EndTabBar();
        }

        // ---- 元に戻す・保存 ----
        const bool busy = EditHistoryInput::PointerBusy() || drag_ != Drag::None;
        auto clipKey = [](const Anim::Clip& c) { return c.ToJson().dump(); };
        auto ctrlKey = [](const Anim::Controller& c) { return c.ToJson().dump(); };
        if (clipLoaded_) clipHistory_.Track(clip_, clipKey, busy);
        if (ctrlLoaded_) ctrlHistory_.Track(ctrl_, ctrlKey, busy);
        const ImGuiIO& io = ImGui::GetIO();
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && io.KeyCtrl && !io.WantTextInput) {
            const bool undo = ImGui::IsKeyPressed(ImGuiKey_Z, true) && !io.KeyShift;
            const bool redo = ImGui::IsKeyPressed(ImGuiKey_Y, true) || (ImGui::IsKeyPressed(ImGuiKey_Z, true) && io.KeyShift);
            if (tab_ == 0 && clipLoaded_) {
                if (undo && clipHistory_.Undo(clip_, clipKey)) { ClipChanged(); selKeys_.clear(); selEvents_.clear(); }
                if (redo && clipHistory_.Redo(clip_, clipKey)) { ClipChanged(); selKeys_.clear(); selEvents_.clear(); }
            } else if (tab_ == 1 && ctrlLoaded_) {
                if (undo && ctrlHistory_.Undo(ctrl_, ctrlKey)) ctrlChanged_ = true;
                if (redo && ctrlHistory_.Redo(ctrl_, ctrlKey)) ctrlChanged_ = true;
            }
        }
        SaveClipIfChanged(busy);
        SaveControllerIfChanged(busy);
        ImGui::End();
    }

    // ============================================================
    // クリップ タブ
    // ============================================================
    void AnimationClipWindow::DrawClipChooser(SceneData& data) {
        const std::string label = clipLoaded_ ? FileStem(clipPath_) : std::string("(クリップなし)");
        ImGui::SetNextItemWidth(220.0f);
        if (ImGui::BeginCombo("クリップ", label.c_str())) {
            if (ImGui::IsWindowAppearing()) clipFiles_ = ScanFiles(Anim::kClipExtension);
            if (ctrlLoaded_ && !ctrl_.states.empty()) {
                ImGui::TextDisabled("Animator のステート");
                for (const auto& s : ctrl_.states) {
                    if (s.clip.empty()) continue;
                    const std::string item = s.name + "  (" + FileStem(s.clip) + ")";
                    if (ImGui::Selectable(item.c_str(), s.clip == clipPath_)) LoadClipFile(s.clip);
                }
                ImGui::Separator();
            }
            ImGui::TextDisabled("resources の中のクリップ");
            for (const auto& f : clipFiles_) {
                if (ImGui::Selectable(f.c_str(), f == clipPath_)) LoadClipFile(f);
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button("新しいクリップ…")) {
            newClipError_.clear();
            ImGui::OpenPopup("##newClip");
        }
        DrawNewClipPopup(data);
    }

    void AnimationClipWindow::DrawNewClipPopup(SceneData& data) {
        if (!ImGui::BeginPopup("##newClip")) return;
        ImGui::TextUnformatted("新しいクリップ");
        ImGui::SetNextItemWidth(220.0f);
        ImGui::InputText("名前", newClipName_, sizeof(newClipName_));
        ImGui::TextDisabled("保存先 : %s/%s%s", Anim::kDefaultFolder, newClipName_, Anim::kClipExtension);
        if (ctrlLoaded_) ImGui::Checkbox("Animator のステートにも足す", &newClipAddState_);
        if (!newClipError_.empty()) ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "%s", newClipError_.c_str());
        if (ImGui::Button("作る")) {
            const std::string name = newClipName_;
            std::error_code ec;
            const std::string path = std::string(Anim::kDefaultFolder) + "/" + name + Anim::kClipExtension;
            if (name.empty() || name.find_first_of("/\\:*?\"<>|") != std::string::npos) newClipError_ = "使えない名前です";
            else if (std::filesystem::exists(std::filesystem::path(path), ec)) newClipError_ = "同じ名前のクリップがあります";
            else {
                Anim::Clip c;
                if (!Anim::SaveClip(path, c)) newClipError_ = "保存できませんでした";
                else {
                    if (ctrlLoaded_ && newClipAddState_) {
                        std::string stateName = name;
                        for (int i = 2; ctrl_.FindState(stateName) >= 0; ++i) stateName = name + std::to_string(i);
                        ctrl_.states.push_back(Anim::State{ stateName, path, 1.0f });
                        if (ctrl_.defaultState.empty()) ctrl_.defaultState = stateName;
                        ctrlChanged_ = true;
                    }
                    LoadClipFile(path);
                    ImGui::CloseCurrentPopup();
                }
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("やめる")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        (void)data;
    }

    void AnimationClipWindow::DrawToolbar(SceneData& data) {
        // 記録
        if (recording_) ImGui::PushStyleColor(ImGuiCol_Button, kColRecord);
        if (ImGui::Button(recording_ ? "● 記録中" : "● 記録")) recording_ = !recording_;
        if (recording_) ImGui::PopStyleColor();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("オンの間、ギズモ / Inspector で動かした値を、今の時間のキーにする");
        ImGui::SameLine();
        const float frame = 1.0f / (std::max)(clip_.frameRate, 1.0f);
        if (ImGui::ArrowButton("##first", ImGuiDir_Left)) { time_ = 0.0f; playing_ = false; }
        ImGui::SameLine();
        if (ImGui::Button("<")) { time_ = (std::max)(0.0f, clip_.Snap(time_) - frame); playing_ = false; }
        ImGui::SameLine();
        if (ImGui::Button(playing_ ? "||" : "▶")) playing_ = !playing_;
        ImGui::SameLine();
        if (ImGui::Button(">")) { time_ = clip_.Snap(time_) + frame; playing_ = false; }
        ImGui::SameLine();
        if (ImGui::ArrowButton("##last", ImGuiDir_Right)) { time_ = clip_.length; playing_ = false; }
        ImGui::SameLine();
        int f = static_cast<int>(std::lround(time_ * clip_.frameRate));
        ImGui::SetNextItemWidth(70.0f);
        if (ImGui::InputInt("コマ", &f, 0)) { time_ = (std::max)(0, f) / (std::max)(clip_.frameRate, 1.0f); playing_ = false; }
        ImGui::SameLine();
        ImGui::Text("(%.2f 秒)", time_);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(70.0f);
        float len = clip_.length;
        if (ImGui::DragFloat("長さ(秒)", &len, 0.01f, 0.05f, 600.0f, "%.2f")) { clip_.length = (std::max)(0.05f, len); clipChanged_ = true; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("右クリックで、一番後ろのキーに合わせる");
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) { clip_.length = (std::max)(clip_.LastKeyTime(), 0.05f); clipChanged_ = true; }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(50.0f);
        float fr = clip_.frameRate;
        if (ImGui::DragFloat("コマ/秒", &fr, 1.0f, 1.0f, 240.0f, "%.0f")) { clip_.frameRate = std::clamp(std::round(fr), 1.0f, 240.0f); clipChanged_ = true; }
        ImGui::SameLine();
        if (ImGui::Checkbox("ループ", &clip_.loop)) clipChanged_ = true;
        ImGui::SameLine();
        int interp = static_cast<int>(defaultInterp_);
        ImGui::SetNextItemWidth(80.0f);
        if (ImGui::Combo("新しいキー", &interp, "Linear\0Smooth\0Step\0")) defaultInterp_ = static_cast<Anim::Interp>(interp);
        ImGui::SameLine();
        if (ImGui::Button("キーを打つ (K)")) KeySelected(data);
    }

    void AnimationClipWindow::DrawClipTab(SceneData& data) {
        DrawClipChooser(data);
        if (!clipLoaded_) {
            EndMyPreview();
            if (!AnimatorData(data)) ImGui::TextDisabled("このオブジェクトには Animator がありません。Animator のあるオブジェクト (か、その子) を選ぶか、Animator タブで付けてください");
            ImGui::TextDisabled("クリップを選ぶか、「新しいクリップ…」で作ってください");
            if (!ctrlLoaded_) ImGui::TextDisabled("(Animator で再生するには、Animator タブでコントローラーを作ってステートにクリップを入れます)");
            return;
        }
        DrawToolbar(data);

        // 再生
        if (playing_) {
            time_ += ImGui::GetIO().DeltaTime;
            if (time_ > clip_.length) {
                if (clip_.loop && clip_.length > 0.0f) time_ = std::fmod(time_, clip_.length);
                else { time_ = clip_.length; playing_ = false; }
            }
        } else if (drag_ != Drag::Playhead) {
            time_ = clip_.Snap((std::max)(time_, 0.0f));
        }

        HandleShortcuts(data);
        UpdatePreview(data);
        DrawDopesheet(data);
        DrawDetails();
    }

    // ---------------- キー操作 ----------------
    void AnimationClipWindow::KeySelected(SceneData& data) {
        SceneEditor* ed = SceneEditor::GetInstance();
        uint32_t id = ed->GetSelected();
        if (!InSubtree(id)) id = rootId_;
        SceneObjectData* o = data.Find(id);
        if (!o) return;
        const std::string path = PathOf(id);
        const SceneEditor::PreviewPose* base = ed->FindPreviewBase(id);
        const float t = clip_.Snap(time_);
        const Vector3 euler = o->GetEulerDegrees();
        clip_.SetKey(path, Anim::Prop::Rotation, t, Anim::Value::FromQuat(o->rotation), defaultInterp_, &euler);
        if (clip_.Find(path, Anim::Prop::Position) || (base && !VecEqual(base->translate, o->translate)))
            clip_.SetKey(path, Anim::Prop::Position, t, Anim::Value::FromVector(o->translate), defaultInterp_);
        if (clip_.Find(path, Anim::Prop::Scale) || (base && !VecEqual(base->scale, o->scale)))
            clip_.SetKey(path, Anim::Prop::Scale, t, Anim::Value::FromVector(o->scale), defaultInterp_);
        if (clip_.Find(path, Anim::Prop::Active)) clip_.SetKey(path, Anim::Prop::Active, t, Anim::Value::FromBool(o->active), Anim::Interp::Step);
        held_.erase(id);
        ClipChanged();
    }

    void AnimationClipWindow::DeleteSelection() {
        if (selKeys_.empty() && selEvents_.empty()) return;
        for (auto& t : clip_.tracks) {
            t.keys.erase(std::remove_if(t.keys.begin(), t.keys.end(), [&](const Anim::Key& k) { return selKeys_.count(k.uid) != 0; }), t.keys.end());
        }
        clip_.events.erase(std::remove_if(clip_.events.begin(), clip_.events.end(), [&](const Anim::Event& e) { return selEvents_.count(e.uid) != 0; }), clip_.events.end());
        clip_.RemoveEmptyTracks();
        selKeys_.clear();
        selEvents_.clear();
        ClipChanged();
    }

    void AnimationClipWindow::CopySelection() {
        if (selKeys_.empty()) return;
        clipboard_.clear();
        float first = 1.0e9f;
        for (const auto& t : clip_.tracks) for (const auto& k : t.keys) if (selKeys_.count(k.uid)) first = (std::min)(first, k.time);
        for (const auto& t : clip_.tracks) {
            for (const auto& k : t.keys) {
                if (!selKeys_.count(k.uid)) continue;
                clipboard_.push_back(CopiedKey{ t.path, t.prop, k.time - first, k.value, k.interp, k.euler });
            }
        }
    }

    void AnimationClipWindow::PasteAtTime() {
        if (clipboard_.empty()) return;
        selKeys_.clear();
        const float t0 = clip_.Snap(time_);
        for (const auto& c : clipboard_) {
            const uint32_t uid = clip_.SetKey(c.path, c.prop, clip_.Snap(t0 + c.dt), c.value, c.interp, c.prop == Anim::Prop::Rotation ? &c.euler : nullptr);
            if (Anim::Track* t = clip_.Find(c.path, c.prop)) for (auto& k : t->keys) if (k.uid == uid) k.interp = c.interp;
            selKeys_.insert(uid);
        }
        ClipChanged();
    }

    void AnimationClipWindow::SetInterpForSelection(Anim::Interp interp) {
        for (auto& t : clip_.tracks) for (auto& k : t.keys) if (selKeys_.count(k.uid)) k.interp = interp;
        ClipChanged();
    }

    void AnimationClipWindow::FinishKeyDrag() {
        // 同じ時刻に重なったキーは、動かした方を残す
        for (auto& t : clip_.tracks) {
            t.Sort();
            std::vector<Anim::Key> out;
            const float eps = 0.5f / (std::max)(clip_.frameRate, 1.0f);
            for (const auto& k : t.keys) {
                if (!out.empty() && std::fabs(out.back().time - k.time) < eps) {
                    if (selKeys_.count(k.uid)) out.back() = k;
                    continue;
                }
                out.push_back(k);
            }
            t.keys = std::move(out);
        }
        std::stable_sort(clip_.events.begin(), clip_.events.end(), [](const Anim::Event& a, const Anim::Event& b) { return a.time < b.time; });
        ClipChanged();
    }

    void AnimationClipWindow::HandleShortcuts(SceneData& data) {
        if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) return;
        const ImGuiIO& io = ImGui::GetIO();
        if (io.WantTextInput) return;
        const float frame = 1.0f / (std::max)(clip_.frameRate, 1.0f);
        if (io.KeyCtrl) {
            if (ImGui::IsKeyPressed(ImGuiKey_C, false)) CopySelection();
            if (ImGui::IsKeyPressed(ImGuiKey_V, false)) PasteAtTime();
            return;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) playing_ = !playing_;
        if (ImGui::IsKeyPressed(ImGuiKey_K, false)) KeySelected(data);
        if (ImGui::IsKeyPressed(ImGuiKey_Delete, false) || ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) DeleteSelection();
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true)) { time_ = (std::max)(0.0f, clip_.Snap(time_) - frame); playing_ = false; }
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true)) { time_ = clip_.Snap(time_) + frame; playing_ = false; }
        if (ImGui::IsKeyPressed(ImGuiKey_Home, false)) { time_ = 0.0f; playing_ = false; }
        if (ImGui::IsKeyPressed(ImGuiKey_End, false)) { time_ = clip_.length; playing_ = false; }
        if (ImGui::IsKeyPressed(ImGuiKey_F, false)) { viewStart_ = 0.0f; viewEnd_ = (std::max)((std::max)(clip_.length, clip_.LastKeyTime()), 0.2f) * 1.05f; }
    }

    // ---------------- ドープシート ----------------
    void AnimationClipWindow::DrawDopesheet(SceneData& data) {
        SceneEditor* ed = SceneEditor::GetInstance();
        const ImGuiIO& io = ImGui::GetIO();
        const float detailsHeight = 92.0f;
        const float areaH = (std::max)(ImGui::GetContentRegionAvail().y - detailsHeight, 80.0f);
        const float fullW = ImGui::GetContentRegionAvail().x;
        const float scrollbarW = ImGui::GetStyle().ScrollbarSize;
        const float tlW = (std::max)(fullW - kLabelWidth - scrollbarW, 50.0f);

        // ---- 行を作る ----
        rows_.clear();
        rows_.push_back(Row{ Row::All, rootId_, "", Anim::Prop::Rotation, 0 });
        std::set<const Anim::Track*> shown;
        std::function<void(uint32_t, int)> addRows = [&](uint32_t id, int depth) {
            const std::string path = PathOf(id);
            rows_.push_back(Row{ Row::Object, id, path, Anim::Prop::Rotation, depth });
            const bool open = !collapsed_.count(path);
            if (open) {
                for (int p = 0; p < 4; ++p) {
                    if (const Anim::Track* t = clip_.Find(path, static_cast<Anim::Prop>(p))) {
                        rows_.push_back(Row{ Row::Track, id, path, t->prop, depth + 1 });
                        shown.insert(t);
                    }
                }
            } else {
                for (const auto& t : clip_.tracks) if (t.path == path) shown.insert(&t);
            }
            const auto it = children_.find(id);
            if (open && it != children_.end()) for (uint32_t c : it->second) if (PathOf(c).size() && Resolve(PathOf(c)) == c) addRows(c, depth + 1);
        };
        addRows(rootId_, 0);
        for (const auto& t : clip_.tracks) if (!shown.count(&t)) rows_.push_back(Row{ Row::Missing, 0, t.path, t.prop, 0 });

        auto keysOfRow = [&](const Row& r, std::vector<const Anim::Key*>& out) {
            for (const auto& t : clip_.tracks) {
                const bool match = r.kind == Row::All ? true
                    : r.kind == Row::Object ? t.path == r.path
                    : (t.path == r.path && t.prop == r.prop);
                if (!match) continue;
                for (const auto& k : t.keys) out.push_back(&k);
            }
        };

        // ---- 上 : ルーラーとイベント (スクロールしない) ----
        const ImVec2 headerPos = ImGui::GetCursorScreenPos();
        const float x0 = headerPos.x + kLabelWidth;
        auto timeToX = [&](float t) { return x0 + (t - viewStart_) / (std::max)(viewEnd_ - viewStart_, 1.0e-4f) * tlW; };
        auto xToTime = [&](float x) { return viewStart_ + (x - x0) / tlW * (viewEnd_ - viewStart_); };
        ImDrawList* dl = ImGui::GetWindowDrawList();

        ImGui::InvisibleButton("##ruler", ImVec2(kLabelWidth + tlW, kRulerHeight + kEventRowHeight));
        const bool headerHovered = ImGui::IsItemHovered();
        const ImVec2 hMin(x0, headerPos.y), hMax(x0 + tlW, headerPos.y + kRulerHeight + kEventRowHeight);
        dl->AddRectFilled(ImVec2(headerPos.x, headerPos.y), ImVec2(hMax.x, hMax.y), IM_COL32(32, 32, 36, 255));
        dl->AddText(ImVec2(headerPos.x + 6, headerPos.y + 4), IM_COL32(170, 170, 175, 255), "コマ");
        dl->AddText(ImVec2(headerPos.x + 6, headerPos.y + kRulerHeight + 1), kColEvent, "イベント (右クリックで足す)");
        {
            // 目盛り : 1 コマの幅から、間隔を決める
            const float fr = (std::max)(clip_.frameRate, 1.0f);
            const float pxPerFrame = tlW / ((viewEnd_ - viewStart_) * fr);
            int step = 1;
            for (int s : { 1, 2, 5, 10, 15, 30, 60, 120, 300, 600 }) { step = s; if (s * pxPerFrame >= 48.0f) break; }
            const int fStart = static_cast<int>(std::floor(viewStart_ * fr / step)) * step;
            dl->PushClipRect(hMin, hMax, true);
            for (int fi = (std::max)(0, fStart); fi / fr <= viewEnd_; fi += step) {
                const float x = timeToX(fi / fr);
                dl->AddLine(ImVec2(x, headerPos.y + kRulerHeight - 8), ImVec2(x, headerPos.y + kRulerHeight), IM_COL32(150, 150, 155, 255));
                char buf[16]; std::snprintf(buf, sizeof(buf), "%d", fi);
                dl->AddText(ImVec2(x + 2, headerPos.y + 2), IM_COL32(170, 170, 175, 255), buf);
            }
            // イベント
            const float ey = headerPos.y + kRulerHeight + kEventRowHeight * 0.5f;
            for (const auto& e : clip_.events) {
                const float x = timeToX(e.time);
                dl->AddRectFilled(ImVec2(x - 3, ey - 7), ImVec2(x + 3, ey + 7), selEvents_.count(e.uid) ? kColKeySel : kColEvent, 2.0f);
                if (std::fabs(io.MousePos.x - x) < 5 && std::fabs(io.MousePos.y - ey) < 8 && headerHovered) ImGui::SetTooltip("%s", e.name.empty() ? "(名前なし)" : e.name.c_str());
            }
            dl->PopClipRect();
        }
        // ルーラー / イベントの操作
        if (headerHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && io.MousePos.x >= x0) {
            const float ey = headerPos.y + kRulerHeight + kEventRowHeight * 0.5f;
            bool hitEvent = false;
            if (io.MousePos.y >= headerPos.y + kRulerHeight) {
                for (const auto& e : clip_.events) {
                    if (std::fabs(io.MousePos.x - timeToX(e.time)) < 5 && std::fabs(io.MousePos.y - ey) < 9) {
                        hitEvent = true;
                        if (!io.KeyCtrl && !selEvents_.count(e.uid)) { selEvents_.clear(); selKeys_.clear(); }
                        if (io.KeyCtrl && selEvents_.count(e.uid)) selEvents_.erase(e.uid); else selEvents_.insert(e.uid);
                        break;
                    }
                }
            }
            if (hitEvent) {
                drag_ = Drag::Keys;
                dragStartMouse_ = io.MousePos;
                dragOrigKeys_.clear(); dragOrigEvents_.clear();
                for (const auto& t : clip_.tracks) for (const auto& k : t.keys) if (selKeys_.count(k.uid)) dragOrigKeys_[k.uid] = k.time;
                for (const auto& e : clip_.events) if (selEvents_.count(e.uid)) dragOrigEvents_[e.uid] = e.time;
            } else {
                drag_ = Drag::Playhead;
                playing_ = false;
            }
        }
        if (headerHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && io.MousePos.x >= x0) {
            ctxTime_ = clip_.Snap((std::max)(0.0f, xToTime(io.MousePos.x)));
            ImGui::OpenPopup("##rulerCtx");
        }
        if (ImGui::BeginPopup("##rulerCtx")) {
            if (ImGui::MenuItem("イベントを足す")) {
                Anim::Event e; e.time = ctxTime_; e.name = "Event"; e.uid = Anim::NextUid();
                clip_.events.push_back(e);
                selEvents_ = { e.uid }; selKeys_.clear();
                FinishKeyDrag();
            }
            if (ImGui::MenuItem("ここを今の時間にする")) { time_ = ctxTime_; playing_ = false; }
            ImGui::EndPopup();
        }

        // ---- 行 (スクロールする) ----
        ImGui::BeginChild("##rows", ImVec2(fullW, areaH - kRulerHeight - kEventRowHeight), ImGuiChildFlags_None, ImGuiWindowFlags_AlwaysVerticalScrollbar);
        ImDrawList* rdl = ImGui::GetWindowDrawList();
        const ImVec2 childMin = ImGui::GetWindowPos();
        const float childBottom = childMin.y + ImGui::GetWindowHeight();
        bool rowsHovered = false;
        int hoveredRow = -1;
        for (size_t i = 0; i < rows_.size(); ++i) {
            Row& r = rows_[i];
            ImGui::PushID(static_cast<int>(i));
            const ImVec2 p = ImGui::GetCursorScreenPos();
            r.y0 = p.y; r.y1 = p.y + kRowHeight;
            // 背景
            const bool selectedObj = r.objectId != 0 && r.objectId == ed->GetSelected() && r.kind == Row::Object;
            rdl->AddRectFilled(ImVec2(p.x, p.y), ImVec2(p.x + kLabelWidth + tlW, p.y + kRowHeight),
                selectedObj ? IM_COL32(50, 70, 100, 255) : (i % 2 ? IM_COL32(40, 40, 44, 255) : IM_COL32(45, 45, 50, 255)));
            // 名前
            ImGui::SetCursorScreenPos(ImVec2(p.x + 4 + r.depth * 12.0f, p.y + 2));
            if (r.kind == Row::All) {
                ImGui::TextDisabled("すべてのキー");
            } else if (r.kind == Row::Object) {
                const SceneObjectData* o = data.Find(r.objectId);
                const bool open = !collapsed_.count(r.path);
                const bool hasChildren = children_.count(r.objectId) || clip_.Find(r.path, Anim::Prop::Position) || clip_.Find(r.path, Anim::Prop::Rotation)
                    || clip_.Find(r.path, Anim::Prop::Scale) || clip_.Find(r.path, Anim::Prop::Active);
                if (hasChildren) {
                    if (ImGui::SmallButton(open ? "v" : ">")) { if (open) collapsed_.insert(r.path); else collapsed_.erase(r.path); }
                    ImGui::SameLine();
                }
                if (ImGui::Selectable(o ? o->name.c_str() : "?", selectedObj, 0, ImVec2(kLabelWidth - 30 - r.depth * 12.0f, kRowHeight - 4))) ed->Select(r.objectId);
                if (ImGui::BeginPopupContextItem("##objCtx")) {
                    ImGui::TextDisabled("%s", r.path.empty() ? "(対象そのもの)" : r.path.c_str());
                    for (int pp = 0; pp < 4; ++pp) {
                        const Anim::Prop prop = static_cast<Anim::Prop>(pp);
                        if (clip_.Find(r.path, prop)) continue;
                        const std::string item = std::string(kPropLabels[pp]) + " のキーを足す";
                        if (ImGui::MenuItem(item.c_str())) {
                            if (SceneObjectData* so = data.Find(r.objectId)) {
                                const Vector3 euler = so->GetEulerDegrees();
                                clip_.SetKey(r.path, prop, clip_.Snap(time_), CurrentValue(*so, prop),
                                    prop == Anim::Prop::Active ? Anim::Interp::Step : defaultInterp_, prop == Anim::Prop::Rotation ? &euler : nullptr);
                                ClipChanged();
                            }
                        }
                    }
                    ImGui::EndPopup();
                }
            } else {
                const bool missing = r.kind == Row::Missing;
                if (missing) ImGui::TextColored(ImVec4(1, 0.5f, 0.3f, 1), "%s : %s (見つからない)", r.path.c_str(), Anim::PropName(r.prop));
                else {
                    // 今の値
                    Anim::Value v;
                    const Anim::Track* t = clip_.Find(r.path, r.prop);
                    char val[96] = "";
                    if (t && t->Sample(time_, v)) {
                        if (r.prop == Anim::Prop::Rotation) { const Vector3 e = Quaternion::ToEulerDegrees(v.AsQuat()); std::snprintf(val, sizeof(val), "%.0f, %.0f, %.0f", e.x, e.y, e.z); }
                        else if (r.prop == Anim::Prop::Active) std::snprintf(val, sizeof(val), "%s", v.AsBool() ? "表示" : "非表示");
                        else std::snprintf(val, sizeof(val), "%.2f, %.2f, %.2f", v.v[0], v.v[1], v.v[2]);
                    }
                    ImGui::TextUnformatted(Anim::PropName(r.prop));
                    ImGui::SameLine(kLabelWidth - 120.0f);
                    ImGui::TextDisabled("%s", val);
                }
                if (ImGui::BeginPopupContextItem("##trackCtx")) {
                    if (ImGui::MenuItem("このトラックを消す")) {
                        clip_.tracks.erase(std::remove_if(clip_.tracks.begin(), clip_.tracks.end(),
                            [&](const Anim::Track& t) { return t.path == r.path && t.prop == r.prop; }), clip_.tracks.end());
                        selKeys_.clear();
                        ClipChanged();
                    }
                    ImGui::EndPopup();
                }
            }
            // タイムラインの部分
            ImGui::SetCursorScreenPos(ImVec2(p.x + kLabelWidth, p.y));
            ImGui::InvisibleButton("##tl", ImVec2(tlW, kRowHeight));
            if (ImGui::IsItemHovered()) { rowsHovered = true; hoveredRow = static_cast<int>(i); }
            // キー
            std::vector<const Anim::Key*> keys;
            keysOfRow(r, keys);
            const float cy = p.y + kRowHeight * 0.5f;
            rdl->PushClipRect(ImVec2(p.x + kLabelWidth, p.y), ImVec2(p.x + kLabelWidth + tlW, p.y + kRowHeight), true);
            if (r.kind == Row::Track || r.kind == Row::Missing) {
                // 区間の線 (Step は点線っぽく)
                for (size_t k = 0; k + 1 < keys.size(); ++k) {
                    if (keys[k]->interp == Anim::Interp::Step) continue;
                    rdl->AddLine(ImVec2(timeToX(keys[k]->time), cy), ImVec2(timeToX(keys[k + 1]->time), cy), IM_COL32(110, 110, 120, 255), 2.0f);
                }
                for (const Anim::Key* k : keys) Diamond(rdl, timeToX(k->time), cy, kKeyHalf, selKeys_.count(k->uid) ? kColKeySel : kColKey, selKeys_.count(k->uid) != 0);
            } else {
                // まとめ : 時刻ごとに 1 つ
                std::map<int, bool> times;
                const float fr = (std::max)(clip_.frameRate, 1.0f);
                for (const Anim::Key* k : keys) {
                    const int fi = static_cast<int>(std::lround(k->time * fr));
                    times[fi] = times[fi] || selKeys_.count(k->uid);
                }
                for (const auto& [fi, sel] : times) Diamond(rdl, timeToX(fi / fr), cy, kKeyHalf - 1, sel ? kColKeySel : kColSummary, false);
            }
            rdl->PopClipRect();
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + kRowHeight));
            ImGui::PopID();
        }
        ImGui::Dummy(ImVec2(1, 4));
        // クリップの長さより後ろを暗く、今の時間の線
        {
            const float lx = timeToX(clip_.length);
            const ImVec2 cMin(x0, childMin.y), cMax(x0 + tlW, childBottom);
            rdl->PushClipRect(cMin, cMax, true);
            if (lx < cMax.x) rdl->AddRectFilled(ImVec2((std::max)(lx, cMin.x), cMin.y), cMax, IM_COL32(0, 0, 0, 80));
            const float px = timeToX(time_);
            rdl->AddLine(ImVec2(px, cMin.y), ImVec2(px, cMax.y), recording_ ? kColRecord : kColPlayhead, 1.5f);
            rdl->PopClipRect();
        }

        // ---- マウス (キーを選ぶ・動かす、四角で選ぶ、右クリック) ----
        auto hitKeys = [&](int rowIndex, float mx, std::vector<uint32_t>& out) {
            if (rowIndex < 0) return;
            const Row& r = rows_[rowIndex];
            std::vector<const Anim::Key*> keys;
            keysOfRow(r, keys);
            // 一番近い時刻のキー (まとめの行は、その時刻の全部)
            float best = kKeyHalf + 2.0f;
            float bestTime = -1.0f;
            for (const Anim::Key* k : keys) {
                const float d = std::fabs(timeToX(k->time) - mx);
                if (d < best) { best = d; bestTime = k->time; }
            }
            if (bestTime < 0.0f) return;
            const float eps = 0.5f / (std::max)(clip_.frameRate, 1.0f);
            for (const Anim::Key* k : keys) if (std::fabs(k->time - bestTime) < eps) out.push_back(k->uid);
        };
        auto beginKeyDrag = [&]() {
            drag_ = Drag::Keys;
            dragStartMouse_ = io.MousePos;
            dragOrigKeys_.clear(); dragOrigEvents_.clear();
            for (const auto& t : clip_.tracks) for (const auto& k : t.keys) if (selKeys_.count(k.uid)) dragOrigKeys_[k.uid] = k.time;
            for (const auto& e : clip_.events) if (selEvents_.count(e.uid)) dragOrigEvents_[e.uid] = e.time;
        };
        if (rowsHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            std::vector<uint32_t> hit;
            hitKeys(hoveredRow, io.MousePos.x, hit);
            if (!hit.empty()) {
                const bool allSelected = std::all_of(hit.begin(), hit.end(), [&](uint32_t u) { return selKeys_.count(u) != 0; });
                if (io.KeyCtrl) {
                    for (uint32_t u : hit) { if (allSelected) selKeys_.erase(u); else selKeys_.insert(u); }
                } else if (!allSelected) {
                    selKeys_.clear(); selEvents_.clear();
                    selKeys_.insert(hit.begin(), hit.end());
                }
                beginKeyDrag();
            } else {
                if (!io.KeyCtrl) { selKeys_.clear(); selEvents_.clear(); }
                drag_ = Drag::Box;
                dragStartMouse_ = io.MousePos;
            }
        }
        if (rowsHovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            // ダブルクリック : その時間へ
            time_ = clip_.Snap((std::max)(0.0f, xToTime(io.MousePos.x)));
            playing_ = false;
        }
        if (rowsHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            ctxRow_ = hoveredRow;
            ctxTime_ = clip_.Snap((std::max)(0.0f, xToTime(io.MousePos.x)));
            std::vector<uint32_t> hit;
            hitKeys(hoveredRow, io.MousePos.x, hit);
            if (!hit.empty() && !std::all_of(hit.begin(), hit.end(), [&](uint32_t u) { return selKeys_.count(u) != 0; })) {
                selKeys_.clear(); selEvents_.clear();
                selKeys_.insert(hit.begin(), hit.end());
            }
            ImGui::OpenPopup("##keyCtx");
        }
        if ((rowsHovered || headerHovered) && io.KeyCtrl && io.MouseWheel != 0.0f) {
            // 拡大縮小 (マウスの所を中心に)
            const float mt = xToTime(io.MousePos.x);
            const float k = io.MouseWheel > 0 ? 0.8f : 1.25f;
            viewStart_ = mt - (mt - viewStart_) * k;
            viewEnd_ = mt + (viewEnd_ - mt) * k;
            if (viewStart_ < 0.0f) { viewEnd_ -= viewStart_; viewStart_ = 0.0f; }
            viewEnd_ = (std::max)(viewEnd_, viewStart_ + 0.05f);
        }
        if ((rowsHovered || headerHovered) && ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) {
            drag_ = Drag::Pan;
            dragStartMouse_ = io.MousePos;
            dragStartView_ = viewStart_;
        }

        // ドラッグ中
        switch (drag_) {
        case Drag::Playhead:
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) time_ = clip_.Snap((std::max)(0.0f, xToTime(io.MousePos.x)));
            else drag_ = Drag::None;
            break;
        case Drag::Keys:
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                const float dt = clip_.Snap((io.MousePos.x - dragStartMouse_.x) / tlW * (viewEnd_ - viewStart_));
                float minOrig = 1.0e9f;
                for (const auto& [u, t] : dragOrigKeys_) minOrig = (std::min)(minOrig, t);
                for (const auto& [u, t] : dragOrigEvents_) minOrig = (std::min)(minOrig, t);
                const float d = (std::max)(dt, -minOrig);      // 0 より前には行かない
                if (std::fabs(d) > 1.0e-6f || ImGui::IsMouseDragging(ImGuiMouseButton_Left, 1.0f)) {
                    for (auto& t : clip_.tracks) {
                        for (auto& k : t.keys) { const auto it = dragOrigKeys_.find(k.uid); if (it != dragOrigKeys_.end()) k.time = clip_.Snap(it->second + d); }
                        t.Sort();
                    }
                    for (auto& e : clip_.events) { const auto it = dragOrigEvents_.find(e.uid); if (it != dragOrigEvents_.end()) e.time = clip_.Snap(it->second + d); }
                    forceApply_ = true;
                }
            } else {
                drag_ = Drag::None;
                if (std::fabs(io.MousePos.x - dragStartMouse_.x) > 1.0f) FinishKeyDrag();
            }
            break;
        case Drag::Box: {
            const ImVec2 a = dragStartMouse_, b = io.MousePos;
            const ImVec2 mn((std::min)(a.x, b.x), (std::min)(a.y, b.y)), mx((std::max)(a.x, b.x), (std::max)(a.y, b.y));
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                rdl->AddRectFilled(mn, mx, IM_COL32(90, 170, 255, 40));
                rdl->AddRect(mn, mx, IM_COL32(90, 170, 255, 200));
            } else {
                drag_ = Drag::None;
                if (mx.x - mn.x > 3.0f || mx.y - mn.y > 3.0f) {
                    for (const Row& r : rows_) {
                        if (r.kind == Row::All || r.y1 < mn.y || r.y0 > mx.y) continue;
                        if (r.kind == Row::Object && !collapsed_.count(r.path)) continue;    // 開いている物は、下の行で選ぶ
                        std::vector<const Anim::Key*> keys;
                        keysOfRow(r, keys);
                        for (const Anim::Key* k : keys) { const float x = timeToX(k->time); if (x >= mn.x && x <= mx.x) selKeys_.insert(k->uid); }
                    }
                } else if (rowsHovered) {
                    // ただのクリック : その時間へ
                    time_ = clip_.Snap((std::max)(0.0f, xToTime(io.MousePos.x)));
                    playing_ = false;
                }
            }
            break;
        }
        case Drag::Pan:
            if (ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
                const float span = viewEnd_ - viewStart_;
                float s = dragStartView_ - (io.MousePos.x - dragStartMouse_.x) / tlW * span;
                s = (std::max)(0.0f, s);
                viewStart_ = s; viewEnd_ = s + span;
            } else drag_ = Drag::None;
            break;
        default: break;
        }

        // 右クリックのメニュー
        if (ImGui::BeginPopup("##keyCtx")) {
            const bool hasSel = !selKeys_.empty();
            if (ImGui::MenuItem("キーを消す", "Delete", false, hasSel)) DeleteSelection();
            if (ImGui::BeginMenu("補間", hasSel)) {
                if (ImGui::MenuItem("Linear (一定)")) SetInterpForSelection(Anim::Interp::Linear);
                if (ImGui::MenuItem("Smooth (ゆっくり始まりゆっくり止まる)")) SetInterpForSelection(Anim::Interp::Smooth);
                if (ImGui::MenuItem("Step (次のキーで切り替わる)")) SetInterpForSelection(Anim::Interp::Step);
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("コピー", "Ctrl+C", false, hasSel)) CopySelection();
            if (ImGui::MenuItem("今の時間に貼り付け", "Ctrl+V", false, !clipboard_.empty())) PasteAtTime();
            if (ctxRow_ >= 0 && ctxRow_ < static_cast<int>(rows_.size())) {
                const Row r = rows_[ctxRow_];
                if (r.kind == Row::Track) {
                    if (ImGui::MenuItem("ここにキーを打つ")) {
                        Anim::Value v;
                        const Anim::Track* t = clip_.Find(r.path, r.prop);
                        if (t && t->Sample(ctxTime_, v)) { clip_.SetKey(r.path, r.prop, ctxTime_, v, defaultInterp_); ClipChanged(); }
                    }
                }
            }
            ImGui::EndPopup();
        }
        ImGui::EndChild();
    }

    // ---------------- 選んだキーの値 ----------------
    void AnimationClipWindow::DrawDetails() {
        ImGui::Separator();
        if (!selEvents_.empty() && selKeys_.empty()) {
            for (auto& e : clip_.events) {
                if (!selEvents_.count(e.uid)) continue;
                ImGui::PushID(static_cast<int>(e.uid));
                ImGui::SetNextItemWidth(200.0f);
                if (InputString("イベントの名前", e.name)) clipChanged_ = true;
                ImGui::SameLine();
                int f = static_cast<int>(std::lround(e.time * clip_.frameRate));
                ImGui::SetNextItemWidth(80.0f);
                if (ImGui::InputInt("コマ", &f)) { e.time = (std::max)(0, f) / (std::max)(clip_.frameRate, 1.0f); FinishKeyDrag(); }
                ImGui::TextDisabled("Animator のオブジェクトのスクリプトの OnEvent(name, sender) に届きます");
                ImGui::PopID();
                break;
            }
            return;
        }
        if (selKeys_.empty()) {
            ImGui::TextDisabled("キーを選ぶと、ここで値・補間を変えられます。● 記録 をオンにして Game View で関節を回すとキーが打たれます");
            return;
        }
        // 1 つだけ選んでいる
        Anim::Track* track = nullptr;
        Anim::Key* key = nullptr;
        int count = 0;
        for (auto& t : clip_.tracks) for (auto& k : t.keys) if (selKeys_.count(k.uid)) { ++count; track = &t; key = &k; }
        if (count != 1) {
            ImGui::Text("%d 個のキーを選んでいます", count);
            ImGui::SameLine();
            if (ImGui::Button("Linear")) SetInterpForSelection(Anim::Interp::Linear);
            ImGui::SameLine();
            if (ImGui::Button("Smooth")) SetInterpForSelection(Anim::Interp::Smooth);
            ImGui::SameLine();
            if (ImGui::Button("Step")) SetInterpForSelection(Anim::Interp::Step);
            return;
        }
        ImGui::Text("%s : %s", track->path.empty() ? "(対象)" : track->path.c_str(), Anim::PropName(track->prop));
        ImGui::SameLine();
        int f = static_cast<int>(std::lround(key->time * clip_.frameRate));
        ImGui::SetNextItemWidth(80.0f);
        if (ImGui::InputInt("コマ##key", &f)) {
            key->time = (std::max)(0, f) / (std::max)(clip_.frameRate, 1.0f);
            FinishKeyDrag();
            return;                                         // 並べ替えで key が動く
        }
        ImGui::SameLine();
        int interp = static_cast<int>(key->interp);
        ImGui::SetNextItemWidth(90.0f);
        if (ImGui::Combo("補間", &interp, "Linear\0Smooth\0Step\0")) { key->interp = static_cast<Anim::Interp>(interp); ClipChanged(); }
        ImGui::SetNextItemWidth(260.0f);
        switch (track->prop) {
        case Anim::Prop::Rotation: {
            float e[3] = { key->euler.x, key->euler.y, key->euler.z };
            if (ImGui::DragFloat3("回転 (度)", e, 0.5f)) {
                key->euler = Vector3{ e[0], e[1], e[2] };
                key->value = Anim::Value::FromQuat(Quaternion::MakeFromEulerDegrees(key->euler));
                ClipChanged();
            }
            break;
        }
        case Anim::Prop::Active: {
            bool b = key->value.AsBool();
            if (ImGui::Checkbox("表示", &b)) { key->value = Anim::Value::FromBool(b); ClipChanged(); }
            break;
        }
        default: {
            float v[3] = { key->value.v[0], key->value.v[1], key->value.v[2] };
            if (ImGui::DragFloat3(track->prop == Anim::Prop::Position ? "位置" : "大きさ", v, 0.01f)) {
                key->value = Anim::Value::FromVector(Vector3{ v[0], v[1], v[2] });
                ClipChanged();
            }
            break;
        }
        }
    }

    // ============================================================
    // Animator タブ
    // ============================================================
    void AnimationClipWindow::DrawAnimatorTab(SceneData& data) {
        ComponentData* animator = AnimatorData(data);
        SceneObjectData* root = data.Find(rootId_);
        if (!animator) {
            ImGui::TextDisabled("%s に Animator が付いていません", root ? root->name.c_str() : "?");
            if (root && ImGui::Button("Animator を付ける")) {
                ComponentData nc;
                nc.type = "Animator";
                if (auto comp = ComponentRegistry::Get().Create(nc.type)) {
                    JsonWriteVisitor writer;
                    comp->Reflect(writer);
                    nc.params = writer.Result();
                }
                root->components.push_back(std::move(nc));
                data.dirty = true;
            }
            return;
        }
        const std::string path = animator->params.value("controller", std::string());
        if (path != controllerPath_) LoadControllerFile(path);
        if (path.empty() || !ctrlLoaded_) {
            if (!path.empty()) ImGui::TextColored(ImVec4(1, 0.5f, 0.3f, 1), "コントローラーを読めません : %s", path.c_str());
            else ImGui::TextDisabled("Animator にコントローラーが入っていません");
            if (ImGui::Button("コントローラーを作る")) {
                const std::string newPath = UniquePath(Anim::kDefaultFolder, root ? root->name : "Animator", Anim::kControllerExtension);
                Anim::Controller c;
                if (Anim::SaveController(newPath, c)) {
                    animator->params["controller"] = newPath;
                    data.dirty = true;
                    LoadControllerFile(newPath);
                }
            }
            return;
        }
        ImGui::TextDisabled("%s", controllerPath_.c_str());
        std::vector<std::string> clipFiles;
        auto clipCombo = [&](const char* id, std::string& value) {
            bool changed = false;
            ImGui::SetNextItemWidth(200.0f);
            if (ImGui::BeginCombo(id, value.empty() ? "(なし)" : FileStem(value).c_str())) {
                if (clipFiles.empty()) clipFiles = ScanFiles(Anim::kClipExtension);
                if (ImGui::Selectable("(なし)", value.empty())) { value.clear(); changed = true; }
                for (const auto& f : clipFiles) if (ImGui::Selectable(f.c_str(), f == value)) { value = f; changed = true; }
                ImGui::EndCombo();
            }
            return changed;
        };
        auto stateCombo = [&](const char* id, std::string& value, bool allowAny) {
            bool changed = false;
            ImGui::SetNextItemWidth(140.0f);
            if (ImGui::BeginCombo(id, value.empty() ? (allowAny ? "Any State" : "(なし)") : value.c_str())) {
                if (allowAny && ImGui::Selectable("Any State (どこからでも)", value.empty())) { value.clear(); changed = true; }
                for (const auto& s : ctrl_.states) if (ImGui::Selectable(s.name.c_str(), s.name == value)) { value = s.name; changed = true; }
                ImGui::EndCombo();
            }
            return changed;
        };

        ImGui::BeginChild("##ctrl", ImVec2(0, 0), ImGuiChildFlags_None);
        // ---- ステート ----
        if (ImGui::CollapsingHeader("ステート", ImGuiTreeNodeFlags_DefaultOpen)) {
            int remove = -1;
            for (size_t i = 0; i < ctrl_.states.size(); ++i) {
                Anim::State& s = ctrl_.states[i];
                ImGui::PushID(static_cast<int>(i));
                bool isDefault = ctrl_.defaultState == s.name;
                if (ImGui::RadioButton("##def", isDefault)) { ctrl_.defaultState = s.name; ctrlChanged_ = true; }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("最初のステート");
                ImGui::SameLine();
                std::string name = s.name;
                ImGui::SetNextItemWidth(140.0f);
                if (InputString("##name", name, ImGuiInputTextFlags_EnterReturnsTrue) && !name.empty() && ctrl_.FindState(name) < 0) {
                    // 名前を変えたら、遷移と最初のステートも変える
                    for (auto& t : ctrl_.transitions) { if (t.from == s.name) t.from = name; if (t.to == s.name) t.to = name; }
                    if (ctrl_.defaultState == s.name) ctrl_.defaultState = name;
                    s.name = name;
                    ctrlChanged_ = true;
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("名前 (Enter で決定)");
                ImGui::SameLine();
                if (clipCombo("##clip", s.clip)) ctrlChanged_ = true;
                ImGui::SameLine();
                ImGui::SetNextItemWidth(60.0f);
                if (ImGui::DragFloat("速さ", &s.speed, 0.01f, -10.0f, 10.0f, "%.2f")) ctrlChanged_ = true;
                ImGui::SameLine();
                if (ImGui::Button("クリップを編集") && !s.clip.empty()) { LoadClipFile(s.clip); requestTab_ = 0; }
                ImGui::SameLine();
                if (ImGui::SmallButton("×")) remove = static_cast<int>(i);
                ImGui::PopID();
            }
            if (remove >= 0) {
                const std::string name = ctrl_.states[remove].name;
                ctrl_.states.erase(ctrl_.states.begin() + remove);
                ctrl_.transitions.erase(std::remove_if(ctrl_.transitions.begin(), ctrl_.transitions.end(),
                    [&](const Anim::Transition& t) { return t.from == name || t.to == name; }), ctrl_.transitions.end());
                if (ctrl_.defaultState == name) ctrl_.defaultState = ctrl_.states.empty() ? std::string() : ctrl_.states.front().name;
                ctrlChanged_ = true;
            }
            if (ImGui::Button("+ ステート")) {
                std::string name = "State";
                for (int i = 2; ctrl_.FindState(name) >= 0; ++i) name = "State" + std::to_string(i);
                ctrl_.states.push_back(Anim::State{ name, clipPath_, 1.0f });
                if (ctrl_.defaultState.empty()) ctrl_.defaultState = name;
                ctrlChanged_ = true;
            }
        }
        // ---- パラメータ ----
        if (ImGui::CollapsingHeader("パラメータ", ImGuiTreeNodeFlags_DefaultOpen)) {
            int remove = -1;
            for (size_t i = 0; i < ctrl_.parameters.size(); ++i) {
                Anim::Param& p = ctrl_.parameters[i];
                ImGui::PushID(1000 + static_cast<int>(i));
                std::string name = p.name;
                ImGui::SetNextItemWidth(140.0f);
                if (InputString("##pname", name, ImGuiInputTextFlags_EnterReturnsTrue) && !name.empty() && !ctrl_.FindParam(name)) {
                    for (auto& t : ctrl_.transitions) for (auto& c : t.conditions) if (c.param == p.name) c.param = name;
                    p.name = name;
                    ctrlChanged_ = true;
                }
                ImGui::SameLine();
                int type = static_cast<int>(p.type);
                ImGui::SetNextItemWidth(90.0f);
                if (ImGui::Combo("##ptype", &type, "Float\0Int\0Bool\0Trigger\0")) { p.type = static_cast<Anim::ParamType>(type); ctrlChanged_ = true; }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(80.0f);
                if (p.type == Anim::ParamType::Bool) {
                    bool b = p.defaultValue > 0.5f;
                    if (ImGui::Checkbox("最初の値", &b)) { p.defaultValue = b ? 1.0f : 0.0f; ctrlChanged_ = true; }
                } else if (p.type == Anim::ParamType::Int) {
                    int v = static_cast<int>(std::lround(p.defaultValue));
                    if (ImGui::InputInt("最初の値", &v)) { p.defaultValue = static_cast<float>(v); ctrlChanged_ = true; }
                } else if (p.type == Anim::ParamType::Float) {
                    if (ImGui::DragFloat("最初の値", &p.defaultValue, 0.01f)) ctrlChanged_ = true;
                } else {
                    ImGui::TextDisabled("SetTrigger で立てる");
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("×")) remove = static_cast<int>(i);
                ImGui::PopID();
            }
            if (remove >= 0) { ctrl_.parameters.erase(ctrl_.parameters.begin() + remove); ctrlChanged_ = true; }
            if (ImGui::Button("+ パラメータ")) {
                std::string name = "Param";
                for (int i = 2; ctrl_.FindParam(name); ++i) name = "Param" + std::to_string(i);
                ctrl_.parameters.push_back(Anim::Param{ name, Anim::ParamType::Trigger, 0.0f });
                ctrlChanged_ = true;
            }
        }
        // ---- 遷移 ----
        if (ImGui::CollapsingHeader("遷移", ImGuiTreeNodeFlags_DefaultOpen)) {
            int remove = -1;
            for (size_t i = 0; i < ctrl_.transitions.size(); ++i) {
                Anim::Transition& t = ctrl_.transitions[i];
                ImGui::PushID(2000 + static_cast<int>(i));
                ImGui::Separator();
                if (stateCombo("##from", t.from, true)) ctrlChanged_ = true;
                ImGui::SameLine(); ImGui::TextUnformatted("→"); ImGui::SameLine();
                if (stateCombo("##to", t.to, false)) ctrlChanged_ = true;
                ImGui::SameLine();
                if (ImGui::Checkbox("Exit Time", &t.hasExitTime)) ctrlChanged_ = true;
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("オン : from のクリップがここまで進んでから (0〜1、1 = 最後)。条件が無ければ、そこで必ず切り替わる");
                if (t.hasExitTime) {
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(60.0f);
                    if (ImGui::DragFloat("##exit", &t.exitTime, 0.01f, 0.0f, 10.0f, "%.2f")) ctrlChanged_ = true;
                }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(60.0f);
                if (ImGui::DragFloat("フェード(秒)", &t.duration, 0.01f, 0.0f, 5.0f, "%.2f")) ctrlChanged_ = true;
                ImGui::SameLine();
                if (ImGui::SmallButton("×")) remove = static_cast<int>(i);
                // 条件
                int removeCond = -1;
                for (size_t c = 0; c < t.conditions.size(); ++c) {
                    Anim::Condition& cond = t.conditions[c];
                    ImGui::PushID(static_cast<int>(c));
                    ImGui::Indent(24.0f);
                    ImGui::SetNextItemWidth(130.0f);
                    if (ImGui::BeginCombo("##param", cond.param.empty() ? "(パラメータ)" : cond.param.c_str())) {
                        for (const auto& p : ctrl_.parameters) if (ImGui::Selectable(p.name.c_str(), p.name == cond.param)) { cond.param = p.name; ctrlChanged_ = true; }
                        ImGui::EndCombo();
                    }
                    const Anim::Param* p = ctrl_.FindParam(cond.param);
                    const Anim::ParamType type = p ? p->type : Anim::ParamType::Trigger;
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(100.0f);
                    if (type == Anim::ParamType::Trigger) {
                        ImGui::TextDisabled("が立ったら");
                        cond.mode = Anim::CondMode::If;
                    } else if (type == Anim::ParamType::Bool) {
                        int m = cond.mode == Anim::CondMode::IfNot ? 1 : 0;
                        if (ImGui::Combo("##mode", &m, "true\0false\0")) { cond.mode = m ? Anim::CondMode::IfNot : Anim::CondMode::If; ctrlChanged_ = true; }
                    } else {
                        const bool isInt = type == Anim::ParamType::Int;
                        static const Anim::CondMode floatModes[] = { Anim::CondMode::Greater, Anim::CondMode::Less };
                        static const Anim::CondMode intModes[] = { Anim::CondMode::Greater, Anim::CondMode::Less, Anim::CondMode::Equals, Anim::CondMode::NotEqual };
                        const Anim::CondMode* modes = isInt ? intModes : floatModes;
                        const int n = isInt ? 4 : 2;
                        int m = 0;
                        for (int k = 0; k < n; ++k) if (modes[k] == cond.mode) m = k;
                        if (ImGui::Combo("##mode", &m, isInt ? ">\0<\0==\0!=\0" : ">\0<\0")) { cond.mode = modes[m]; ctrlChanged_ = true; }
                        if (cond.mode != modes[m]) { cond.mode = modes[m]; ctrlChanged_ = true; }
                        ImGui::SameLine();
                        ImGui::SetNextItemWidth(70.0f);
                        if (isInt) {
                            int v = static_cast<int>(std::lround(cond.threshold));
                            if (ImGui::InputInt("##th", &v, 0)) { cond.threshold = static_cast<float>(v); ctrlChanged_ = true; }
                        } else if (ImGui::DragFloat("##th", &cond.threshold, 0.01f)) ctrlChanged_ = true;
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton("×")) removeCond = static_cast<int>(c);
                    ImGui::Unindent(24.0f);
                    ImGui::PopID();
                }
                if (removeCond >= 0) { t.conditions.erase(t.conditions.begin() + removeCond); ctrlChanged_ = true; }
                ImGui::Indent(24.0f);
                if (ImGui::SmallButton("+ 条件")) {
                    t.conditions.push_back(Anim::Condition{ ctrl_.parameters.empty() ? std::string() : ctrl_.parameters.front().name, Anim::CondMode::If, 0.0f });
                    ctrlChanged_ = true;
                }
                if (!t.hasExitTime && t.conditions.empty()) { ImGui::SameLine(); ImGui::TextColored(ImVec4(1, 0.7f, 0.3f, 1), "条件か Exit Time が無いと使われません"); }
                ImGui::Unindent(24.0f);
                ImGui::PopID();
            }
            if (remove >= 0) { ctrl_.transitions.erase(ctrl_.transitions.begin() + remove); ctrlChanged_ = true; }
            if (ImGui::Button("+ 遷移")) {
                Anim::Transition t;
                if (!ctrl_.states.empty()) { t.from = ctrl_.states.front().name; t.to = ctrl_.states.back().name; }
                t.hasExitTime = true;
                ctrl_.transitions.push_back(t);
                ctrlChanged_ = true;
            }
        }
        ImGui::EndChild();
    }

} // namespace EGGEngine
#endif
