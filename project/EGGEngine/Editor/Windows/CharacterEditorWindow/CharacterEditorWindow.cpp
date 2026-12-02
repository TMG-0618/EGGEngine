#include "CharacterEditorWindow.h"

#ifdef EGG_EDITOR

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

#include "EGGEngine/Core/ProjectPaths.h"
#include "EGGEngine/FightCharacter/FightMotion.h"
#include "EGGEngine/FightCharacter/FightRetarget.h"

namespace EGGEngine {

    using namespace Fight;

    namespace {
        constexpr const char* kFolder = "resources/Characters";
        constexpr const char* kSuffix = ".fchar.json";
        constexpr float kPi = 3.14159265358979f;

        float Clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
        int Clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

        ImU32 Rgb(float r, float g, float b, float a = 1.0f) {
            return ImGui::ColorConvertFloat4ToU32(ImVec4(Clampf(r, 0, 1), Clampf(g, 0, 1), Clampf(b, 0, 1), Clampf(a, 0, 1)));
        }
        ImVec4 ToVec4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }
        ImU32 Scale(ImU32 c, float k, float alpha = 1.0f) {
            const ImVec4 v = ToVec4(c);
            return Rgb(v.x * k, v.y * k, v.z * k, v.w * alpha);
        }

        // ファイル名に使えない文字を外す
        std::string SanitizeName(const std::string& text) {
            std::string out;
            for (char c : text) {
                if (c == '\\' || c == '/' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') continue;
                out += c;
            }
            while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
            return out;
        }

        bool EndsWith(const std::string& s, const std::string& suffix) {
            return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
        }

        // 左右の反対側の部位
        int MirrorPart(int part) {
            switch (part) {
            case UpperArmL: return UpperArmR; case UpperArmR: return UpperArmL;
            case ForearmL: return ForearmR;   case ForearmR: return ForearmL;
            case FistL: return FistR;         case FistR: return FistL;
            case ThighL: return ThighR;       case ThighR: return ThighL;
            case ShinL: return ShinR;         case ShinR: return ShinL;
            case FootL: return FootR;         case FootR: return FootL;
            default: return -1;
            }
        }

        bool PointInQuad(const ImVec2* q, const ImVec2& p) {
            bool pos = false, neg = false;
            for (int i = 0; i < 4; ++i) {
                const ImVec2& a = q[i];
                const ImVec2& b = q[(i + 1) % 4];
                const float c = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
                if (c > 0.0f) pos = true;
                if (c < 0.0f) neg = true;
            }
            return !(pos && neg);
        }

        int FindMoveKey(const Action& a, int frame) {
            for (size_t i = 0; i < a.moves.size(); ++i) if (a.moves[i].frame == frame) return static_cast<int>(i);
            return -1;
        }
        void SortMoves(Action& a) {
            std::stable_sort(a.moves.begin(), a.moves.end(), [](const MoveKey& x, const MoveKey& y) { return x.frame < y.frame; });
        }

        const int kFaceIndex[6][4] = {
            { 0, 1, 2, 3 },     // 根元の面
            { 4, 5, 6, 7 },     // 先の面
            { 0, 1, 5, 4 }, { 1, 2, 6, 5 }, { 2, 3, 7, 6 }, { 3, 0, 4, 7 },
        };
    }

    CharacterEditorWindow::CharacterEditorWindow() {
        isOpen_ = false;
        character_ = MakeDefaultCharacter("NewCharacter");
        savedText_ = ToJson(character_);
        RefreshFileList();
        if (!files_.empty()) OpenFile(files_.front());
    }

    // ============================================================
    // ファイル
    // ============================================================
    void CharacterEditorWindow::RefreshFileList() {
        files_.clear();
        std::error_code ec;
        const std::filesystem::path folder(kFolder);
        if (!std::filesystem::is_directory(folder, ec)) return;
        for (const auto& entry : std::filesystem::directory_iterator(folder, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            const std::string name = ProjectPaths::ToUtf8(entry.path().filename());
            if (!EndsWith(name, kSuffix)) continue;
            files_.push_back(name.substr(0, name.size() - std::strlen(kSuffix)));
        }
        std::sort(files_.begin(), files_.end());
    }

    bool CharacterEditorWindow::OpenFile(const std::string& name) {
        Character loaded;
        std::string error;
        const std::filesystem::path path = std::filesystem::path(kFolder) / ProjectPaths::FromUtf8(name + kSuffix);
        if (!LoadFile(path, loaded, error)) {
            status_ = error;
            return false;
        }
        character_ = std::move(loaded);
        fileName_ = name;
        std::snprintf(nameBuf_, sizeof(nameBuf_), "%s", character_.name.c_str());
        action_ = 0;
        frame_ = 0;
        selPart_ = -1;
        selBox_ = -1;
        playing_ = false;
        history_.Reset();
        MarkSaved();
        status_ = "開きました : " + name;
        return true;
    }

    void CharacterEditorWindow::NewCharacter(const std::string& name) {
        character_ = MakeDefaultCharacter(name);
        fileName_.clear();
        std::snprintf(nameBuf_, sizeof(nameBuf_), "%s", name.c_str());
        action_ = 0;
        frame_ = 0;
        selPart_ = -1;
        selBox_ = -1;
        playing_ = false;
        history_.Reset();
        savedText_.clear();         // まだ保存していない
        dirty_ = true;
        status_ = "新しいキャラを作りました (保存すると " + std::string(kFolder) + " に入ります)";
    }

    void CharacterEditorWindow::Save() {
        std::string name = SanitizeName(character_.name);
        if (name.empty()) name = "Character";
        character_.name = name;
        std::snprintf(nameBuf_, sizeof(nameBuf_), "%s", name.c_str());
        std::error_code ec;
        std::filesystem::create_directories(kFolder, ec);
        const std::filesystem::path path = std::filesystem::path(kFolder) / ProjectPaths::FromUtf8(name + kSuffix);
        std::string error;
        if (!SaveFile(path, character_, error)) {
            status_ = error;
            return;
        }
        fileName_ = name;
        MarkSaved();
        RefreshFileList();
        status_ = "保存しました : " + std::string(kFolder) + "/" + name + kSuffix;
    }

    void CharacterEditorWindow::MarkSaved() {
        savedText_ = ToJson(character_);
        dirty_ = false;
    }

    void CharacterEditorWindow::RequestAction(std::function<void()> action) {
        if (!dirty_) { action(); return; }
        pendingAction_ = std::move(action);
        openUnsavedPopup_ = true;
    }

    void CharacterEditorWindow::DrawUnsavedPopup() {
        constexpr const char* kPopup = "保存していない変更があります###fcUnsaved";
        if (openUnsavedPopup_) {
            ImGui::OpenPopup(kPopup);
            openUnsavedPopup_ = false;
        }
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (!ImGui::BeginPopupModal(kPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
        ImGui::Text("「%s」に保存していない変更があります。", character_.name.c_str());
        ImGui::Separator();
        auto proceed = [this]() {
            auto action = std::move(pendingAction_);
            pendingAction_ = nullptr;
            if (action) action();
        };
        if (ImGui::Button("保存して続ける")) {
            Save();
            ImGui::CloseCurrentPopup();
            if (!dirty_) proceed();
        }
        ImGui::SameLine();
        if (ImGui::Button("保存せずに続ける")) {
            ImGui::CloseCurrentPopup();
            proceed();
        }
        ImGui::SameLine();
        if (ImGui::Button("キャンセル")) {
            pendingAction_ = nullptr;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // ============================================================
    // 技とキー
    // ============================================================
    Action* CharacterEditorWindow::CurrentAction() {
        if (character_.actions.empty()) return nullptr;
        action_ = Clampi(action_, 0, static_cast<int>(character_.actions.size()) - 1);
        return &character_.actions[action_];
    }

    int CharacterEditorWindow::Frames() const {
        if (character_.actions.empty()) return 1;
        const int index = Clampi(action_, 0, static_cast<int>(character_.actions.size()) - 1);
        return std::max(1, character_.actions[index].frames);
    }

    PoseKey& CharacterEditorWindow::EnsureKey() {
        Action* a = CurrentAction();
        static PoseKey dummy;
        if (!a) return dummy;
        int index = FindKey(*a, frame_);
        if (index >= 0) return a->keys[index];
        // 今のポーズでキーを作る。補間は前のキーと同じ
        Ease ease = Ease::Linear;
        for (const PoseKey& k : a->keys) if (k.frame < frame_) ease = k.ease;
        a->keys.push_back(ToKey(pose_, frame_, ease));
        SortKeys(*a);
        index = FindKey(*a, frame_);
        return a->keys[index];
    }

    PoseKey& CharacterEditorWindow::EditableKey() {
        PoseKey& key = EnsureKey();
        if (key.useStance) {
            key.useStance = false;      // 変えたキーは構えから外す (構えそのものは「今のポーズを基本の構えにする」で変える)
            status_ = std::to_string(frame_) + " F のキーを基本の構えから外しました";
        }
        return key;
    }

    void CharacterEditorWindow::LinkStance() {
        if (!CurrentAction()) return;
        PoseKey& key = EnsureKey();
        CopyStance(character_.stance, key);
        status_ = std::to_string(frame_) + " F を基本の構えにしました";
    }

    void CharacterEditorWindow::SetStanceFromCurrent() {
        if (!CurrentAction()) return;
        PoseKey stance = ToKey(pose_, 0, Ease::Linear);
        stance.useStance = false;
        character_.stance = stance;
        LinkStance();                                   // 今のフレームもつなぐ
        const int count = ApplyStance(character_);
        status_ = "基本の構えを変えました (つながったキー " + std::to_string(count) + " 個も変わりました)";
    }

    void CharacterEditorWindow::DrawStanceSection() {
        if (!ImGui::CollapsingHeader("基本の構え", ImGuiTreeNodeFlags_DefaultOpen)) return;
        int linked = 0;
        for (const Action& a : character_.actions) {
            for (const PoseKey& k : a.keys) if (k.useStance) ++linked;
        }
        ImGui::TextWrapped("このキャラの構え。つないだキー (緑の ◆) は、構えを変えると一緒に変わります。今つながっているキー : %d 個", linked);
        if (ImGui::Button("今のポーズを基本の構えにする")) SetStanceFromCurrent();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("プレビューの今のポーズを、このキャラの基本の構えにする (今のフレームもつなぐ)");
        if (ImGui::Button("今のフレームを構えにつなぐ")) LinkStance();
        ImGui::SameLine();
        if (ImGui::Button("エンジンの標準に戻す")) {
            character_.stance = DefaultPose(character_.rig);
            const int count = ApplyStance(character_);
            status_ = "基本の構えをエンジンの標準に戻しました (つながったキー " + std::to_string(count) + " 個)";
        }
    }

    void CharacterEditorWindow::AddKey() {
        if (!CurrentAction()) return;
        EnsureKey();
        status_ = "キーを打ちました : " + std::to_string(frame_) + " F";
    }

    void CharacterEditorWindow::DeleteKeyAt(int frame) {
        Action* a = CurrentAction();
        if (!a) return;
        const int index = FindKey(*a, frame);
        if (index < 0) return;
        a->keys.erase(a->keys.begin() + index);
        status_ = "キーを消しました : " + std::to_string(frame) + " F";
    }

    void CharacterEditorWindow::PastePose() {
        if (!hasClipboard_) return;
        SetPose(clipboard_);
        status_ = "ポーズを貼り付けました";
    }

    void CharacterEditorWindow::SetPose(const PoseKey& pose) {
        Action* a = CurrentAction();
        if (!a) return;
        PoseKey key = pose;
        key.frame = frame_;
        const int index = FindKey(*a, frame_);
        if (index >= 0) {
            key.ease = a->keys[index].ease;
            a->keys[index] = key;
        } else {
            a->keys.push_back(key);
            SortKeys(*a);
        }
    }

    void CharacterEditorWindow::Evaluate() {
        const Action* a = CurrentAction();
        // キーが無ければ基本の構え。pose_ はキャラの空間 (動きのずれを入れない)
        pose_ = (a && !a->keys.empty()) ? EvaluatePose(*a, character_.rig, static_cast<float>(frame_)) : ToPose(character_.stance);
        // 動き : 練習中は練習の位置、そうでなければ技の動きを最初から計算する
        motionOffset_ = Vector3();
        trail_.clear();
        contextTrail_.clear();
        if (practicing_) {
            motionOffset_ = practiceState_.position;
        } else if (showMotion_ && a) {
            SimulatePreview();
            if (!trail_.empty()) motionOffset_ = trail_[std::min<size_t>(static_cast<size_t>(frame_), trail_.size() - 1)].position;
        }
        Pose drawn = pose_;
        OffsetPose(drawn, motionOffset_);
        SolvePose(character_.rig, drawn, result_);
        BuildBodyMesh(character_.rig, result_, mesh_);

        // 見た目のモデルへ写す (キャラを開き直した・元に戻したなどでパスが変わったら読み直す)
        if (character_.model.path != modelLoadedPath_) {
            std::snprintf(modelPathBuf_, sizeof(modelPathBuf_), "%s", character_.model.path.c_str());
            LoadPreviewModel();
        }
        if (model_.skin && (showModel_ || showBones_)) {
            // 対応表・向き・寸法が変わったら作り直す
            std::string key = character_.model.path + "|" + std::to_string(character_.model.yaw) + "|" + std::to_string(character_.model.scale)
                + "|" + (character_.model.fitIK ? "1" : "0");
            for (const std::string& b : character_.model.bones) key += "|" + b;
            for (const RigPart& part : character_.rig.parts) {
                key += "|" + std::to_string(part.length) + "," + std::to_string(part.joint.x) + "," + std::to_string(part.joint.y) + "," + std::to_string(part.joint.z);
            }
            if (key != retargetKey_) {
                retargetKey_ = key;
                std::string error;
                modelStatus_ = retargeter_.Build(character_.rig, character_.model, *model_.skin, &error) ? modelInfo_ : error;
            }
            if (retargeter_.IsReady()) retargeter_.Apply(character_.rig, result_, boneWorld_);
        }
    }

    int CharacterEditorWindow::AirContextJump() const {
        // ジャンプ攻撃を見るときのジャンプ (選んだ物、無ければ JumpF → Jump → 名前が Jump で始まる物)
        if (airJump_ >= 0 && airJump_ < static_cast<int>(character_.actions.size())) return airJump_;
        for (const char* name : { "JumpF", "Jump", "JumpB" }) {
            const int i = FindAction(character_, name);
            if (i >= 0) return i;
        }
        for (int i = 0; i < static_cast<int>(character_.actions.size()); ++i) {
            if (character_.actions[i].name.rfind("Jump", 0) == 0) return i;
        }
        return -1;
    }

    void CharacterEditorWindow::SimulatePreview() {
        const Action* a = CurrentAction();
        if (!a) return;
        FighterState s;
        // 空中の技 : ジャンプの airStartFrame_ フレーム目から出したことにする
        if (a->stance == Stance::Air) {
            const int jump = AirContextJump();
            if (jump >= 0 && jump != action_) {
                StartAction(character_, s, jump);
                for (int i = 0; i < airStartFrame_ && !s.landed; ++i) {
                    contextTrail_.push_back(s.position);
                    StepFighter(character_, s);
                }
                contextTrail_.push_back(s.position);
                if (!s.airborne) {
                    // まだ地面にいる (踏み切る前) ので、空中の技は出せない
                    airContextGrounded_ = true;
                } else {
                    airContextGrounded_ = false;
                }
            }
        }
        StartAction(character_, s, action_);
        const int frames = Frames();
        // 技のフレームの分 (空中なら着地まで、最大 600 フレーム) 記録する
        for (int f = 0; f < 600; ++f) {
            TrailPoint p;
            p.position = s.position;
            p.frame = s.frame;
            p.attack = false;
            for (const HitBox& b : a->boxes) if (b.kind == BoxKind::Attack && IsBoxActive(b, s.frame)) p.attack = true;
            p.finished = s.finished;
            trail_.push_back(p);
            if (s.action != action_) break;                 // 着地などで別の技へ
            if (f >= frames - 1 && !s.airborne) break;     // 地上で技が終わった
            StepFighter(character_, s);
            if (s.landed) {
                TrailPoint land;
                land.position = s.position;
                land.frame = -1;                            // 着地
                trail_.push_back(land);
                landFrame_ = f + 1;
                break;
            }
        }
    }

    void CharacterEditorWindow::ClampSelection() {
        if (character_.actions.empty()) {
            action_ = 0;
            selBox_ = -1;
            frame_ = 0;
            return;
        }
        action_ = Clampi(action_, 0, static_cast<int>(character_.actions.size()) - 1);
        frame_ = Clampi(frame_, 0, Frames() - 1);
        const Action& a = character_.actions[action_];
        if (selBox_ >= static_cast<int>(a.boxes.size())) selBox_ = -1;
        if (selMove_ >= static_cast<int>(a.moves.size())) selMove_ = -1;
        if (selInvuln_ >= static_cast<int>(a.invuln.size())) selInvuln_ = -1;
    }

    // ============================================================
    // 全体
    // ============================================================
    void CharacterEditorWindow::Draw() {
        ImGui::SetNextWindowSize(ImVec2(1180.0f, 760.0f), ImGuiCond_FirstUseEver);
        if (!ImGui::Begin(GetName(), &isOpen_)) {
            ImGui::End();
            return;
        }

        if (practicing_) {
            // 練習中はキーボードを技の入力に使う (Esc で終わる)
            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { SetPracticing(false); status_ = "コマンドの練習を終わりました"; }
            TickPractice();
        } else {
            HandleShortcuts();
        }

        // 再生 (1 倍で 60 フレーム / 秒)
        if (playing_ && !practicing_) {
            playTime_ += ImGui::GetIO().DeltaTime * 60.0f * playSpeed_;
            while (playing_ && playTime_ >= 1.0f) {
                playTime_ -= 1.0f;
                if (frame_ + 1 < Frames()) {
                    ++frame_;
                } else if (loopPlayback_) {
                    frame_ = 0;
                } else {
                    frame_ = Frames() - 1;      // 最後で止まる
                    playing_ = false;
                }
            }
        }
        ClampSelection();
        Evaluate();

        DrawToolbar();
        ImGui::Separator();

        ImGui::BeginChild("##fcSide", ImVec2(300.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
        DrawSidePanel();
        ImGui::EndChild();
        ImGui::SameLine();

        ImGui::BeginChild("##fcMain", ImVec2(0.0f, 0.0f));
        const Action* a = CurrentAction();
        const float rows = a ? static_cast<float>(a->boxes.size() + a->invuln.size() + 1) : 0.0f;
        const float wanted = ImGui::GetFrameHeightWithSpacing() + 22.0f + 22.0f * (rows + 1.0f) + 16.0f;
        const float timelineHeight = Clampf(wanted, 90.0f, ImGui::GetContentRegionAvail().y * 0.45f);
        ImGui::BeginChild("##fcView", ImVec2(0.0f, -timelineHeight - ImGui::GetStyle().ItemSpacing.y),
            ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        DrawViewport();
        ImGui::EndChild();
        ImGui::BeginChild("##fcTimeline", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
        DrawTimeline();
        ImGui::EndChild();
        ImGui::EndChild();

        DrawUnsavedPopup();

        // ドラッグはボタンを離したら終わり
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseDown(ImGuiMouseButton_Right)
            && !ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
            drag_ = Drag::None;
        }

        // 元に戻すの記録と、保存していない変更があるか
        const bool busy = drag_ != Drag::None || EditHistoryInput::PointerBusy();
        history_.Track(character_, [](const Character& c) { return ToJson(c); }, busy);
        if (!busy && (EditHistoryInput::AnyReleased() || --dirtyCheck_ <= 0)) {
            dirty_ = ToJson(character_) != savedText_;
            dirtyCheck_ = 30;
        }
        ImGui::End();
    }

    void CharacterEditorWindow::HandleShortcuts() {
        if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) return;
        const ImGuiIO& io = ImGui::GetIO();
        if (io.WantTextInput) return;
        auto serialize = [](const Character& c) { return ToJson(c); };
        if (io.KeyCtrl) {
            if (ImGui::IsKeyPressed(ImGuiKey_S, false)) Save();
            if (ImGui::IsKeyPressed(ImGuiKey_Z, true)) { if (history_.Undo(character_, serialize)) ClampSelection(); }
            if (ImGui::IsKeyPressed(ImGuiKey_Y, true)) { if (history_.Redo(character_, serialize)) ClampSelection(); }
            if (ImGui::IsKeyPressed(ImGuiKey_C, false)) {
                clipboard_ = ToKey(pose_, frame_, Ease::Linear);
                hasClipboard_ = true;
                status_ = "ポーズをコピーしました";
            }
            if (ImGui::IsKeyPressed(ImGuiKey_V, false)) PastePose();
            if (ImGui::IsKeyPressed(ImGuiKey_D, false)) {
                Action* a = CurrentAction();
                if (a && selBox_ >= 0 && selBox_ < static_cast<int>(a->boxes.size())) {
                    HitBox copy = a->boxes[selBox_];
                    copy.x += 0.05f;
                    a->boxes.push_back(copy);
                    selBox_ = static_cast<int>(a->boxes.size()) - 1;
                }
            }
            return;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_K, false)) AddKey();
        if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
            Action* a = CurrentAction();
            if (a && selBox_ >= 0 && selBox_ < static_cast<int>(a->boxes.size())) {
                a->boxes.erase(a->boxes.begin() + selBox_);
                selBox_ = -1;
            } else {
                DeleteKeyAt(frame_);
            }
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) TogglePlay();
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true)) StepFrame(-1);
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true)) StepFrame(1);
        if (ImGui::IsKeyPressed(ImGuiKey_Home, false)) { playing_ = false; frame_ = 0; }
        if (ImGui::IsKeyPressed(ImGuiKey_End, false)) { playing_ = false; frame_ = Frames() - 1; }
        if (ImGui::IsKeyPressed(ImGuiKey_1, false)) SetCameraMode(CameraMode::Side);
        if (ImGui::IsKeyPressed(ImGuiKey_2, false)) SetCameraMode(CameraMode::Front);
        if (ImGui::IsKeyPressed(ImGuiKey_3, false)) SetCameraMode(CameraMode::Free);
        if (ImGui::IsKeyPressed(ImGuiKey_F, false)) { FrameView(); }
    }

    // ============================================================
    // 上のツールバー
    // ============================================================
    void CharacterEditorWindow::DrawToolbar() {
        ImGui::SetNextItemWidth(180.0f);
        const std::string preview = fileName_.empty() ? std::string("(まだ保存していない)") : fileName_;
        if (ImGui::BeginCombo("##fcFile", preview.c_str())) {
            if (files_.empty()) ImGui::TextDisabled("%s にキャラがありません", kFolder);
            for (const std::string& name : files_) {
                if (ImGui::Selectable(name.c_str(), name == fileName_)) {
                    RequestAction([this, name]() { OpenFile(name); });
                }
            }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemClicked()) RefreshFileList();
        ImGui::SameLine();
        if (ImGui::Button("新規")) ImGui::OpenPopup("##fcNew");
        if (ImGui::BeginPopup("##fcNew")) {
            ImGui::Text("新しいキャラの名前");
            ImGui::SetNextItemWidth(200.0f);
            ImGui::InputText("##fcNewName", newNameBuf_, sizeof(newNameBuf_));
            if (ImGui::Button("作る")) {
                const std::string name = SanitizeName(newNameBuf_);
                if (!name.empty()) {
                    ImGui::CloseCurrentPopup();
                    RequestAction([this, name]() { NewCharacter(name); });
                }
            }
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        ImGui::TextUnformatted("名前");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(150.0f);
        if (ImGui::InputText("##fcName", nameBuf_, sizeof(nameBuf_))) character_.name = nameBuf_;
        ImGui::SameLine();
        if (ImGui::Button("保存 (Ctrl+S)")) Save();
        if (dirty_) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "● 未保存");
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!history_.CanUndo());
        auto serialize = [](const Character& c) { return ToJson(c); };
        if (ImGui::Button("元に戻す")) { if (history_.Undo(character_, serialize)) ClampSelection(); }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!history_.CanRedo());
        if (ImGui::Button("やり直す")) { if (history_.Redo(character_, serialize)) ClampSelection(); }
        ImGui::EndDisabled();
        if (!status_.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", status_.c_str());
        }
    }

    // ============================================================
    // 左のパネル
    // ============================================================
    void CharacterEditorWindow::DrawSidePanel() {
        DrawActionList();
        DrawStanceSection();
        DrawPracticeSection();
        DrawActionSettings();
        DrawSelection();
        DrawAddBoxButtons();
        if (ImGui::CollapsingHeader("表示")) {
            ImGui::Checkbox("人形", &showBody_);
            ImGui::SameLine();
            ImGui::Checkbox("前後のキーの影", &showGhost_);
            for (int k = 0; k < static_cast<int>(BoxKind::kCount); ++k) {
                if (k > 0) ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_CheckMark, BoxColor(static_cast<BoxKind>(k), 1.0f));
                ImGui::Checkbox(BoxKindLabel(static_cast<BoxKind>(k)), &showBoxes_[k]);
                ImGui::PopStyleColor();
            }
        }
        DrawRigSettings();
        DrawModelSection();
    }

    void CharacterEditorWindow::DrawActionList() {
        if (!ImGui::CollapsingHeader("技", ImGuiTreeNodeFlags_DefaultOpen)) return;
        auto& actions = character_.actions;
        ImGui::BeginChild("##fcActions", ImVec2(0.0f, 150.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeY);
        for (int i = 0; i < static_cast<int>(actions.size()); ++i) {
            const Action& a = actions[i];
            char label[160];
            std::snprintf(label, sizeof(label), "%s%s%s%s##act%d", a.name.c_str(), a.command.empty() ? "" : "  [",
                a.command.c_str(), a.command.empty() ? "" : "]", i);
            if (ImGui::Selectable(label, i == action_)) {
                action_ = i;
                frame_ = Clampi(frame_, 0, std::max(1, a.frames) - 1);
                selBox_ = -1;
            }
        }
        ImGui::EndChild();

        if (ImGui::Button("移動の技を作る")) {
            const int added = AddMovementActions(character_);
            status_ = added > 0 ? "移動の技を " + std::to_string(added) + " 個作りました (しゃがみ・歩き・ジャンプ・着地・ダッシュ・バックステップ)"
                : "移動の技はもうそろっています";
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Crouch (2) / WalkF (6) / WalkB (4) / Jump (8) / JumpF (9) / JumpB (7) / Land / Dash (66) / Backstep (44)\nのうち、無い物を基本の構えから作る");
        ImGui::SameLine();
        if (ImGui::Button("+ 追加")) {
            // 始めと終わりのキーは基本の構えにつながっている
            Action a = MakeDefaultAction(character_, "Action" + std::to_string(actions.size() + 1), 30, false);
            actions.push_back(a);
            action_ = static_cast<int>(actions.size()) - 1;
            frame_ = 0;
            selBox_ = -1;
        }
        ImGui::SameLine();
        if (ImGui::Button("複製") && CurrentAction()) {
            Action copy = *CurrentAction();
            copy.name += " copy";
            actions.insert(actions.begin() + action_ + 1, copy);
            ++action_;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(actions.size() <= 1);
        if (ImGui::Button("削除")) {
            actions.erase(actions.begin() + action_);
            ClampSelection();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::ArrowButton("##fcUp", ImGuiDir_Up) && action_ > 0) {
            std::swap(actions[action_], actions[action_ - 1]);
            --action_;
        }
        ImGui::SameLine();
        if (ImGui::ArrowButton("##fcDown", ImGuiDir_Down) && action_ + 1 < static_cast<int>(actions.size())) {
            std::swap(actions[action_], actions[action_ + 1]);
            ++action_;
        }
    }

    void CharacterEditorWindow::DrawActionSettings() {
        Action* a = CurrentAction();
        if (!a || !ImGui::CollapsingHeader("技の設定", ImGuiTreeNodeFlags_DefaultOpen)) return;
        ImGui::PushItemWidth(-90.0f);
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%s", a->name.c_str());
        if (ImGui::InputText("名前", buf, sizeof(buf))) a->name = buf;
        ImGui::PopItemWidth();
        DrawCommandEditor(*a);
        ImGui::PushItemWidth(-90.0f);
        if (ImGui::BeginCombo("姿勢", StanceLabel(a->stance))) {
            for (int s = 0; s < 3; ++s) {
                if (ImGui::Selectable(StanceLabel(static_cast<Stance>(s)), a->stance == static_cast<Stance>(s))) a->stance = static_cast<Stance>(s);
            }
            ImGui::EndCombo();
        }
        if (ImGui::InputInt("フレーム数", &a->frames)) {
            a->frames = Clampi(a->frames, 1, 600);
            frame_ = Clampi(frame_, 0, a->frames - 1);
        }
        ImGui::Checkbox("ループ", &a->loop);
        ImGui::InputInt("ダメージ", &a->damage);
        ImGui::InputInt("ヒット硬直", &a->hitstun);
        ImGui::InputInt("ガード硬直", &a->blockstun);
        a->damage = std::max(0, a->damage);
        a->hitstun = std::max(0, a->hitstun);
        a->blockstun = std::max(0, a->blockstun);
        ImGui::PopItemWidth();

        // フレームデータ (攻撃判定から)
        const FrameData fd = ComputeFrameData(*a);
        if (fd.startup > 0) {
            ImGui::TextColored(ImVec4(0.55f, 0.9f, 0.55f, 1.0f), "発生 %dF", fd.startup);
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.45f, 1.0f), "持続 %dF", fd.active);
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.5f, 0.7f, 1.0f, 1.0f), "硬直 %dF", fd.recovery);
            // 持続の最初に当てたときの有利 (相手の硬直 - 自分の残りの持続と硬直)
            const int onHit = a->hitstun - (fd.active - 1) - fd.recovery;
            const int onBlock = a->blockstun - (fd.active - 1) - fd.recovery;
            ImGui::Text("ヒット %+d / ガード %+d", onHit, onBlock);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("持続の最初のフレームで当てたときの、硬直の差");
        } else {
            ImGui::TextDisabled("攻撃判定が無いので、発生・持続は出ません");
        }
        DrawMotionSettings(*a);
    }

    void CharacterEditorWindow::DrawSelection() {
        if (!ImGui::CollapsingHeader("選んでいる物", ImGuiTreeNodeFlags_DefaultOpen)) return;
        Action* a = CurrentAction();
        if (!a) return;
        if (selBox_ >= 0 && selBox_ < static_cast<int>(a->boxes.size())) {
            DrawBoxControls(selBox_);
        } else if (selMove_ >= 0 && selMove_ < static_cast<int>(a->moves.size())) {
            DrawMoveControls(selMove_);
        } else if (selInvuln_ >= 0 && selInvuln_ < static_cast<int>(a->invuln.size())) {
            DrawInvulnControls(selInvuln_);
        } else if (selPart_ >= 0) {
            DrawPartControls(selPart_);
        } else {
            ImGui::TextDisabled("プレビューで部位・丸・当たり判定をクリック");
        }
    }

    void CharacterEditorWindow::DrawPartControls(int part) {
        Action* a = CurrentAction();
        const PartInfo& info = GetPartInfo(part);
        const int keyIndex = FindKey(*a, frame_);
        ImGui::Text("%s", info.label);
        ImGui::SameLine();
        if (keyIndex >= 0 && a->keys[keyIndex].useStance) {
            ImGui::TextColored(ImVec4(0.55f, 0.95f, 0.6f, 1.0f), "◆ %d F : 基本の構え", frame_);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("基本の構えにつながっています。ここで変えると、このキーだけ構えから外れます");
        } else if (keyIndex >= 0) {
            ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.35f, 1.0f), "◆ %d F のキー", frame_);
        } else {
            ImGui::TextDisabled("キーなし (変えると自動で打ちます)");
        }

        // 見せる値 : キーがあればキー、無ければ今の補間した値
        PoseKey shown = keyIndex >= 0 ? a->keys[keyIndex] : ToKey(pose_, frame_, Ease::Linear);
        bool changed = false;
        ImGui::PushItemWidth(-90.0f);
        if (info.limb < 0) {
            if (part == Torso) {
                changed |= ImGui::DragFloat3("体の位置", &shown.root.x, 0.005f, -3.0f, 3.0f, "%.3f");
                changed |= ImGui::DragFloat3("胴の回転", &shown.torso.x, 0.5f, -180.0f, 180.0f, "%.1f°");
            } else {
                changed |= ImGui::DragFloat3("頭の回転", &shown.head.x, 0.5f, -180.0f, 180.0f, "%.1f°");
            }
        } else {
            const bool arm = info.limb == ArmL || info.limb == ArmR;
            LimbPose& lp = shown.limbs[info.limb];
            ImGui::TextDisabled("%s (IK)", GetLimbInfo(info.limb).label);
            changed |= ImGui::DragFloat3(arm ? "手首の位置" : "足首の位置", &lp.target.x, 0.005f, -3.0f, 4.0f, "%.3f");
            changed |= ImGui::SliderFloat(arm ? "ひじの向き" : "ひざの向き", &lp.swivel, -180.0f, 180.0f, "%.0f°");
            changed |= ImGui::DragFloat3(arm ? "拳の回転" : "足の向き", &lp.end.x, 0.5f, -180.0f, 180.0f, "%.1f°");
            if (!result_.reached[info.limb]) {
                ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.3f, 1.0f), "届いていません (伸ばしきっています)");
            }
        }
        ImGui::PopItemWidth();

        if (changed) {
            PoseKey& key = EditableKey();
            key.root = shown.root;
            key.torso = shown.torso;
            key.head = shown.head;
            if (info.limb >= 0) key.limbs[info.limb] = shown.limbs[info.limb];
        }

        if (ImGui::Button("キーを打つ (K)")) AddKey();
        ImGui::SameLine();
        if (ImGui::Button("基本の構えにする")) LinkStance();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("今のフレームを、このキャラの基本の構えにつなぐ (構えを変えると一緒に変わる)");
        ImGui::SameLine();
        ImGui::BeginDisabled(keyIndex < 0);
        if (ImGui::Button("このキーを消す")) DeleteKeyAt(frame_);
        ImGui::EndDisabled();
        // キーを打った・消した後なので、番号を探し直す (前の番号のままだと、消した後に範囲の外を読む)
        const int current = FindKey(*a, frame_);
        if (current >= 0) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-1.0f);
            const char* eases[] = { "Step (そのまま)", "Linear (等速)", "Smooth (ゆっくり)" };
            int ease = static_cast<int>(a->keys[current].ease);
            if (ImGui::Combo("##fcEase", &ease, eases, 3)) a->keys[current].ease = static_cast<Ease>(ease);
        }
    }

    void CharacterEditorWindow::DrawBoxControls(int index) {
        Action* a = CurrentAction();
        HitBox& b = a->boxes[index];
        ImGui::PushStyleColor(ImGuiCol_Text, BoxColor(b.kind, 1.0f));
        ImGui::Text("当たり判定 %d : %s", index, BoxKindLabel(b.kind));
        ImGui::PopStyleColor();
        ImGui::PushItemWidth(-90.0f);
        if (ImGui::BeginCombo("種類", BoxKindLabel(b.kind))) {
            for (int k = 0; k < static_cast<int>(BoxKind::kCount); ++k) {
                if (ImGui::Selectable(BoxKindLabel(static_cast<BoxKind>(k)), b.kind == static_cast<BoxKind>(k))) b.kind = static_cast<BoxKind>(k);
            }
            ImGui::EndCombo();
        }
        // ついて動く部位 (変えても、今の見た目の位置はそのまま)
        if (ImGui::BeginCombo("ついて動く", b.bone >= 0 ? GetPartInfo(b.bone).label : "なし (体の位置)")) {
            for (int p = -1; p < kPartCount; ++p) {
                const char* label = p >= 0 ? GetPartInfo(p).label : "なし (体の位置)";
                if (ImGui::Selectable(label, b.bone == p) && b.bone != p) {
                    const Rect world = EvaluateBox(b, character_.rig, result_, motionOffset_);
                    b.bone = p;
                    const Rect base = EvaluateBox(HitBox{ b.kind, 0.0f, 0.0f, b.w, b.h, b.start, b.end, p }, character_.rig, result_, motionOffset_);
                    b.x = world.x - base.x;
                    b.y = world.y - base.y;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::DragFloat2(b.bone >= 0 ? "ずれ" : "位置", &b.x, 0.005f, -5.0f, 5.0f, "%.3f");
        if (ImGui::DragFloat2("大きさ", &b.w, 0.005f, 0.01f, 5.0f, "%.3f")) {
            b.w = std::max(0.01f, b.w);
            b.h = std::max(0.01f, b.h);
        }
        int range[2] = { b.start, b.end };
        if (ImGui::DragInt2("フレーム", range, 0.2f, 0, Frames() - 1)) {
            b.start = Clampi(range[0], 0, Frames() - 1);
            b.end = Clampi(range[1], b.start, Frames() - 1);
        }
        ImGui::PopItemWidth();
        if (ImGui::Button("複製 (Ctrl+D)")) {
            HitBox copy = b;
            copy.x += 0.05f;
            a->boxes.push_back(copy);
            selBox_ = static_cast<int>(a->boxes.size()) - 1;
            return;
        }
        ImGui::SameLine();
        if (ImGui::Button("削除 (Delete)")) {
            a->boxes.erase(a->boxes.begin() + index);
            selBox_ = -1;
        }
    }

    void CharacterEditorWindow::DrawMotionSettings(Action& a) {
        ImGui::SeparatorText("動き");
        ImGui::Checkbox("動きを見る", &showMotion_);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("プレビューで、移動キー・重力の動きと軌道を見せる (切るとその場でポーズだけ)");
        if (a.stance == Stance::Air || a.inheritMotion) {
            ImGui::SameLine();
            if (ImGui::Checkbox("動きを引き継ぐ (ポーズだけ)", &a.inheritMotion)) selMove_ = -1;
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("ジャンプ攻撃 : 座標はジャンプの軌道のまま、ポーズと当たり判定だけを作る\n切ると、自分の移動キーで動く (軌道が変わる空中必殺技・急降下)");
        }
        // 着地したら移る技
        if (a.stance == Stance::Air || !a.moves.empty()) {
            ImGui::SetNextItemWidth(-90.0f);
            const std::string preview = a.landAction.empty() ? std::string("Land (標準)") : a.landAction;
            if (ImGui::BeginCombo("着地したら", preview.c_str())) {
                if (ImGui::Selectable("Land (標準)", a.landAction.empty())) a.landAction.clear();
                for (const Action& other : character_.actions) {
                    if (&other == &a || other.stance == Stance::Air) continue;
                    if (ImGui::Selectable(other.name.c_str(), a.landAction == other.name)) a.landAction = other.name;
                }
                ImGui::EndCombo();
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("急降下などの後隙は、ここで選ぶ着地の技に作る (地上で何フレーム動けないか)");
        }
        // 空中の技 : どのジャンプの何フレーム目に出すか (見るためだけ)
        if (a.stance == Stance::Air) {
            const int jump = AirContextJump();
            ImGui::SetNextItemWidth(-90.0f);
            if (ImGui::BeginCombo("見るジャンプ", jump >= 0 ? character_.actions[jump].name.c_str() : "(ジャンプが無い)")) {
                for (int i = 0; i < static_cast<int>(character_.actions.size()); ++i) {
                    const Action& other = character_.actions[i];
                    if (other.stance == Stance::Air) continue;
                    if (ImGui::Selectable(other.name.c_str(), i == jump)) airJump_ = i;
                }
                ImGui::EndCombo();
            }
            ImGui::SetNextItemWidth(-90.0f);
            ImGui::SliderInt("出すフレーム", &airStartFrame_, 1, 60, "ジャンプ %d F 目");
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("ジャンプの何フレーム目に出したかで、高さと位置が変わる。いろいろ変えて、当たり判定の届き方を見る");
            if (airContextGrounded_) ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.3f, 1.0f), "そのフレームはまだ踏み切る前です");
        }
        // 動きの結果
        if (showMotion_ && trail_.size() > 1) {
            float top = 0.0f;
            for (const TrailPoint& p : trail_) top = std::max(top, p.position.y);
            const Vector3 start = trail_.front().position;
            const Vector3 last = trail_.back().position;
            ImGui::TextDisabled("動いた距離 %.2f m / 一番高い所 %.2f m", last.x - start.x, top);
            if (trail_.back().frame < 0) ImGui::TextDisabled("%d F で着地 → %s", landFrame_,
                a.landAction.empty() ? "Land" : a.landAction.c_str());
        }
    }

    void CharacterEditorWindow::AddMoveKey() {
        Action* a = CurrentAction();
        if (!a || a->inheritMotion) return;
        int index = FindMoveKey(*a, frame_);
        if (index < 0) {
            // 前のキーの速さを引き継ぐ
            MoveKey m;
            m.frame = frame_;
            for (const MoveKey& k : a->moves) if (k.frame < frame_) m = k;
            m.frame = frame_;
            a->moves.push_back(m);
            SortMoves(*a);
            index = FindMoveKey(*a, frame_);
        }
        selMove_ = index;
        selBox_ = -1;
        selInvuln_ = -1;
        selPart_ = -1;
    }

    void CharacterEditorWindow::AddInvuln() {
        Action* a = CurrentAction();
        if (!a) return;
        Invuln v;
        v.start = frame_;
        v.end = std::min(Frames() - 1, frame_ + 4);
        v.flags = kInvulnAir;
        a->invuln.push_back(v);
        selInvuln_ = static_cast<int>(a->invuln.size()) - 1;
        selBox_ = -1;
        selMove_ = -1;
        selPart_ = -1;
    }

    void CharacterEditorWindow::DrawMoveControls(int index) {
        Action* a = CurrentAction();
        MoveKey& m = a->moves[index];
        ImGui::TextColored(ImVec4(0.55f, 0.8f, 1.0f, 1.0f), "移動キー (%d F)", m.frame);
        ImGui::PushItemWidth(-110.0f);
        int frame = m.frame;
        if (ImGui::InputInt("フレーム", &frame)) {
            frame = Clampi(frame, 0, Frames() - 1);
            if (FindMoveKey(*a, frame) < 0) {
                m.frame = frame;
                SortMoves(*a);
                selMove_ = FindMoveKey(*a, frame);
                frame_ = frame;
                ImGui::PopItemWidth();
                return;
            }
        }
        ImGui::DragFloat("前への速さ", &m.vx, 0.05f, -30.0f, 30.0f, "%.2f m/秒");
        ImGui::DragFloat("上への速さ", &m.vy, 0.05f, -30.0f, 30.0f, "%.2f m/秒");
        ImGui::PopItemWidth();
        ImGui::Checkbox("次のキーまで保つ", &m.hold);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("オン : この速さのまま進む (歩き・ダッシュ・急降下。重力は効かない)\nオフ : この瞬間に速さを入れるだけ (ジャンプの踏み切り)");
        ImGui::BeginDisabled(m.hold);
        ImGui::SameLine();
        ImGui::Checkbox("重力", &m.gravity);
        ImGui::EndDisabled();
        if (m.hold && m.vx == 0.0f && m.vy == 0.0f) ImGui::TextDisabled("速さ 0 を保つ = ここで止まる (空中なら浮いたまま)");
        if (!m.hold && m.vy > 0.0f && character_.gravity > 0.0f) {
            ImGui::TextDisabled("この速さだと 高さ %.2f m / 落ちるまで %.0f F",
                m.vy * m.vy / (2.0f * character_.gravity), 2.0f * m.vy / character_.gravity * 60.0f);
        }
        if (ImGui::Button("この移動キーを消す")) {
            a->moves.erase(a->moves.begin() + index);
            selMove_ = -1;
        }
    }

    void CharacterEditorWindow::DrawInvulnControls(int index) {
        Action* a = CurrentAction();
        Invuln& v = a->invuln[index];
        ImGui::TextColored(ImVec4(0.8f, 0.6f, 1.0f, 1.0f), "無敵 %d", index);
        int range[2] = { v.start, v.end };
        ImGui::SetNextItemWidth(-110.0f);
        if (ImGui::DragInt2("フレーム", range, 0.2f, 0, Frames() - 1)) {
            v.start = Clampi(range[0], 0, Frames() - 1);
            v.end = Clampi(range[1], v.start, Frames() - 1);
        }
        bool strike = (v.flags & kInvulnStrike) != 0, grab = (v.flags & kInvulnThrow) != 0, air = (v.flags & kInvulnAir) != 0;
        if (ImGui::Checkbox("打撃", &strike)) v.flags ^= kInvulnStrike;
        ImGui::SameLine();
        if (ImGui::Checkbox("投げ", &grab)) v.flags ^= kInvulnThrow;
        ImGui::SameLine();
        if (ImGui::Checkbox("空中攻撃 (対空)", &air)) v.flags ^= kInvulnAir;
        ImGui::TextDisabled("空中攻撃 = 相手が空中にいるときの攻撃 (ジャンプ攻撃・空中必殺技・空中投げ)");
        if (v.flags == 0) ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.3f, 1.0f), "種類が 1 つも選ばれていません");
        if (ImGui::Button("この無敵を消す")) {
            a->invuln.erase(a->invuln.begin() + index);
            selInvuln_ = -1;
        }
    }

    void CharacterEditorWindow::DrawTrail(ImDrawList* dl) {
        if (practicing_ || (!showMotion_) || trail_.size() < 2) return;
        auto at = [&](const Vector3& p, ImVec2& s) { float d = 0.0f; return Project(Vector3(p.x, p.y, 0.0f), s, d); };
        // ジャンプ攻撃のとき : 出すまでのジャンプの軌道 (灰色)
        for (size_t i = 1; i < contextTrail_.size(); ++i) {
            ImVec2 a, b;
            if (at(contextTrail_[i - 1], a) && at(contextTrail_[i], b)) dl->AddLine(a, b, IM_COL32(200, 200, 210, 90), 2.0f);
        }
        // 技の軌道 : 攻撃判定が出ているフレームは赤、着地を待っている間は青
        for (size_t i = 1; i < trail_.size(); ++i) {
            ImVec2 a, b;
            if (!at(trail_[i - 1].position, a) || !at(trail_[i].position, b)) continue;
            const ImU32 color = trail_[i - 1].attack ? IM_COL32(255, 90, 80, 230)
                : trail_[i - 1].finished ? IM_COL32(110, 160, 255, 200) : IM_COL32(120, 230, 160, 200);
            dl->AddLine(a, b, color, 2.5f);
            dl->AddCircleFilled(a, 2.0f, color);
        }
        // 着地
        if (trail_.back().frame < 0) {
            ImVec2 s;
            if (at(trail_.back().position, s)) {
                dl->AddCircle(s, 6.0f, IM_COL32(255, 255, 255, 220), 12, 2.0f);
                char text[32];
                std::snprintf(text, sizeof(text), "着地 %d F", landFrame_);
                dl->AddText(ImVec2(s.x + 8.0f, s.y - 18.0f), IM_COL32(255, 255, 255, 220), text);
            }
        }
        // 今のフレーム
        ImVec2 now;
        if (at(trail_[std::min<size_t>(static_cast<size_t>(frame_), trail_.size() - 1)].position, now)) {
            dl->AddCircleFilled(now, 4.5f, IM_COL32(255, 255, 255, 255));
        }
    }

    void CharacterEditorWindow::DrawAddBoxButtons() {
        Action* a = CurrentAction();
        if (!a || !ImGui::CollapsingHeader("足す", ImGuiTreeNodeFlags_DefaultOpen)) return;
        ImGui::BeginDisabled(a->inheritMotion);
        if (ImGui::Button("+ 移動キー")) AddMoveKey();
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip(a->inheritMotion ? "「動きを引き継ぐ」技には移動キーを打てません" : "今のフレームに移動キーを打つ");
        ImGui::SameLine();
        if (ImGui::Button("+ 無敵")) AddInvuln();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("今のフレームから 5 フレームの無敵 (種類は選んだ後に変える)");
        for (int k = 0; k < static_cast<int>(BoxKind::kCount); ++k) {
            const BoxKind kind = static_cast<BoxKind>(k);
            if (k > 0) ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, BoxColor(kind, 0.35f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, BoxColor(kind, 0.55f));
            char label[48];
            std::snprintf(label, sizeof(label), "+ %s", BoxKindLabel(kind));
            if (ImGui::Button(label)) {
                HitBox b;
                b.kind = kind;
                if (kind == BoxKind::Attack || kind == BoxKind::Throw) {
                    // 攻撃・投げ : 選んでいる部位 (無ければ右の拳) について、今のフレームから 3 フレーム
                    b.bone = selPart_ >= 0 ? selPart_ : FistR;
                    b.w = 0.24f;
                    b.h = 0.18f;
                    b.x = 0.0f;
                    b.y = 0.0f;
                    b.start = frame_;
                    b.end = std::min(Frames() - 1, frame_ + 2);
                } else {
                    b.bone = selPart_;
                    b.x = 0.0f;
                    b.y = selPart_ >= 0 ? 0.0f : 0.9f;
                    b.w = 0.3f;
                    b.h = 0.3f;
                    b.start = 0;
                    b.end = Frames() - 1;
                }
                a->boxes.push_back(b);
                selBox_ = static_cast<int>(a->boxes.size()) - 1;
            }
            ImGui::PopStyleColor(2);
        }
        ImGui::TextDisabled("部位を選んでから足すと、その部位について動きます");
    }

    // ============================================================
    // 見た目のモデル
    // ============================================================
    void CharacterEditorWindow::LoadPreviewModel() {
        model_ = CharacterEditorModel::Loaded{};
        retargetKey_.clear();
        modelLoadedPath_ = character_.model.path;
        if (character_.model.path.empty()) {
            modelStatus_.clear();
            return;
        }
        std::string error;
        if (!CharacterEditorModel::Load(character_.model.path, model_, error)) {
            modelStatus_ = error;
            return;
        }
        size_t triangles = 0;
        for (const MeshData& mesh : model_.data->meshes) triangles += mesh.vertices.size() / 3;
        modelInfo_ = "ボーン " + std::to_string(model_.skin->bones.size()) + " 本 / メッシュ " + std::to_string(model_.data->meshes.size())
            + " / 三角形 " + std::to_string(triangles) + (triangles > 60000 ? " (多いのでプレビューでは骨だけ)" : "");
        modelStatus_ = modelInfo_;
    }

    void CharacterEditorWindow::DrawModelSection() {
        if (!ImGui::CollapsingHeader("モデル (見た目)")) return;
        ModelBinding& m = character_.model;
        // 開いたキャラのモデルを読む (ファイルを開き直したときも)
        if (m.path != modelLoadedPath_) {
            std::snprintf(modelPathBuf_, sizeof(modelPathBuf_), "%s", m.path.c_str());
            LoadPreviewModel();
        }
        ImGui::TextWrapped("ボーン付きの FBX に、ここで作った動きを写します。ゲームでは、そのモデルのオブジェクトに FightCharacter を付けます。");
        ImGui::SetNextItemWidth(-60.0f);
        ImGui::InputTextWithHint("##fcModelPath", "resources/Characters/〇〇.fbx", modelPathBuf_, sizeof(modelPathBuf_));
        ImGui::SameLine();
        if (ImGui::Button("読む")) {
            m.path = modelPathBuf_;
            LoadPreviewModel();
            // 初めて読んだモデルで、対応表が空なら自動で当てはめる
            bool empty = true;
            for (const std::string& b : m.bones) if (!b.empty()) empty = false;
            if (model_.skin && empty) m.bones = GuessBones(*model_.skin);
        }
        if (!modelStatus_.empty()) ImGui::TextDisabled("%s", modelStatus_.c_str());
        if (!model_.skin) return;

        // 前の向き
        const char* fronts[] = { "+Z (奥)", "-Z (手前)", "+X (右)", "-X (左)" };
        const float yaws[] = { 90.0f, -90.0f, 0.0f, 180.0f };
        int front = 0;
        for (int i = 0; i < 4; ++i) if (std::fabs(m.yaw - yaws[i]) < 0.5f) front = i;
        ImGui::SetNextItemWidth(-110.0f);
        if (ImGui::Combo("モデルの前", &front, fronts, 4)) m.yaw = yaws[front];
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("モデルの顔が向いている向き (モデルの空間で)。プレビューで人形と同じ向き (右) を向けば合っている");
        ImGui::SetNextItemWidth(-110.0f);
        if (ImGui::DragFloat("大きさ", &m.scale, 0.005f, 0.001f, 100.0f, "%.3f")) m.scale = std::max(0.001f, m.scale);
        ImGui::Checkbox("モデルを重ねる", &showModel_);
        ImGui::SameLine();
        ImGui::Checkbox("骨", &showBones_);
        ImGui::SameLine();
        ImGui::Checkbox("人形##fcModelBody", &showBody_);
        ImGui::Checkbox("手足を IK で合わせる", &m.fitIK);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("腕・脚の長さが人形と違っても、拳・足が同じ所に届くように、モデルの長さで IK を解き直す");

        if (ImGui::Button("ボーンを自動で当てはめる")) {
            m.bones = GuessBones(*model_.skin);
            status_ = "ボーンを名前から当てはめました (違う所は下の表で直してください)";
        }
        ImGui::SameLine();
        if (ImGui::Button("人形の寸法をモデルから取る")) {
            if (FitRigToModel(character_.rig, m, *model_.skin)) status_ = "人形の寸法をモデルに合わせました (腰の高さ・肩・股関節・腕と脚の長さ)";
            else status_ = "寸法を取れませんでした (胴 (腰) のボーンを当ててください)";
        }
        // 対応表
        if (ImGui::BeginTable("##fcBoneMap", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("部位", ImGuiTableColumnFlags_WidthFixed, 70.0f);
            ImGui::TableSetupColumn("ボーン");
            for (int p = 0; p < kPartCount; ++p) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(GetPartInfo(p).label);
                ImGui::TableNextColumn();
                ImGui::PushID(p);
                ImGui::SetNextItemWidth(-1.0f);
                const std::string& current = m.bones[p];
                if (ImGui::BeginCombo("##bone", current.empty() ? "(なし : 親について動く)" : current.c_str(), ImGuiComboFlags_HeightLarge)) {
                    if (ImGui::Selectable("(なし : 親について動く)", current.empty())) m.bones[p].clear();
                    for (const SkeletalBone& bone : model_.skin->bones) {
                        if (ImGui::Selectable(bone.name.c_str(), bone.name == current)) m.bones[p] = bone.name;
                    }
                    ImGui::EndCombo();
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }

    void CharacterEditorWindow::DrawModel(ImDrawList* dl) {
        if (!model_.skin || !model_.data || !retargeter_.IsReady() || boneWorld_.size() < model_.skin->bones.size()) return;
        const SkinnedModelData& skin = *model_.skin;
        if (showModel_) {
            // 三角形が多すぎるときは描かない (プレビューは CPU で描くので)
            size_t triangles = 0;
            for (const MeshData& mesh : model_.data->meshes) triangles += mesh.vertices.size() / 3;
            if (triangles <= 60000) {
                struct Tri { ImVec2 p[3]; float depth; ImU32 color; };
                static std::vector<Tri> tris;
                tris.clear();
                const Vector3 light = Vector3::Normalize(Vector3(0.35f, 0.85f, -0.45f));
                std::vector<Matrix4x4> skinMatrices;
                for (size_t mi = 0; mi < model_.data->meshes.size(); ++mi) {
                    const MeshData& mesh = model_.data->meshes[mi];
                    const std::vector<VertexData>* verts = &mesh.vertices;
                    if (skin.IsMeshSkinned(mi)) {
                        skin.ComputeSkinMatrices(mi, boneWorld_, skinMatrices);
                        skinned_.resize(mesh.vertices.size());
                        SkinVertices(mesh.vertices, skin.meshes[mi].weights, skinMatrices, skinned_.data());
                        verts = &skinned_;
                    }
                    const Vector4& c = mesh.material.color;
                    for (size_t v = 0; v + 2 < verts->size(); v += 3) {
                        Vector3 w[3];
                        Vector3 normal;
                        for (int k = 0; k < 3; ++k) {
                            const VertexData& vd = (*verts)[v + k];
                            w[k] = retargeter_.ModelToFight(Vector3(vd.position.x, vd.position.y, vd.position.z));
                            normal += retargeter_.ModelToFight(vd.normal);
                        }
                        normal = Vector3::Length(normal) > 1.0e-6f ? Vector3::Normalize(normal) : Vector3(0.0f, 0.0f, -1.0f);
                        const Vector3 center = (w[0] + w[1] + w[2]) / 3.0f;
                        const Vector3 toEye = view_.ortho ? -view_.forward : view_.eye - center;
                        if (Vector3::Dot(normal, toEye) <= 0.0f) continue;      // 裏向き
                        Tri t;
                        bool ok = true;
                        float depth = 0.0f;
                        for (int k = 0; k < 3 && ok; ++k) {
                            float d = 0.0f;
                            ok = Project(w[k], t.p[k], d);
                            depth += d;
                        }
                        if (!ok) continue;
                        t.depth = depth / 3.0f;
                        const float lambert = std::max(0.0f, Vector3::Dot(normal, light));
                        const float k = 0.38f + 0.62f * lambert;
                        t.color = Rgb(c.x * k, c.y * k, c.z * k, 1.0f);
                        tris.push_back(t);
                    }
                }
                std::sort(tris.begin(), tris.end(), [](const Tri& a, const Tri& b) { return a.depth > b.depth; });
                for (const Tri& t : tris) dl->AddTriangleFilled(t.p[0], t.p[1], t.p[2], t.color);
            }
        }
        if (showBones_) {
            const std::vector<Vector3>& pos = retargeter_.Positions();
            for (size_t b = 0; b < skin.bones.size() && b < pos.size(); ++b) {
                const int parent = skin.bones[b].parent;
                ImVec2 a, c;
                float d0 = 0.0f, d1 = 0.0f;
                if (!Project(pos[b], a, d0)) continue;
                if (parent >= 0 && parent < static_cast<int>(pos.size()) && Project(pos[parent], c, d1)) {
                    dl->AddLine(c, a, IM_COL32(255, 220, 90, 220), 2.0f);
                }
                dl->AddCircleFilled(a, 2.5f, IM_COL32(255, 240, 160, 255));
            }
        }
    }

    void CharacterEditorWindow::DrawRigSettings() {
        if (!ImGui::CollapsingHeader("人形の寸法")) return;
        ImGui::Checkbox("左右をそろえて変える", &mirrorRig_);
        ImGui::SameLine();
        if (ImGui::SmallButton("元の寸法に戻す")) character_.rig = Rig::Default();
        for (int i = 0; i < kPartCount; ++i) {
            const PartInfo& info = GetPartInfo(i);
            if (mirrorRig_ && MirrorPart(i) >= 0 && (i == UpperArmR || i == ForearmR || i == FistR || i == ThighR || i == ShinR || i == FootR)) continue;
            ImGui::PushID(i);
            if (ImGui::TreeNode(info.label)) {
                RigPart& p = character_.rig.parts[i];
                bool changed = false;
                ImGui::PushItemWidth(-70.0f);
                const bool ownJoint = info.parent < 0 || GetPartInfo(info.parent).limb < 0;
                if (ownJoint) changed |= ImGui::DragFloat3("関節", &p.joint.x, 0.005f, -2.0f, 2.0f, "%.3f");
                changed |= ImGui::DragFloat("長さ", &p.length, 0.005f, 0.02f, 2.0f, "%.3f");
                changed |= ImGui::DragFloat("幅", &p.width, 0.005f, 0.02f, 2.0f, "%.3f");
                changed |= ImGui::DragFloat("奥行き", &p.depth, 0.005f, 0.02f, 2.0f, "%.3f");
                if (i == FootL || i == FootR || i == Head) changed |= ImGui::DragFloat("前へずらす", &p.forward, 0.005f, -1.0f, 1.0f, "%.3f");
                ImGui::PopItemWidth();
                const int other = MirrorPart(i);
                if (changed && mirrorRig_ && other >= 0) {
                    RigPart& o = character_.rig.parts[other];
                    o = p;
                    o.joint.z = -p.joint.z;
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }

    // ============================================================
    // カメラ
    // ============================================================
    void CharacterEditorWindow::FrameView() {
        // キャラと、動きの軌道が全部入るように
        float x0 = -0.5f, x1 = 0.5f, y1 = 1.9f;
        auto add = [&](const Vector3& p) {
            x0 = std::min(x0, p.x - 0.5f);
            x1 = std::max(x1, p.x + 0.5f);
            y1 = std::max(y1, p.y + 1.9f);
        };
        if (practicing_) {
            add(practiceState_.position);
            x0 = practiceState_.position.x - 1.0f;
            x1 = practiceState_.position.x + 1.0f;
        } else {
            for (const TrailPoint& p : trail_) add(p.position);
            for (const Vector3& p : contextTrail_) add(p);
        }
        const float aspect = view_.size.y > 1.0f ? view_.size.x / view_.size.y : 1.6f;
        target_ = Vector3((x0 + x1) * 0.5f, y1 * 0.5f, 0.0f);
        zoom_ = Clampf(std::max(y1 + 0.3f, (x1 - x0) / aspect + 0.3f), 2.4f, 12.0f);
    }

    void CharacterEditorWindow::SetCameraMode(CameraMode mode) {
        if (mode == CameraMode::Side) { yaw_ = 0.0f; pitch_ = 0.0f; }
        if (mode == CameraMode::Front) { yaw_ = -kPi * 0.5f; pitch_ = 0.0f; }
        if (mode == CameraMode::Free && cameraMode_ != CameraMode::Free) { yaw_ = -0.6f; pitch_ = 0.25f; }
        cameraMode_ = mode;
    }

    void CharacterEditorWindow::UpdateView(const ImVec2& min, const ImVec2& size) {
        View& v = view_;
        v.min = min;
        v.size = size;
        v.center = ImVec2(min.x + size.x * 0.5f, min.y + size.y * 0.5f);
        v.forward = Vector3(std::sin(yaw_) * std::cos(pitch_), -std::sin(pitch_), std::cos(yaw_) * std::cos(pitch_));
        v.right = Vector3::Normalize(Vector3::Cross(Vector3(0.0f, 1.0f, 0.0f), v.forward));
        v.up = Vector3::Cross(v.forward, v.right);
        v.ortho = cameraMode_ != CameraMode::Free;
        const float halfFov = 20.0f * kPi / 180.0f;
        v.scale = size.y / std::max(zoom_, 0.1f);
        v.focal = size.y * 0.5f / std::tan(halfFov);
        const float distance = v.ortho ? 20.0f : zoom_ * 0.5f / std::tan(halfFov);
        v.eye = target_ - v.forward * distance;
    }

    bool CharacterEditorWindow::Project(const Vector3& p, ImVec2& screen, float& depth) const {
        const View& v = view_;
        const Vector3 d = p - v.eye;
        const float x = Vector3::Dot(d, v.right);
        const float y = Vector3::Dot(d, v.up);
        depth = Vector3::Dot(d, v.forward);
        if (v.ortho) {
            screen = ImVec2(v.center.x + x * v.scale, v.center.y - y * v.scale);
            return true;
        }
        if (depth < 0.05f) return false;
        screen = ImVec2(v.center.x + x * v.focal / depth, v.center.y - y * v.focal / depth);
        return true;
    }

    void CharacterEditorWindow::Ray(const ImVec2& screen, Vector3& origin, Vector3& dir) const {
        const View& v = view_;
        const float dx = screen.x - v.center.x;
        const float dy = screen.y - v.center.y;
        if (v.ortho) {
            origin = v.eye + v.right * (dx / v.scale) + v.up * (-dy / v.scale);
            dir = v.forward;
        } else {
            origin = v.eye;
            dir = Vector3::Normalize(v.forward + v.right * (dx / v.focal) + v.up * (-dy / v.focal));
        }
    }

    bool CharacterEditorWindow::HitPlane(const ImVec2& screen, const Vector3& point, const Vector3& normal, Vector3& hit) const {
        Vector3 o, d;
        Ray(screen, o, d);
        const float denom = Vector3::Dot(d, normal);
        if (std::fabs(denom) < 1.0e-4f) return false;
        const float t = Vector3::Dot(point - o, normal) / denom;
        hit = o + d * t;
        return true;
    }

    float CharacterEditorWindow::PixelsToMeters(const Vector3& at, float pixels) const {
        if (view_.ortho) return pixels / view_.scale;
        const float depth = std::max(0.05f, Vector3::Dot(at - view_.eye, view_.forward));
        return pixels * depth / view_.focal;
    }

    // ============================================================
    // プレビュー
    // ============================================================
    ImU32 CharacterEditorWindow::PartColor(int part) const {
        const PartInfo& info = GetPartInfo(part);
        ImU32 c;
        if (part == Head) c = Rgb(0.88f, 0.80f, 0.72f);
        else if (part == Torso) c = Rgb(0.74f, 0.75f, 0.80f);
        else if (info.limb == ArmL || info.limb == LegL) c = Rgb(0.42f, 0.62f, 0.92f);     // 左は青
        else c = Rgb(0.93f, 0.58f, 0.34f);                                                  // 右はオレンジ
        if (part == FistL || part == FistR || part == FootL || part == FootR) c = Scale(c, 0.85f);
        if (part == selPart_) {
            const ImVec4 v = ToVec4(c);
            c = Rgb(v.x * 0.45f + 0.55f, v.y * 0.45f + 0.50f, v.z * 0.45f + 0.15f);
        }
        return c;
    }

    ImU32 CharacterEditorWindow::BoxColor(BoxKind kind, float alpha) {
        switch (kind) {
        case BoxKind::Attack: return Rgb(1.0f, 0.30f, 0.28f, alpha);
        case BoxKind::Push: return Rgb(0.95f, 0.85f, 0.25f, alpha);
        case BoxKind::Throw: return Rgb(0.75f, 0.45f, 1.0f, alpha);
        default: return Rgb(0.30f, 0.90f, 0.45f, alpha);
        }
    }

    void CharacterEditorWindow::BuildFaces() {
        faces_.clear();
        if (!showBody_) return;
        const Vector3 light = Vector3::Normalize(Vector3(0.35f, 0.85f, -0.45f));
        for (const BodyMesh::Box& box : mesh_.boxes) {
            const ImU32 base = PartColor(box.part);
            for (int f = 0; f < 6; ++f) {
                if (f == 0 && !box.capBase) continue;
                if (f == 1 && !box.capTip) continue;
                const Vector3& a = box.corners[kFaceIndex[f][0]];
                const Vector3& b = box.corners[kFaceIndex[f][1]];
                const Vector3& c = box.corners[kFaceIndex[f][2]];
                const Vector3& d = box.corners[kFaceIndex[f][3]];
                const Vector3 center = (a + b + c + d) / 4.0f;
                Vector3 n = Vector3::Cross(c - a, d - b);
                const float length = Vector3::Length(n);
                if (length < 1.0e-8f) continue;
                n = n / length;
                if (Vector3::Dot(n, center - box.center) < 0.0f) n = -n;      // 外向きにそろえる
                const Vector3 toEye = view_.ortho ? -view_.forward : view_.eye - center;
                if (Vector3::Dot(n, toEye) <= 0.0f) continue;                   // 裏向き
                Face face;
                bool ok = true;
                float depthSum = 0.0f;
                for (int k = 0; k < 4; ++k) {
                    float depth = 0.0f;
                    if (!Project(box.corners[kFaceIndex[f][k]], face.pts[k], depth)) { ok = false; break; }
                    depthSum += depth;
                }
                if (!ok) continue;
                face.depth = depthSum * 0.25f;
                const float lambert = std::max(0.0f, Vector3::Dot(n, light));
                face.fill = Scale(base, 0.42f + 0.58f * lambert);
                face.line = Scale(base, 0.35f, 0.9f);
                face.part = box.part;
                faces_.push_back(face);
            }
        }
        for (const BodyMesh::Ball& ball : mesh_.balls) {
            Face face;
            face.ball = true;
            face.part = ball.part;
            float depth = 0.0f;
            if (!Project(ball.center, face.ballCenter, depth)) continue;
            face.ballRadius = view_.ortho ? ball.radius * view_.scale : ball.radius * view_.focal / depth;
            face.depth = depth + ball.radius * 0.35f;
            // 関節の玉は、つながる親の色 (肩は上腕、首は頭)
            face.fill = Scale(PartColor(ball.part), 0.8f);
            face.line = Scale(PartColor(ball.part), 0.35f, 0.9f);
            faces_.push_back(face);
        }
        std::sort(faces_.begin(), faces_.end(), [](const Face& a, const Face& b) { return a.depth > b.depth; });
    }

    void CharacterEditorWindow::DrawGrid(ImDrawList* dl) {
        auto line = [&](const Vector3& a, const Vector3& b, ImU32 color, float thickness) {
            ImVec2 sa, sb;
            float da = 0.0f, db = 0.0f;
            if (Project(a, sa, da) && Project(b, sb, db)) dl->AddLine(sa, sb, color, thickness);
        };
        // カメラの見ている所のまわりに描く (動いて遠くへ行っても方眼がある)
        const int cx = static_cast<int>(std::floor(target_.x));
        if (cameraMode_ == CameraMode::Side) {
            // 横 : 後ろに 10 cm ごとの方眼 (当たり判定の大きさの目安)
            const int top = std::max(26, static_cast<int>((target_.y + zoom_) * 10.0f) + 1);
            for (int i = (cx - 6) * 10; i <= (cx + 6) * 10; ++i) {
                const float x = i * 0.1f;
                line(Vector3(x, 0.0f, 0.5f), Vector3(x, top * 0.1f, 0.5f), i % 5 == 0 ? IM_COL32(255, 255, 255, 34) : IM_COL32(255, 255, 255, 14), 1.0f);
            }
            for (int j = 0; j <= top; ++j) {
                const float y = j * 0.1f;
                line(Vector3(cx - 6.0f, y, 0.5f), Vector3(cx + 6.0f, y, 0.5f), j % 5 == 0 ? IM_COL32(255, 255, 255, 34) : IM_COL32(255, 255, 255, 14), 1.0f);
            }
        } else {
            // 床の方眼 (25 cm ごと)
            for (int i = -16; i <= 16; ++i) {
                const float t = i * 0.25f;
                const ImU32 c = (cx * 4 + i) == 0 ? IM_COL32(255, 255, 255, 60) : IM_COL32(255, 255, 255, 22);
                line(Vector3(cx + t, 0.0f, -2.0f), Vector3(cx + t, 0.0f, 2.0f), c, 1.0f);
            }
            for (int i = -8; i <= 8; ++i) {
                const float t = i * 0.25f;
                line(Vector3(cx - 4.0f, 0.0f, t), Vector3(cx + 4.0f, 0.0f, t), IM_COL32(255, 255, 255, 22), 1.0f);
            }
        }
        // 床の線と、前 (+X) の向き
        line(Vector3(cx - 8.0f, 0.0f, 0.0f), Vector3(cx + 8.0f, 0.0f, 0.0f), IM_COL32(200, 200, 210, 140), 2.0f);
        line(Vector3(0.0f, 0.0f, 0.0f), Vector3(0.35f, 0.0f, 0.0f), IM_COL32(255, 90, 90, 200), 3.0f);
    }

    void CharacterEditorWindow::DrawBody(ImDrawList* dl) {
        // 前後のキーの影 (線だけ)
        const Action* a = CurrentAction();
        if (showGhost_ && showBody_ && a && !playing_) {
            const PoseKey* prev = nullptr;
            const PoseKey* next = nullptr;
            for (const PoseKey& k : a->keys) {
                if (k.frame < frame_) prev = &k;
                if (k.frame > frame_ && !next) next = &k;
            }
            auto ghost = [&](const PoseKey* key, ImU32 color) {
                if (!key) return;
                PoseResult r;
                BodyMesh m;
                Pose gp = ToPose(*key);
                // 動きを見ているときは、そのキーのフレームの位置に置く
                Vector3 at = motionOffset_;
                if (!trail_.empty()) at = trail_[std::min<size_t>(static_cast<size_t>(key->frame), trail_.size() - 1)].position;
                OffsetPose(gp, at);
                SolvePose(character_.rig, gp, r);
                BuildBodyMesh(character_.rig, r, m);
                for (const BodyMesh::Box& box : m.boxes) {
                    ImVec2 s[8];
                    bool ok = true;
                    for (int k = 0; k < 8; ++k) {
                        float depth = 0.0f;
                        if (!Project(box.corners[k], s[k], depth)) { ok = false; break; }
                    }
                    if (!ok) continue;
                    for (int k = 0; k < 4; ++k) {
                        dl->AddLine(s[k], s[(k + 1) % 4], color);
                        dl->AddLine(s[k + 4], s[(k + 1) % 4 + 4], color);
                        dl->AddLine(s[k], s[k + 4], color);
                    }
                }
            };
            ghost(prev, IM_COL32(120, 170, 255, 45));
            ghost(next, IM_COL32(255, 170, 110, 45));
        }

        for (const Face& f : faces_) {
            if (f.ball) {
                dl->AddCircleFilled(f.ballCenter, f.ballRadius, f.fill, 24);
                // 上の明るい所
                const ImVec2 hl(f.ballCenter.x - f.ballRadius * 0.3f, f.ballCenter.y - f.ballRadius * 0.3f);
                dl->AddCircleFilled(hl, f.ballRadius * 0.45f, Scale(f.fill, 1.25f, 0.6f), 16);
                dl->AddCircle(f.ballCenter, f.ballRadius, f.line, 24, 1.0f);
            } else {
                dl->AddQuadFilled(f.pts[0], f.pts[1], f.pts[2], f.pts[3], f.fill);
                dl->AddQuad(f.pts[0], f.pts[1], f.pts[2], f.pts[3], f.line, 1.0f);
            }
        }
    }

    void CharacterEditorWindow::DrawBoxes(ImDrawList* dl) {
        const Action* a = CurrentAction();
        if (!a) return;
        for (int i = 0; i < static_cast<int>(a->boxes.size()); ++i) {
            const HitBox& b = a->boxes[i];
            const bool selected = i == selBox_;
            const bool active = IsBoxActive(b, frame_);
            if (!showBoxes_[static_cast<int>(b.kind)] && !selected) continue;
            if (!active && !selected) continue;
            const Rect r = EvaluateBox(b, character_.rig, result_, motionOffset_);
            const Vector3 corners[4] = {
                Vector3(r.x - r.w * 0.5f, r.y - r.h * 0.5f, 0.0f), Vector3(r.x + r.w * 0.5f, r.y - r.h * 0.5f, 0.0f),
                Vector3(r.x + r.w * 0.5f, r.y + r.h * 0.5f, 0.0f), Vector3(r.x - r.w * 0.5f, r.y + r.h * 0.5f, 0.0f),
            };
            ImVec2 s[4];
            bool ok = true;
            for (int k = 0; k < 4; ++k) {
                float depth = 0.0f;
                if (!Project(corners[k], s[k], depth)) ok = false;
            }
            if (!ok) continue;
            const float alpha = active ? 1.0f : 0.35f;
            // 押し合いは大きく体全体に重なるので、塗りを薄くする
            const float fill = b.kind == BoxKind::Push ? 0.07f : (selected ? 0.32f : 0.2f);
            dl->AddQuadFilled(s[0], s[1], s[2], s[3], BoxColor(b.kind, (selected ? std::max(fill, 0.18f) : fill) * alpha));
            dl->AddQuad(s[0], s[1], s[2], s[3], selected ? IM_COL32(255, 255, 255, 230) : BoxColor(b.kind, 0.9f * alpha), selected ? 2.5f : 1.5f);
            if (selected) {
                for (int k = 0; k < 4; ++k) dl->AddRectFilled(ImVec2(s[k].x - 3, s[k].y - 3), ImVec2(s[k].x + 3, s[k].y + 3), IM_COL32(255, 255, 255, 230));
                dl->AddText(ImVec2(std::min(s[0].x, s[3].x) + 3.0f, std::min(s[2].y, s[3].y) + 2.0f), IM_COL32(255, 255, 255, 220), BoxKindLabel(b.kind));
            }
        }
    }

    Vector3 CharacterEditorWindow::HandlePosition(int handle) const {
        // 画面の上の位置 (動きのずれを入れる)
        if (handle >= 0 && handle < kLimbCount) return pose_.limbs[handle].target + motionOffset_;
        return pose_.root + motionOffset_;
    }

    void CharacterEditorWindow::MoveHandle(int handle, const Vector3& position) {
        if (!CurrentAction()) return;
        PoseKey& key = EditableKey();
        const Vector3 local = position - motionOffset_;     // キーはキャラの空間で持つ
        if (handle >= 0 && handle < kLimbCount) key.limbs[handle].target = local;
        else key.root = local;
    }

    void CharacterEditorWindow::DrawHandles(ImDrawList* dl) {
        for (int h = 0; h <= kLimbCount; ++h) {
            ImVec2 s;
            float depth = 0.0f;
            if (!Project(HandlePosition(h), s, depth)) continue;
            if (h == kLimbCount) {
                // 足元 (体全体) : ◇
                const float r = 7.0f;
                dl->AddQuadFilled(ImVec2(s.x, s.y - r), ImVec2(s.x + r, s.y), ImVec2(s.x, s.y + r), ImVec2(s.x - r, s.y), IM_COL32(90, 220, 140, 220));
                dl->AddQuad(ImVec2(s.x, s.y - r), ImVec2(s.x + r, s.y), ImVec2(s.x, s.y + r), ImVec2(s.x - r, s.y), IM_COL32(255, 255, 255, 230), 1.5f);
                continue;
            }
            const bool left = h == ArmL || h == LegL;
            const LimbInfo& li = GetLimbInfo(h);
            const bool selected = selPart_ == li.upper || selPart_ == li.lower || selPart_ == li.end;
            const ImU32 fill = left ? IM_COL32(110, 160, 255, 230) : IM_COL32(255, 150, 80, 230);
            dl->AddCircleFilled(s, selected ? 7.5f : 6.0f, fill, 16);
            dl->AddCircle(s, selected ? 7.5f : 6.0f, result_.reached[h] ? IM_COL32(255, 255, 255, 230) : IM_COL32(255, 70, 50, 255), 16, 1.8f);
        }
    }

    int CharacterEditorWindow::PickHandle(const ImVec2& mouse) const {
        int best = -1;
        float bestDistance = 10.0f * 10.0f;
        for (int h = 0; h <= kLimbCount; ++h) {
            ImVec2 s;
            float depth = 0.0f;
            if (!Project(HandlePosition(h), s, depth)) continue;
            const float dx = s.x - mouse.x, dy = s.y - mouse.y;
            const float d2 = dx * dx + dy * dy;
            if (d2 < bestDistance) { bestDistance = d2; best = h; }
        }
        return best;
    }

    int CharacterEditorWindow::PickPart(const ImVec2& mouse) const {
        // 手前の物から
        for (auto it = faces_.rbegin(); it != faces_.rend(); ++it) {
            if (it->ball) {
                const float dx = it->ballCenter.x - mouse.x, dy = it->ballCenter.y - mouse.y;
                if (dx * dx + dy * dy <= it->ballRadius * it->ballRadius) return it->part;
            } else if (PointInQuad(it->pts, mouse)) {
                return it->part;
            }
        }
        return -1;
    }

    int CharacterEditorWindow::PickBox(const ImVec2& mouse, int& edges) const {
        edges = 0;
        const Action* a = const_cast<CharacterEditorWindow*>(this)->CurrentAction();
        if (!a || cameraMode_ == CameraMode::Front) return -1;
        Vector3 hit;
        if (!HitPlane(mouse, Vector3(0.0f, 0.0f, 0.0f), Vector3(0.0f, 0.0f, 1.0f), hit)) return -1;
        const float tol = PixelsToMeters(hit, 6.0f);
        auto test = [&](int i, int& outEdges) {
            const HitBox& b = a->boxes[i];
            if (!showBoxes_[static_cast<int>(b.kind)] && i != selBox_) return false;
            if (!IsBoxActive(b, frame_) && i != selBox_) return false;
            const Rect r = EvaluateBox(b, character_.rig, result_, motionOffset_);
            const float x0 = r.x - r.w * 0.5f, x1 = r.x + r.w * 0.5f, y0 = r.y - r.h * 0.5f, y1 = r.y + r.h * 0.5f;
            if (hit.x < x0 - tol || hit.x > x1 + tol || hit.y < y0 - tol || hit.y > y1 + tol) return false;
            outEdges = 0;
            if (std::fabs(hit.x - x0) < tol) outEdges |= 1;
            else if (std::fabs(hit.x - x1) < tol) outEdges |= 2;
            if (std::fabs(hit.y - y0) < tol) outEdges |= 4;
            else if (std::fabs(hit.y - y1) < tol) outEdges |= 8;
            return true;
        };
        // 選んでいる物を先に (重なっていても、選んだ物のふちをつかめるように)
        if (selBox_ >= 0 && selBox_ < static_cast<int>(a->boxes.size()) && test(selBox_, edges)) return selBox_;
        for (int i = static_cast<int>(a->boxes.size()) - 1; i >= 0; --i) {
            if (i == selBox_) continue;
            int e = 0;
            if (test(i, e)) { edges = e; return i; }
        }
        return -1;
    }

    void CharacterEditorWindow::DrawViewport() {
        const ImVec2 min = ImGui::GetCursorScreenPos();
        ImVec2 size = ImGui::GetContentRegionAvail();
        size.x = std::max(size.x, 50.0f);
        size.y = std::max(size.y, 50.0f);
        const ImVec2 max(min.x + size.x, min.y + size.y);
        UpdateView(min, size);

        ImGui::SetNextItemAllowOverlap();
        ImGui::InvisibleButton("##fcViewInput", size,
            ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
        const bool hovered = ImGui::IsItemHovered();

        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->PushClipRect(min, max, true);
        dl->AddRectFilledMultiColor(min, max, IM_COL32(44, 47, 56, 255), IM_COL32(44, 47, 56, 255), IM_COL32(24, 25, 30, 255), IM_COL32(24, 25, 30, 255));
        BuildFaces();
        DrawGrid(dl);
        DrawTrail(dl);
        DrawBody(dl);
        DrawModel(dl);
        DrawBoxes(dl);
        if (!practicing_) DrawHandles(dl);
        if (practicing_) DrawInputHistory(dl, ImVec2(max.x - 10.0f, min.y + 36.0f));

        // 下の情報
        const Action* a = CurrentAction();
        char info[160];
        std::snprintf(info, sizeof(info), "%s   %d / %d F%s", a ? a->name.c_str() : "-", frame_, Frames() - 1,
            (a && FindKey(*a, frame_) >= 0) ? "   ◆ キー" : "");
        dl->AddText(ImVec2(min.x + 8.0f, max.y - 22.0f), IM_COL32(230, 230, 235, 230), info);
        dl->AddText(ImVec2(min.x + 8.0f, max.y - 40.0f), IM_COL32(180, 180, 190, 150),
            "丸 : 手首・足首 (IK)  ◇ : 体  右ドラッグ : 回す  中ドラッグ : 動かす  ホイール : 寄る  Ctrl : 5cm ごと");
        dl->PopClipRect();

        // カメラのボタン (左上)
        const ImVec2 buttonsMin(min.x + 8.0f, min.y + 8.0f);
        ImGui::SetCursorScreenPos(buttonsMin);
        auto modeButton = [&](const char* label, CameraMode mode) {
            const bool on = cameraMode_ == mode;
            if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
            if (ImGui::SmallButton(label)) SetCameraMode(mode);
            if (on) ImGui::PopStyleColor();
            ImGui::SameLine();
        };
        modeButton("横 (1)", CameraMode::Side);
        modeButton("正面 (2)", CameraMode::Front);
        modeButton("自由 (3)", CameraMode::Free);
        if (ImGui::SmallButton("全体 (F)")) { FrameView(); }
        ImGui::SameLine();
        if (ImGui::SmallButton(playing_ ? "一時停止 (Space)" : "再生 (Space)")) TogglePlay();
        const ImVec2 buttonsMax(ImGui::GetItemRectMax().x + 4.0f, ImGui::GetItemRectMax().y + 4.0f);

        // ---- 操作 ----
        const ImGuiIO& io = ImGui::GetIO();
        const ImVec2 mouse = io.MousePos;
        const bool onButtons = mouse.x >= buttonsMin.x && mouse.x <= buttonsMax.x && mouse.y >= buttonsMin.y && mouse.y <= buttonsMax.y;
        const bool canStart = hovered && !onButtons && drag_ == Drag::None;

        if (hovered && io.MouseWheel != 0.0f) zoom_ = Clampf(zoom_ * std::pow(0.88f, io.MouseWheel), 0.3f, 12.0f);

        if (canStart && (ImGui::IsMouseClicked(ImGuiMouseButton_Middle) || (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && io.KeyAlt))) {
            drag_ = Drag::Pan;
        } else if (canStart && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            if (cameraMode_ != CameraMode::Free) {
                cameraMode_ = CameraMode::Free;     // 横・正面から回し始めたら、その向きのまま自由カメラにする
            }
            drag_ = Drag::Orbit;
        } else if (canStart && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && CurrentAction()) {
            playing_ = false;
            auto startHandle = [&](int handle) {
                drag_ = Drag::Handle;
                dragIndex_ = handle;
                dragOrigin_ = HandlePosition(handle);
                if (!HitPlane(mouse, dragOrigin_, view_.forward, dragStart_)) dragStart_ = dragOrigin_;
            };
            int edges = 0;
            const int handle = PickHandle(mouse);
            selMove_ = -1;
            selInvuln_ = -1;
            if (handle >= 0) {
                if (handle < kLimbCount) selPart_ = GetLimbInfo(handle).end;
                else selPart_ = Torso;
                selBox_ = -1;
                startHandle(handle);
            } else if (const int box = PickBox(mouse, edges); box >= 0) {
                selBox_ = box;
                drag_ = Drag::Box;
                dragIndex_ = box;
                dragEdges_ = edges;
                dragBox_ = CurrentAction()->boxes[box];
                HitPlane(mouse, Vector3(0.0f, 0.0f, 0.0f), Vector3(0.0f, 0.0f, 1.0f), dragStart_);
            } else if (const int part = PickPart(mouse); part >= 0) {
                selPart_ = part;
                selBox_ = -1;
                // 胴をつかむと体全体、腕・脚をつかむとその手首・足首が動く。頭は選ぶだけ
                const int limb = GetPartInfo(part).limb;
                if (part == Torso) startHandle(kLimbCount);
                else if (limb >= 0) startHandle(limb);
            } else {
                selPart_ = -1;
                selBox_ = -1;
            }
        }

        // ドラッグ中
        const ImVec2 delta = io.MouseDelta;
        switch (drag_) {
        case Drag::Orbit:
            yaw_ += delta.x * 0.01f;
            pitch_ = Clampf(pitch_ + delta.y * 0.01f, -1.45f, 1.45f);
            break;
        case Drag::Pan: {
            const float m = PixelsToMeters(target_, 1.0f);
            target_ = target_ - view_.right * (delta.x * m) + view_.up * (delta.y * m);
            break;
        }
        case Drag::Handle: {
            Vector3 hit;
            if ((delta.x != 0.0f || delta.y != 0.0f) && HitPlane(mouse, dragOrigin_, view_.forward, hit)) {
                Vector3 p = dragOrigin_ + (hit - dragStart_);
                if (io.KeyCtrl) {
                    p.x = std::round(p.x / 0.05f) * 0.05f;
                    p.y = std::round(p.y / 0.05f) * 0.05f;
                    p.z = std::round(p.z / 0.05f) * 0.05f;
                }
                MoveHandle(dragIndex_, p);
            }
            break;
        }
        case Drag::Box: {
            Action* act = CurrentAction();
            Vector3 hit;
            if (act && dragIndex_ >= 0 && dragIndex_ < static_cast<int>(act->boxes.size())
                && (delta.x != 0.0f || delta.y != 0.0f) && HitPlane(mouse, Vector3(0.0f, 0.0f, 0.0f), Vector3(0.0f, 0.0f, 1.0f), hit)) {
                float dx = hit.x - dragStart_.x;
                float dy = hit.y - dragStart_.y;
                if (io.KeyCtrl) { dx = std::round(dx / 0.05f) * 0.05f; dy = std::round(dy / 0.05f) * 0.05f; }
                HitBox& b = act->boxes[dragIndex_];
                const HitBox& o = dragBox_;
                if (dragEdges_ == 0) {
                    b.x = o.x + dx;
                    b.y = o.y + dy;
                } else {
                    float x0 = o.x - o.w * 0.5f, x1 = o.x + o.w * 0.5f, y0 = o.y - o.h * 0.5f, y1 = o.y + o.h * 0.5f;
                    if (dragEdges_ & 1) x0 = std::min(x0 + dx, x1 - 0.02f);
                    if (dragEdges_ & 2) x1 = std::max(x1 + dx, x0 + 0.02f);
                    if (dragEdges_ & 4) y0 = std::min(y0 + dy, y1 - 0.02f);
                    if (dragEdges_ & 8) y1 = std::max(y1 + dy, y0 + 0.02f);
                    b.x = (x0 + x1) * 0.5f;
                    b.y = (y0 + y1) * 0.5f;
                    b.w = x1 - x0;
                    b.h = y1 - y0;
                }
            }
            break;
        }
        default:
            break;
        }

        // ふちの上ではカーソルを変える
        if (hovered && drag_ == Drag::None) {
            int edges = 0;
            if (PickHandle(mouse) < 0 && PickBox(mouse, edges) >= 0 && edges != 0) {
                const bool horizontal = (edges & 3) != 0, vertical = (edges & 12) != 0;
                ImGui::SetMouseCursor(horizontal && vertical ? ImGuiMouseCursor_ResizeNWSE
                    : horizontal ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
            }
        }
    }

    // ============================================================
    // タイムライン
    // ============================================================
    // ============================================================
    // コマンド
    // ============================================================
    void CharacterEditorWindow::DrawDirIcon(ImDrawList* dl, const ImVec2& c, float size, int dir, ImU32 color) {
        const float r = size * 0.5f;
        dl->AddRectFilled(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), IM_COL32(40, 42, 52, 255), 3.0f);
        if (dir < 1 || dir > 9 || dir == 5) {
            dl->AddCircleFilled(c, r * 0.22f, color, 12);
            return;
        }
        // テンキー : 7 8 9 が上、1 2 3 が下
        const float dx = static_cast<float>((dir - 1) % 3 - 1);
        const float dy = static_cast<float>((dir - 1) / 3 - 1);     // 上が + (1 2 3 の段が -1、7 8 9 の段が +1)
        const float len = std::sqrt(dx * dx + dy * dy);
        const ImVec2 v(dx / len, -dy / len);                      // 画面は下が +
        const ImVec2 tip(c.x + v.x * r * 0.72f, c.y + v.y * r * 0.72f);
        const ImVec2 tail(c.x - v.x * r * 0.6f, c.y - v.y * r * 0.6f);
        const ImVec2 n(-v.y, v.x);
        const float head = r * 0.42f;
        const ImVec2 base(tip.x - v.x * head, tip.y - v.y * head);
        dl->AddLine(tail, base, color, std::max(1.5f, size * 0.12f));
        dl->AddTriangleFilled(tip, ImVec2(base.x + n.x * head * 0.75f, base.y + n.y * head * 0.75f),
            ImVec2(base.x - n.x * head * 0.75f, base.y - n.y * head * 0.75f), color);
    }

    float CharacterEditorWindow::DrawCommandIcons(ImDrawList* dl, const ImVec2& pos, const Command& command, float size) {
        float x = pos.x;
        const float cy = pos.y + size * 0.5f;
        const float gap = 2.0f;
        for (const Command::Step& step : command.steps) {
            if (step.kind == Command::Kind::Rotation) {
                // 1 回転 : 丸い矢印
                const ImVec2 c(x + size * 0.5f, cy);
                dl->AddRectFilled(ImVec2(x, pos.y), ImVec2(x + size, pos.y + size), IM_COL32(40, 42, 52, 255), 3.0f);
                dl->PathArcTo(c, size * 0.32f, 0.3f, 0.3f + kPi * 1.7f, 20);
                dl->PathStroke(IM_COL32(255, 210, 120, 255), 0, 2.0f);
                const float a = 0.3f + kPi * 1.7f;
                const ImVec2 tip(c.x + std::cos(a) * size * 0.32f, c.y + std::sin(a) * size * 0.32f);
                dl->AddCircleFilled(tip, 2.5f, IM_COL32(255, 210, 120, 255));
                x += size + gap;
            } else if (step.kind == Command::Kind::Charge) {
                // 溜め : 黄色い枠の矢印
                DrawDirIcon(dl, ImVec2(x + size * 0.5f, cy), size, step.dir, IM_COL32(255, 215, 90, 255));
                dl->AddRect(ImVec2(x, pos.y), ImVec2(x + size, pos.y + size), IM_COL32(255, 215, 90, 255), 3.0f, 0, 1.5f);
                x += size + gap;
            } else if (step.dir == 5 && command.steps.size() == 1) {
                // 通常技 (方向を問わない) : 何も描かない
            } else {
                DrawDirIcon(dl, ImVec2(x + size * 0.5f, cy), size, step.dir, IM_COL32(235, 235, 240, 255));
                x += size + gap;
            }
        }
        if (x > pos.x) {
            dl->AddText(ImVec2(x + 1.0f, cy - ImGui::GetFontSize() * 0.5f), IM_COL32(200, 200, 210, 255), "+");
            x += ImGui::CalcTextSize("+").x + 4.0f;
        }
        for (size_t i = 0; i < command.buttons.size(); ++i) {
            const uint32_t b = command.buttons[i];
            const char* label = b == kPunches ? "P" : b == kKicks ? "K" : b == kLP ? "LP" : b == kMP ? "MP" : b == kHP ? "HP"
                : b == kLK ? "LK" : b == kMK ? "MK" : "HK";
            const bool punch = (b & kPunches) != 0;
            const ImVec2 ts = ImGui::CalcTextSize(label);
            const float w = std::max(size, ts.x + 10.0f);
            dl->AddRectFilled(ImVec2(x, pos.y), ImVec2(x + w, pos.y + size), punch ? IM_COL32(200, 70, 70, 255) : IM_COL32(60, 110, 210, 255), size * 0.5f);
            dl->AddText(ImVec2(x + (w - ts.x) * 0.5f, cy - ts.y * 0.5f), IM_COL32(255, 255, 255, 255), label);
            x += w + gap;
        }
        return x - pos.x;
    }

    void CharacterEditorWindow::DrawCommandEditor(Action& a) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%s", a.command.c_str());
        ImGui::SetNextItemWidth(-90.0f);
        if (ImGui::InputTextWithHint("コマンド", "例 : 5LP / 236P / [4]6K", buf, sizeof(buf))) a.command = buf;
        if (a.command.empty()) {
            ImGui::TextDisabled("コマンドなし (技の中から呼ぶだけ)");
        } else {
            const Command c = ParseCommand(a.command);
            if (c.valid) {
                const ImVec2 pos = ImGui::GetCursorScreenPos();
                const float width = DrawCommandIcons(ImGui::GetWindowDrawList(), pos, c, 22.0f);
                ImGui::Dummy(ImVec2(width, 22.0f));
                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("%s", c.Describe().c_str());
            } else {
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "%s", c.error.c_str());
            }
        }
        if (ImGui::SmallButton("部品から作る")) ImGui::OpenPopup("##fcCommandParts");
        if (ImGui::BeginPopup("##fcCommandParts")) {
            // 今のコマンドを「方向」と「ボタン」に分ける
            size_t split = 0;
            while (split < a.command.size() && !std::isalpha(static_cast<unsigned char>(a.command[split]))) ++split;
            std::string motion = a.command.substr(0, split);
            std::string buttons = a.command.substr(split);
            bool changed = false;
            ImGui::TextDisabled("方向");
            const char* motions[][2] = {
                { "5", "通常 (方向なし)" }, { "2", "しゃがみ (下)" }, { "6", "前" }, { "4", "後ろ" }, { "3", "前下" },
                { "236", "波動 (236)" }, { "214", "竜巻 (214)" }, { "623", "昇龍 (623)" }, { "421", "逆昇龍 (421)" },
                { "41236", "半回転 (41236)" }, { "63214", "逆半回転 (63214)" }, { "22", "下下 (22)" },
                { "[4]6", "溜め 後ろ→前 ([4]6)" }, { "[2]8", "溜め 下→上 ([2]8)" }, { "360", "1 回転 (360)" },
            };
            for (int i = 0; i < static_cast<int>(sizeof(motions) / sizeof(motions[0])); ++i) {
                if (i % 3 != 0) ImGui::SameLine();
                if (ImGui::Selectable(motions[i][1], motion == motions[i][0], 0, ImVec2(150.0f, 0.0f))) {
                    motion = motions[i][0];
                    changed = true;
                }
            }
            ImGui::Separator();
            ImGui::TextDisabled("ボタン");
            const char* buttonNames[] = { "LP", "MP", "HP", "P", "PP", "LK", "MK", "HK", "K", "KK" };
            for (int i = 0; i < 10; ++i) {
                if (i % 5 != 0) ImGui::SameLine();
                if (ImGui::Selectable(buttonNames[i], buttons == buttonNames[i], 0, ImVec2(52.0f, 0.0f))) {
                    buttons = buttonNames[i];
                    changed = true;
                }
            }
            ImGui::TextDisabled("P / K = どれかのパンチ / キック、PP / KK = 2 つ同時押し");
            if (changed) {
                if (buttons.empty()) buttons = "P";
                a.command = (motion == "5" ? std::string("5") : motion) + buttons;
            }
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(?)");
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("前 (相手の方) が 6 のテンキー表記\n"
                "5LP 2MK 6HP : 通常技 (2 は 1・2・3 のどれでも)\n"
                "236P 623P 41236HP : 方向を順に (間に別の向きが入ってもよい)\n"
                "[4]6P [2]8K : 溜め  /  360P : 1 回転\n"
                "ボタン : LP MP HP LK MK HK / P K = どれか / PP KK = 同時押し / LP+LK のように + でつなぐ\n"
                "いくつも成立したら、むずかしいコマンドを優先 (1 回転 > 溜め > 方向の数。昇龍は波動より先)");
        }
    }

    int CharacterEditorWindow::IdleAction() const {
        for (int i = 0; i < static_cast<int>(character_.actions.size()); ++i) {
            if (character_.actions[i].name == "Idle") return i;
        }
        for (int i = 0; i < static_cast<int>(character_.actions.size()); ++i) {
            if (character_.actions[i].loop && character_.actions[i].stance != Stance::Air) return i;
        }
        return character_.actions.empty() ? -1 : 0;
    }

    void CharacterEditorWindow::SetPracticing(bool on) {
        if (on == practicing_) return;
        ImGuiIO& io = ImGui::GetIO();
        practicing_ = on;
        if (on) {
            playing_ = false;
            practiceHistory_.Clear();
            practiceHeld_ = 0;
            practiceTime_ = 0.0f;
            practiceLast_.clear();
            practiceState_ = FighterState();
            const int idle = IdleAction();
            if (idle >= 0) {
                StartAction(character_, practiceState_, idle);
                action_ = idle;
                frame_ = 0;
            }
            // 矢印キー・Space で ImGui の項目が動かないように、キーボードの移動を止める (終わったら戻す)
            savedNavKeyboard_ = (io.ConfigFlags & ImGuiConfigFlags_NavEnableKeyboard) != 0;
            io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
            ImGui::SetWindowFocus(GetName());
        } else {
            if (savedNavKeyboard_) io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
            target_ = Vector3(0.0f, 0.9f, 0.0f);
        }
    }

    void CharacterEditorWindow::DrawPracticeSection() {
        if (!ImGui::CollapsingHeader("コマンドの練習")) return;
        if (!practicing_) {
            if (ImGui::Button("練習を始める", ImVec2(-1.0f, 0.0f))) SetPracticing(true);
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.45f, 0.2f, 1.0f));
            if (ImGui::Button("練習を終わる (Esc)", ImVec2(-1.0f, 0.0f))) SetPracticing(false);
            ImGui::PopStyleColor();
            ImGui::Text("最後に出た技 : %s", practiceLast_.empty() ? "-" : practiceLast_.c_str());
        }
        ImGui::TextDisabled("方向 : WASD / 矢印 / テンキー (右が前)。移動の技 (歩き・ジャンプ・ダッシュ) もこれで出る");
        ImGui::TextDisabled("ボタン : U I O = 弱中強 P、J K L = 弱中強 K");
        ImGui::TextDisabled("このウィンドウを選んでいる間だけ入力を読みます");
        ImGui::Separator();
        ImGui::TextUnformatted("入力の猶予 (このキャラ全体)");
        ImGui::PushItemWidth(-130.0f);
        InputSettings& in = character_.input;
        if (ImGui::DragInt("溜めのフレーム", &in.chargeFrames, 0.2f, 1, 120)) in.chargeFrames = Clampi(in.chargeFrames, 1, 120);
        if (ImGui::DragInt("方向を入れる時間", &in.motionFrames, 0.2f, 1, 60)) in.motionFrames = Clampi(in.motionFrames, 1, 60);
        if (ImGui::DragInt("方向からボタンまで", &in.buttonBuffer, 0.2f, 0, 30)) in.buttonBuffer = Clampi(in.buttonBuffer, 0, 30);
        if (ImGui::DragFloat("重力 (m/秒²)", &character_.gravity, 0.1f, 1.0f, 80.0f, "%.1f")) character_.gravity = std::max(1.0f, character_.gravity);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("大きいほど速く落ちる。ジャンプの高さ = 上への速さ² / (2 × 重力)");
        ImGui::PopItemWidth();
    }

    void CharacterEditorWindow::TickPractice() {
        practiceTime_ += ImGui::GetIO().DeltaTime * 60.0f;
        if (practiceTime_ > 5.0f) practiceTime_ = 5.0f;     // 止まっていた後に一気に進めない
        const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
        while (practiceTime_ >= 1.0f) {
            practiceTime_ -= 1.0f;
            // ---- 入力を読む ----
            int dir = 5;
            uint32_t held = 0;
            if (focused) {
                const bool up = ImGui::IsKeyDown(ImGuiKey_W) || ImGui::IsKeyDown(ImGuiKey_UpArrow);
                const bool down = ImGui::IsKeyDown(ImGuiKey_S) || ImGui::IsKeyDown(ImGuiKey_DownArrow);
                const bool left = ImGui::IsKeyDown(ImGuiKey_A) || ImGui::IsKeyDown(ImGuiKey_LeftArrow);
                const bool right = ImGui::IsKeyDown(ImGuiKey_D) || ImGui::IsKeyDown(ImGuiKey_RightArrow);
                const int x = (right ? 1 : 0) - (left ? 1 : 0);
                const int y = (up ? 1 : 0) - (down ? 1 : 0);
                dir = 5 + x + y * 3;
                const ImGuiKey keypad[9] = { ImGuiKey_Keypad1, ImGuiKey_Keypad2, ImGuiKey_Keypad3, ImGuiKey_Keypad4, ImGuiKey_Keypad5,
                    ImGuiKey_Keypad6, ImGuiKey_Keypad7, ImGuiKey_Keypad8, ImGuiKey_Keypad9 };
                for (int k = 0; k < 9; ++k) if (ImGui::IsKeyDown(keypad[k])) dir = k + 1;
                const ImGuiKey keys[6] = { ImGuiKey_U, ImGuiKey_I, ImGuiKey_O, ImGuiKey_J, ImGuiKey_K, ImGuiKey_L };
                const uint32_t bits[6] = { kLP, kMP, kHP, kLK, kMK, kHK };
                for (int k = 0; k < 6; ++k) if (ImGui::IsKeyDown(keys[k])) held |= bits[k];
            }
            InputFrame f;
            f.dir = dir;
            f.held = held;
            f.pressed = held & ~practiceHeld_;
            practiceHeld_ = held;
            practiceHistory_.Push(f);

            // ---- 技を進める (動き・重力・着地は FightMotion) ----
            if (character_.actions.empty()) continue;
            FighterState& st = practiceState_;
            st.action = Clampi(st.action, 0, static_cast<int>(character_.actions.size()) - 1);
            const Action& current = character_.actions[st.action];
            // 技を出せるとき : 地上はループする技 (構え・しゃがみ・歩き) の間、空中はジャンプなど地上の技で跳んでいる間
            const bool isJump = current.command == "7" || current.command == "8" || current.command == "9";
            const bool ready = st.airborne ? (current.stance != Stance::Air && isJump) : current.loop;
            if (ready) {
                const int found = FindCommand(character_, practiceHistory_, true, st.airborne);
                if (found >= 0 && found != st.action) {
                    StartAction(character_, st, found);
                    practiceLast_ = character_.actions[found].name + "  (" + character_.actions[found].command + ")";
                } else if (found < 0 && !st.airborne && current.loop && !current.command.empty()) {
                    // 歩き・しゃがみ : 向きを離したら構えへ
                    StartAction(character_, st, IdleActionIndex(character_));
                }
            }
            StepFighter(character_, st);
            action_ = st.action;
            frame_ = st.frame;
        }
        // カメラは横に付いていく
        target_.x += (practiceState_.position.x - target_.x) * 0.15f;
        target_.y += (practiceState_.position.y + 0.9f - target_.y) * 0.1f;
    }

    void CharacterEditorWindow::DrawInputHistory(ImDrawList* dl, const ImVec2& topRight) {
        // 入力の履歴 (トレーニングモードのように、同じ入力をまとめて 1 行)
        struct Row { int dir; uint32_t pressed; int count; };
        std::vector<Row> rows;
        const auto& frames = practiceHistory_.Frames();
        for (auto it = frames.rbegin(); it != frames.rend() && rows.size() < 16; ++it) {
            if (!rows.empty() && rows.back().dir == it->dir && it->pressed == 0 && rows.back().pressed == 0) {
                ++rows.back().count;
            } else {
                rows.push_back(Row{ it->dir, it->pressed, 1 });
            }
        }
        const float size = 20.0f;
        const float width = 150.0f;
        const ImVec2 min(topRight.x - width, topRight.y);
        dl->AddRectFilled(min, ImVec2(topRight.x, topRight.y + 8.0f + rows.size() * (size + 3.0f)), IM_COL32(0, 0, 0, 120), 4.0f);
        float y = topRight.y + 4.0f;
        for (const Row& r : rows) {
            char count[8];
            std::snprintf(count, sizeof(count), "%d", std::min(r.count, 99));
            dl->AddText(ImVec2(min.x + 6.0f, y + 2.0f), IM_COL32(190, 190, 200, 220), count);
            DrawDirIcon(dl, ImVec2(min.x + 42.0f, y + size * 0.5f), size, r.dir, IM_COL32(235, 235, 240, 255));
            float x = min.x + 58.0f;
            const char* names[6] = { "LP", "MP", "HP", "LK", "MK", "HK" };
            for (int b = 0; b < 6; ++b) {
                if (!(r.pressed & (1u << b))) continue;
                dl->AddRectFilled(ImVec2(x, y), ImVec2(x + 26.0f, y + size), b < 3 ? IM_COL32(200, 70, 70, 255) : IM_COL32(60, 110, 210, 255), size * 0.5f);
                dl->AddText(ImVec2(x + 5.0f, y + 2.0f), IM_COL32(255, 255, 255, 255), names[b]);
                x += 28.0f;
            }
            y += size + 3.0f;
        }
        if (!practiceLast_.empty()) {
            dl->AddText(ImVec2(min.x - 220.0f, topRight.y + 4.0f), IM_COL32(255, 220, 120, 255), practiceLast_.c_str());
        }
    }

    void CharacterEditorWindow::TogglePlay() {
        if (playing_) {
            playing_ = false;
            return;
        }
        // ループしないとき、最後のフレームから再生したら最初から
        if (!loopPlayback_ && frame_ >= Frames() - 1) frame_ = 0;
        playing_ = true;
        playTime_ = 0.0f;
    }

    void CharacterEditorWindow::StepFrame(int delta) {
        playing_ = false;
        const int frames = Frames();
        frame_ = ((frame_ + delta) % frames + frames) % frames;
    }

    void CharacterEditorWindow::DrawTransport() {
        const int frames = Frames();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 4.0f));
        if (ImGui::Button("|<")) { playing_ = false; frame_ = 0; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("最初のフレーム (Home)");
        ImGui::SameLine();
        if (ImGui::ArrowButton("##fcPrev", ImGuiDir_Left)) StepFrame(-1);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("1 コマ戻る (←)");
        ImGui::SameLine();
        // 再生中は色を付ける (押すと playing_ が変わるので、押す前の状態で Push / Pop をそろえる)
        const bool wasPlaying = playing_;
        if (wasPlaying) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.45f, 0.2f, 1.0f));
        if (ImGui::Button(wasPlaying ? "一時停止###fcPlay" : "再生###fcPlay", ImVec2(80.0f, 0.0f))) TogglePlay();
        if (wasPlaying) ImGui::PopStyleColor();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("再生 / 一時停止 (Space)");
        ImGui::SameLine();
        if (ImGui::ArrowButton("##fcNext", ImGuiDir_Right)) StepFrame(1);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("1 コマ進む (→)");
        ImGui::SameLine();
        if (ImGui::Button(">|")) { playing_ = false; frame_ = frames - 1; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("最後のフレーム (End)");

        ImGui::SameLine(0.0f, 16.0f);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("フレーム");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90.0f);
        int shown = frame_;
        if (ImGui::InputInt("##fcFrame", &shown, 1, 5)) {
            playing_ = false;
            frame_ = Clampi(shown, 0, frames - 1);
        }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::Text("/ %d", frames - 1);

        ImGui::SameLine(0.0f, 16.0f);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("速さ");
        const float speeds[] = { 0.25f, 0.5f, 1.0f, 2.0f };
        const char* labels[] = { "1/4", "1/2", "1", "2" };
        for (int i = 0; i < 4; ++i) {
            ImGui::SameLine();
            const bool on = std::fabs(playSpeed_ - speeds[i]) < 1.0e-3f;
            if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
            char id[32];
            std::snprintf(id, sizeof(id), "%s##fcSpeed%d", labels[i], i);
            if (ImGui::Button(id)) playSpeed_ = speeds[i];
            if (on) ImGui::PopStyleColor();
        }
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::Checkbox("ループ", &loopPlayback_);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("オフにすると、最後のフレームで止まる");

        // 今のフレームが発生・持続・硬直のどこか
        if (const Action* a = CurrentAction()) {
            const FrameData fd = ComputeFrameData(*a);
            if (fd.startup > 0) {
                ImGui::SameLine(0.0f, 16.0f);
                ImGui::AlignTextToFramePadding();
                if (frame_ < fd.startup - 1) ImGui::TextColored(ImVec4(0.55f, 0.9f, 0.55f, 1.0f), "発生前 %d / %d", frame_ + 1, fd.startup - 1);
                else if (frame_ < fd.startup - 1 + fd.active) ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.45f, 1.0f), "持続 %d / %d", frame_ - fd.startup + 2, fd.active);
                else ImGui::TextColored(ImVec4(0.5f, 0.7f, 1.0f, 1.0f), "硬直 %d / %d", frame_ - fd.startup + 2 - fd.active, fd.recovery);
            }
        }
        ImGui::PopStyleVar();
    }

    void CharacterEditorWindow::DrawTimeline() {
        Action* a = CurrentAction();
        if (!a) {
            ImGui::TextDisabled("技がありません");
            return;
        }
        DrawTransport();
        const float labelWidth = 130.0f;
        const float rulerHeight = 22.0f;
        const float rowHeight = 22.0f;
        const int frames = Frames();
        // 行 : 0 ポーズ / 1 移動 / 無敵 / 当たり判定
        const int invulnCount = static_cast<int>(a->invuln.size());
        const int boxCount = static_cast<int>(a->boxes.size());
        const int firstInvulnRow = 2;
        const int firstBoxRow = firstInvulnRow + invulnCount;
        const int rowCount = firstBoxRow + boxCount;
        const ImVec2 min = ImGui::GetCursorScreenPos();
        const float width = std::max(ImGui::GetContentRegionAvail().x, 200.0f);
        const float height = rulerHeight + rowHeight * rowCount;
        const float x0 = min.x + labelWidth;
        const float pxPerFrame = std::max(3.0f, (width - labelWidth - 8.0f) / static_cast<float>(frames));

        ImGui::SetNextItemAllowOverlap();
        ImGui::InvisibleButton("##fcTimelineInput", ImVec2(width, height), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        const bool hovered = ImGui::IsItemHovered();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImGuiIO& io = ImGui::GetIO();
        const ImVec2 mouse = io.MousePos;

        auto cellX = [&](int f) { return x0 + static_cast<float>(f) * pxPerFrame; };
        auto frameAt = [&](float x) { return Clampi(static_cast<int>(std::floor((x - x0) / pxPerFrame)), 0, frames - 1); };
        auto rowY = [&](int row) { return min.y + rulerHeight + rowHeight * static_cast<float>(row); };

        // ---- 目盛り と 発生 / 持続 / 硬直 の帯 ----
        const FrameData fd = ComputeFrameData(*a);
        for (int f = 0; f < frames; ++f) {
            const float x = cellX(f);
            ImU32 band = IM_COL32(255, 255, 255, f % 2 == 0 ? 10 : 4);
            if (fd.startup > 0) {
                if (f < fd.startup - 1) band = IM_COL32(90, 200, 110, 90);
                else if (f < fd.startup - 1 + fd.active) band = IM_COL32(235, 80, 70, 130);
                else band = IM_COL32(80, 130, 230, 90);
            }
            dl->AddRectFilled(ImVec2(x, min.y + 12.0f), ImVec2(x + pxPerFrame - 1.0f, min.y + rulerHeight - 2.0f), band);
            const int step = pxPerFrame >= 12.0f ? 5 : 10;
            if (f % step == 0) {
                char num[8];
                std::snprintf(num, sizeof(num), "%d", f);
                dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.8f, ImVec2(x + 1.0f, min.y - 1.0f), IM_COL32(200, 200, 210, 200), num);
            }
        }
        dl->AddText(ImVec2(min.x + 4.0f, min.y + 3.0f), IM_COL32(200, 200, 210, 200), "フレーム");

        // ---- 行 ----
        auto rowBackground = [&](int row, const char* label, ImU32 color, bool selected) {
            const float y = rowY(row);
            dl->AddRectFilled(ImVec2(min.x, y), ImVec2(min.x + width, y + rowHeight - 1.0f),
                selected ? IM_COL32(255, 255, 255, 22) : IM_COL32(255, 255, 255, row % 2 == 0 ? 8 : 3));
            dl->AddText(ImVec2(min.x + 6.0f, y + 3.0f), color, label);
        };
        auto drawBar = [&](int row, int start, int end, ImU32 fill, ImU32 line) {
            const float y = rowY(row);
            const ImVec2 p0(cellX(start), y + 3.0f), p1(cellX(end) + pxPerFrame - 1.0f, y + rowHeight - 4.0f);
            dl->AddRectFilled(p0, p1, fill, 3.0f);
            dl->AddRect(p0, p1, line, 3.0f);
        };
        rowBackground(0, "ポーズ", IM_COL32(255, 220, 120, 230), false);
        rowBackground(1, a->inheritMotion ? "移動 (引き継ぐ)" : "移動", IM_COL32(120, 200, 255, 230), selMove_ >= 0);
        for (int i = 0; i < invulnCount; ++i) {
            const Invuln& v = a->invuln[i];
            char label[64];
            std::snprintf(label, sizeof(label), "無敵 %s%s%s", (v.flags & kInvulnStrike) ? "打" : "", (v.flags & kInvulnThrow) ? "投" : "",
                (v.flags & kInvulnAir) ? "空" : "");
            rowBackground(firstInvulnRow + i, label, IM_COL32(210, 150, 255, 255), i == selInvuln_);
            drawBar(firstInvulnRow + i, v.start, v.end, IM_COL32(170, 100, 240, i == selInvuln_ ? 190 : 120),
                i == selInvuln_ ? IM_COL32(255, 255, 255, 220) : IM_COL32(210, 150, 255, 230));
        }
        for (int i = 0; i < boxCount; ++i) {
            const HitBox& b = a->boxes[i];
            char label[64];
            std::snprintf(label, sizeof(label), "%s%s%s", BoxKindLabel(b.kind), b.bone >= 0 ? " / " : "", b.bone >= 0 ? GetPartInfo(b.bone).label : "");
            rowBackground(firstBoxRow + i, label, BoxColor(b.kind, 1.0f), i == selBox_);
            drawBar(firstBoxRow + i, b.start, b.end, BoxColor(b.kind, i == selBox_ ? 0.75f : 0.5f),
                i == selBox_ ? IM_COL32(255, 255, 255, 220) : BoxColor(b.kind, 0.9f));
        }
        // ポーズのキー (◆)
        const float keyY = rowY(0) + rowHeight * 0.5f;
        int hoveredKey = -1;
        for (int i = 0; i < static_cast<int>(a->keys.size()); ++i) {
            const PoseKey& k = a->keys[i];
            if (k.frame < 0 || k.frame >= frames) continue;
            const float cx = cellX(k.frame) + pxPerFrame * 0.5f;
            const float r = 6.0f;
            const bool current = k.frame == frame_;
            if (std::fabs(mouse.x - cx) <= r + 1.0f && std::fabs(mouse.y - keyY) <= r + 1.0f) hoveredKey = i;
            // 基本の構えにつながったキーは緑
            const ImU32 color = k.useStance ? (current ? IM_COL32(150, 255, 170, 255) : IM_COL32(90, 210, 120, 230))
                : (current ? IM_COL32(255, 230, 120, 255) : IM_COL32(230, 190, 90, 220));
            dl->AddQuadFilled(ImVec2(cx, keyY - r), ImVec2(cx + r, keyY), ImVec2(cx, keyY + r), ImVec2(cx - r, keyY), color);
            if (k.ease == Ease::Step) dl->AddRect(ImVec2(cx - 2, keyY - 2), ImVec2(cx + 2, keyY + 2), IM_COL32(40, 40, 40, 255));
        }
        // 移動キー (保つキーは次のキーまで線を引く。速さの向きを小さな矢印で)
        const float moveY = rowY(1) + rowHeight * 0.5f;
        int hoveredMove = -1;
        if (!a->inheritMotion) {
            for (int i = 0; i < static_cast<int>(a->moves.size()); ++i) {
                const MoveKey& m = a->moves[i];
                if (m.frame < 0 || m.frame >= frames) continue;
                const float cx = cellX(m.frame) + pxPerFrame * 0.5f;
                if (m.hold) {
                    const int next = i + 1 < static_cast<int>(a->moves.size()) ? a->moves[i + 1].frame : frames;
                    const bool still = m.vx == 0.0f && m.vy == 0.0f;
                    dl->AddLine(ImVec2(cx, moveY), ImVec2(cellX(std::min(next, frames)), moveY),
                        still ? IM_COL32(120, 200, 255, 70) : IM_COL32(120, 200, 255, 200), still ? 1.0f : 3.0f);
                }
                const float r = 6.0f;
                if (std::fabs(mouse.x - cx) <= r + 1.0f && std::fabs(mouse.y - moveY) <= r + 1.0f) hoveredMove = i;
                const bool selected = i == selMove_;
                dl->AddQuadFilled(ImVec2(cx, moveY - r), ImVec2(cx + r, moveY), ImVec2(cx, moveY + r), ImVec2(cx - r, moveY),
                    selected ? IM_COL32(200, 240, 255, 255) : IM_COL32(90, 170, 240, 240));
                // 速さの向き
                const float speed = std::sqrt(m.vx * m.vx + m.vy * m.vy);
                if (speed > 0.01f) {
                    const ImVec2 d(m.vx / speed, -m.vy / speed);
                    dl->AddLine(ImVec2(cx, moveY), ImVec2(cx + d.x * 10.0f, moveY + d.y * 10.0f), IM_COL32(255, 255, 255, 230), 1.5f);
                }
                if (!m.hold && m.gravity) dl->AddCircle(ImVec2(cx, moveY), r + 2.0f, IM_COL32(255, 255, 255, 120), 12);
            }
        } else {
            dl->AddText(ImVec2(x0 + 4.0f, rowY(1) + 3.0f), IM_COL32(150, 170, 190, 160), "前の技 (ジャンプなど) の動きのまま");
        }
        // 今のフレームの線
        const float playX = cellX(frame_) + pxPerFrame * 0.5f;
        dl->AddLine(ImVec2(playX, min.y), ImVec2(playX, min.y + height), IM_COL32(255, 255, 255, 200), 1.5f);

        // ---- 操作 ----
        const bool inLanes = mouse.x >= x0;
        const int row = static_cast<int>(std::floor((mouse.y - min.y - rulerHeight) / rowHeight));
        auto selectOnly = [&](int box, int move, int invuln) {
            selBox_ = box;
            selMove_ = move;
            selInvuln_ = invuln;
            if (box >= 0 || move >= 0 || invuln >= 0) selPart_ = -1;
        };
        // 帯 (無敵・当たり判定) をつかむ
        auto grabBar = [&](int index, bool invuln, int start, int end) {
            const float left = cellX(start), right = cellX(end) + pxPerFrame;
            if (mouse.x < left - 4.0f || mouse.x > right + 4.0f) return false;
            drag_ = Drag::Bar;
            dragIndex_ = index;
            dragBarInvuln_ = invuln;
            dragFrame_ = frameAt(mouse.x);
            dragStartA_ = start;
            dragStartB_ = end;
            if (std::fabs(mouse.x - left) <= 5.0f) dragEdges_ = 1;
            else if (std::fabs(mouse.x - right) <= 5.0f) dragEdges_ = 2;
            else dragEdges_ = 3;
            return true;
        };
        if (hovered && drag_ == Drag::None && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            playing_ = false;
            if (mouse.y < min.y + rulerHeight) {
                drag_ = Drag::Scrub;
            } else if (row == 0) {
                if (hoveredKey >= 0) {
                    frame_ = a->keys[hoveredKey].frame;
                    drag_ = Drag::Key;
                    dragFrame_ = frame_;
                } else if (inLanes) {
                    frame_ = frameAt(mouse.x);
                }
            } else if (row == 1) {
                if (hoveredMove >= 0) {
                    selectOnly(-1, hoveredMove, -1);
                    frame_ = a->moves[hoveredMove].frame;
                    drag_ = Drag::MoveKey;
                    dragFrame_ = frame_;
                } else if (inLanes) {
                    frame_ = frameAt(mouse.x);
                }
            } else if (row >= firstInvulnRow && row < firstBoxRow) {
                const int index = row - firstInvulnRow;
                selectOnly(-1, -1, index);
                if (inLanes && !grabBar(index, true, a->invuln[index].start, a->invuln[index].end)) frame_ = frameAt(mouse.x);
            } else if (row >= firstBoxRow && row < rowCount) {
                const int index = row - firstBoxRow;
                selectOnly(index, -1, -1);
                if (inLanes && !grabBar(index, false, a->boxes[index].start, a->boxes[index].end)) frame_ = frameAt(mouse.x);
            }
        }
        if (hovered && drag_ == Drag::None && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            if (row == 0) {
                if (hoveredKey >= 0) {
                    menuKeyFrame_ = a->keys[hoveredKey].frame;
                    ImGui::OpenPopup("##fcKeyMenu");
                } else if (inLanes) {
                    frame_ = frameAt(mouse.x);
                    ImGui::OpenPopup("##fcRowMenu");
                }
            } else if (row == 1 && !a->inheritMotion) {
                if (hoveredMove >= 0) {
                    selectOnly(-1, hoveredMove, -1);
                } else if (inLanes) {
                    frame_ = frameAt(mouse.x);
                    selMove_ = -1;
                }
                ImGui::OpenPopup("##fcMoveMenu");
            }
        }

        switch (drag_) {
        case Drag::Scrub:
            frame_ = frameAt(mouse.x);
            break;
        case Drag::Key: {
            const int target = frameAt(mouse.x);
            const int index = FindKey(*a, dragFrame_);
            if (index >= 0 && target != dragFrame_ && FindKey(*a, target) < 0) {
                a->keys[index].frame = target;
                SortKeys(*a);
                dragFrame_ = target;
                frame_ = target;
            }
            break;
        }
        case Drag::MoveKey: {
            const int target = frameAt(mouse.x);
            if (selMove_ >= 0 && selMove_ < static_cast<int>(a->moves.size()) && target != dragFrame_ && FindMoveKey(*a, target) < 0) {
                a->moves[selMove_].frame = target;
                SortMoves(*a);
                dragFrame_ = target;
                frame_ = target;
            }
            break;
        }
        case Drag::Bar: {
            int* start = nullptr;
            int* end = nullptr;
            if (dragBarInvuln_ && dragIndex_ >= 0 && dragIndex_ < invulnCount) {
                start = &a->invuln[dragIndex_].start;
                end = &a->invuln[dragIndex_].end;
            } else if (!dragBarInvuln_ && dragIndex_ >= 0 && dragIndex_ < boxCount) {
                start = &a->boxes[dragIndex_].start;
                end = &a->boxes[dragIndex_].end;
            }
            if (start && end) {
                const int d = frameAt(mouse.x) - dragFrame_;
                if (dragEdges_ == 1) *start = Clampi(dragStartA_ + d, 0, *end);
                else if (dragEdges_ == 2) *end = Clampi(dragStartB_ + d, *start, frames - 1);
                else {
                    const int shift = Clampi(d, -dragStartA_, frames - 1 - dragStartB_);
                    *start = dragStartA_ + shift;
                    *end = dragStartB_ + shift;
                }
            }
            break;
        }
        default:
            break;
        }

        if (ImGui::BeginPopup("##fcMoveMenu")) {
            if (selMove_ >= 0 && selMove_ < static_cast<int>(a->moves.size())) {
                ImGui::TextDisabled("%d F の移動キー", a->moves[selMove_].frame);
                if (ImGui::MenuItem("削除")) {
                    a->moves.erase(a->moves.begin() + selMove_);
                    selMove_ = -1;
                }
            } else {
                ImGui::TextDisabled("%d F", frame_);
                if (ImGui::MenuItem("ここに移動キーを打つ")) AddMoveKey();
            }
            ImGui::EndPopup();
        }
        if (ImGui::BeginPopup("##fcKeyMenu")) {
            const int index = FindKey(*a, menuKeyFrame_);
            if (index < 0) {
                ImGui::CloseCurrentPopup();
            } else {
                ImGui::TextDisabled("%d F のキー", menuKeyFrame_);
                PoseKey& k = a->keys[index];
                if (ImGui::MenuItem("Step (次のキーまでそのまま)", nullptr, k.ease == Ease::Step)) k.ease = Ease::Step;
                if (ImGui::MenuItem("Linear (等速)", nullptr, k.ease == Ease::Linear)) k.ease = Ease::Linear;
                if (ImGui::MenuItem("Smooth (ゆっくり始まりゆっくり止まる)", nullptr, k.ease == Ease::Smooth)) k.ease = Ease::Smooth;
                ImGui::Separator();
                if (k.useStance) {
                    if (ImGui::MenuItem("基本の構えから外す")) { k.useStance = false; status_ = "基本の構えから外しました"; }
                } else if (ImGui::MenuItem("基本の構えにつなぐ")) {
                    CopyStance(character_.stance, k);
                    status_ = "基本の構えにつなぎました";
                }
                if (ImGui::MenuItem("ポーズをコピー")) { clipboard_ = k; hasClipboard_ = true; }
                if (ImGui::MenuItem("削除")) DeleteKeyAt(menuKeyFrame_);
            }
            ImGui::EndPopup();
        }
        if (ImGui::BeginPopup("##fcRowMenu")) {
            ImGui::TextDisabled("%d F", frame_);
            if (ImGui::MenuItem("ここにキーを打つ", "K")) AddKey();
            if (ImGui::MenuItem("ポーズを貼り付け", "Ctrl+V", false, hasClipboard_)) PastePose();
            if (ImGui::MenuItem("基本の構えにする (つなぐ)")) LinkStance();
            ImGui::EndPopup();
        }
    }

} // namespace EGGEngine

#endif
