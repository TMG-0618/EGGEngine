#pragma once
// ============================================================================
//  InputActionsWindow : Input Actions (resources/InputActions.inputactions.json) を編集するウィンドウ (エディタだけ)
//
//  開き方 : Project ウィンドウで *.inputactions.json をダブルクリック / メニューの Project → Input Actions...
//  ・1 行 = 1 つのアクション。名前・種類 (Button / Axis)・キーボード / マウスの入力・ゲームパッドの入力
//  ・入力の欄の「+」(または入力の名前) をクリック → 一覧から選ぶ / 「入力して割り当て」で、押したキー・ボタンにする
//  ・変えるとすぐ保存し、ゲーム (InputActions) も読み直す
//  ・右の「テスト」に、今その行動が押されているか (Axis は値) が出る
// ============================================================================
#include <cstdio>
#include <string>
#include <vector>
#include "externals/imgui/imgui.h"
#include "EGGEngine/Input/InputActions.h"

namespace EGGEngine {

    class InputActionsWindow {
    public:
        static InputActionsWindow* GetInstance() {
            static InputActionsWindow instance;
            return &instance;
        }

        // ImGui::BeginMainMenuBar() の中で呼ぶ (Project メニューに足す)
        void DrawMenu() {
            if (ImGui::BeginMenu("Project")) {
                if (ImGui::MenuItem("Input Actions...")) Open(InputActions::kDefaultPath);
                ImGui::EndMenu();
            }
        }

        // エディタの起動時 : プロジェクトに resources/InputActions.inputactions.json が無ければ、よく使うアクションを入れて作る
        //   (Project ウィンドウにいつも出るように)
        static void EnsureDefaultFile() {
            std::error_code ec;
            if (std::filesystem::exists(ProjectPaths::FromUtf8(InputActions::kDefaultPath), ec)) return;
            std::string error;
            if (InputActions::SaveFile(InputActions::kDefaultPath, InputActions::DefaultActions(), error)) {
                DebugLog::Log("[InputActions] {} を作りました (Project ウィンドウでダブルクリックして編集)", InputActions::kDefaultPath);
            } else {
                DebugLog::Warning("[InputActions] {}", error);
            }
        }

        // path のファイルを開く (無ければ、よく使うアクションを入れて作る)
        void Open(const std::string& rawPath) {
            open_ = true;
            focus_ = true;
            const std::string path = Normalize(rawPath);
            if (path == path_ && loaded_) return;
            path_ = path;
            loaded_ = true;
            error_.clear();
            listening_ = false;
            std::error_code ec;
            if (!std::filesystem::exists(ProjectPaths::FromUtf8(path_), ec)) {
                actions_ = InputActions::DefaultActions();
                Save();
                return;
            }
            if (!InputActions::LoadFile(path_, actions_, error_)) actions_.clear();
        }

        // ImGui::EndMainMenuBar() の後で毎フレーム呼ぶ
        void Draw() {
            if (!open_) return;
            ImGui::SetNextWindowSize(ImVec2(900.0f, 520.0f), ImGuiCond_FirstUseEver);
            if (focus_) { ImGui::SetNextWindowFocus(); focus_ = false; }
            if (!ImGui::Begin("Input Actions###InputActionsWindow", &open_)) { ImGui::End(); return; }
            bool changed = false;

            ImGui::TextDisabled("%s", path_.c_str());
            if (path_ != InputActions::kDefaultPath) {
                ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "ゲームが読むのは %s です (このファイルは読みません)", InputActions::kDefaultPath);
            }
            if (!error_.empty()) ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", error_.c_str());
            ImGui::TextDisabled("スクリプト : if (Input::GetAction(\"名前\", InputPattern::Trigger)) / Input::GetAction(\"名前\") / Input::GetAxis(\"名前\")");
            if (ImGui::Button("+ アクションを追加")) {
                InputActions::Action a;
                a.name = UniqueName("NewAction");
                actions_.push_back(a);
                changed = true;
            }
            ImGui::SameLine();
            if (ImGui::Button("ファイルから読み直す")) { loaded_ = false; Open(path_); }
            ImGui::Separator();

            const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_BordersOuter |
                ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;
            int removeIndex = -1, moveFrom = -1, moveTo = -1;
            if (ImGui::BeginTable("##actions", 6, flags)) {
                ImGui::TableSetupScrollFreeze(0, 1);
                ImGui::TableSetupColumn("アクションの名前", ImGuiTableColumnFlags_WidthStretch, 1.1f);
                ImGui::TableSetupColumn("種類", ImGuiTableColumnFlags_WidthFixed, 90.0f);
                ImGui::TableSetupColumn("キーボード・マウス", ImGuiTableColumnFlags_WidthStretch, 1.6f);
                ImGui::TableSetupColumn("ゲームパッド", ImGuiTableColumnFlags_WidthStretch, 1.6f);
                ImGui::TableSetupColumn("テスト", ImGuiTableColumnFlags_WidthFixed, 70.0f);
                ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 70.0f);
                ImGui::TableHeadersRow();

                for (int i = 0; i < static_cast<int>(actions_.size()); ++i) {
                    InputActions::Action& a = actions_[i];
                    ImGui::PushID(i);
                    ImGui::TableNextRow();

                    // 名前
                    ImGui::TableSetColumnIndex(0);
                    char buffer[128];
                    std::snprintf(buffer, sizeof(buffer), "%s", a.name.c_str());
                    ImGui::SetNextItemWidth(-1.0f);
                    if (ImGui::InputText("##name", buffer, sizeof(buffer))) { a.name = buffer; changed = true; }
                    if (a.name.empty()) ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "名前が空です");
                    else if (CountName(a.name) > 1) ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "同じ名前があります");

                    // 種類
                    ImGui::TableSetColumnIndex(1);
                    int type = static_cast<int>(a.type);
                    ImGui::SetNextItemWidth(-1.0f);
                    if (ImGui::Combo("##type", &type, "Button\0Axis\0")) { a.type = static_cast<InputActions::Type>(type); changed = true; }
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Button : 押した / 押している / 離した (GetAction)\nAxis : + の入力 − の入力 で -1 〜 1 (GetAxis)。移動など");

                    // 入力
                    const bool axis = a.type == InputActions::Type::Axis;
                    ImGui::TableSetColumnIndex(2);
                    if (axis) ImGui::TextDisabled("+");
                    changed |= DrawBindings(i, 0, a.keyboard, false);
                    if (axis) { ImGui::TextDisabled("−"); changed |= DrawBindings(i, 2, a.keyboardNegative, false); }
                    ImGui::TableSetColumnIndex(3);
                    if (axis) ImGui::TextDisabled("+");
                    changed |= DrawBindings(i, 1, a.gamepad, true);
                    if (axis) { ImGui::TextDisabled("−"); changed |= DrawBindings(i, 3, a.gamepadNegative, true); }

                    // テスト (今押されているか)
                    ImGui::TableSetColumnIndex(4);
                    const float value = InputActions::ActionValue(a, false);
                    if (axis) {
                        ImGui::Text("%+.2f", value);
                    } else {
                        const bool on = value >= 0.5f;
                        ImGui::TextColored(on ? ImVec4(0.3f, 1.0f, 0.4f, 1.0f) : ImVec4(0.5f, 0.5f, 0.5f, 1.0f), on ? "● ON" : "○");
                    }

                    // 並べ替え・消す
                    ImGui::TableSetColumnIndex(5);
                    ImGui::BeginDisabled(i == 0);
                    if (ImGui::SmallButton("↑")) { moveFrom = i; moveTo = i - 1; }
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    ImGui::BeginDisabled(i + 1 >= static_cast<int>(actions_.size()));
                    if (ImGui::SmallButton("↓")) { moveFrom = i; moveTo = i + 1; }
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    if (ImGui::SmallButton("×")) removeIndex = i;
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            if (moveFrom >= 0) { std::swap(actions_[moveFrom], actions_[moveTo]); changed = true; }
            if (removeIndex >= 0) { actions_.erase(actions_.begin() + removeIndex); changed = true; listening_ = false; }

            if (changed) Save();
            ImGui::End();
        }

    private:
        // 入力の欄 1 つ (list : 0 = キーボード / 1 = パッド / 2 = キーボードの − / 3 = パッドの −)
        bool DrawBindings(int actionIndex, int list, std::vector<std::string>& names, bool gamepad) {
            bool changed = false;
            ImGui::PushID(list);
            int removeAt = -1;
            for (int k = 0; k < static_cast<int>(names.size()); ++k) {
                ImGui::PushID(k);
                const InputActions::Control* c = InputActions::FindControl(gamepad, names[k]);
                const std::string label = c ? std::string(c->label) : names[k] + " (?)";
                if (k > 0) ImGui::SameLine();
                // 入力の名前をクリック → 一覧から選び直す / 右の × で外す
                if (!c) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.2f, 0.2f, 1.0f));
                if (ImGui::SmallButton(label.c_str())) OpenPicker(actionIndex, list, k);
                if (!c) ImGui::PopStyleColor();
                if (ImGui::IsItemHovered()) ImGui::SetTooltip(c ? "%s  (クリックで変える)" : "%s : 知らない入力の名前です (クリックで選び直す)", names[k].c_str());
                ImGui::SameLine(0.0f, 1.0f);
                if (ImGui::SmallButton("x")) removeAt = k;
                ImGui::PopID();
            }
            if (!names.empty()) ImGui::SameLine();
            if (ImGui::SmallButton("+")) OpenPicker(actionIndex, list, -1);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("入力を足す");
            if (pickerOpenRequest_ && pickAction_ == actionIndex && pickList_ == list) {
                ImGui::OpenPopup("##picker");
                pickerOpenRequest_ = false;
            }
            if (ImGui::BeginPopup("##picker")) {
                if (pickAction_ == actionIndex && pickList_ == list) {
                    std::string chosen;
                    DrawPicker(gamepad, chosen);
                    if (!chosen.empty()) {
                        if (pickSlot_ >= 0 && pickSlot_ < static_cast<int>(names.size())) names[pickSlot_] = chosen;
                        else if (std::find(names.begin(), names.end(), chosen) == names.end()) names.push_back(chosen);
                        changed = true;
                        listening_ = false;
                        ImGui::CloseCurrentPopup();
                    }
                }
                ImGui::EndPopup();
            } else if (pickAction_ == actionIndex && pickList_ == list && !pickerOpenRequest_) {
                listening_ = false;     // 一覧が閉じた
            }
            if (removeAt >= 0) { names.erase(names.begin() + removeAt); changed = true; }
            ImGui::PopID();
            return changed;
        }

        void OpenPicker(int actionIndex, int list, int slot) {
            pickAction_ = actionIndex;
            pickList_ = list;
            pickSlot_ = slot;
            pickerOpenRequest_ = true;
            listening_ = false;
            filter_[0] = '\0';
        }

        // 入力の一覧 (グループごと)。選んだら chosen に名前
        void DrawPicker(bool gamepad, std::string& chosen) {
            // 押して割り当て
            if (listening_) {
                ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), gamepad ? "パッドのボタン・スティック・トリガーを入力してください..." : "キーを押してください...");
                if (ImGui::Button("やめる")) listening_ = false;
                const std::string pressed = InputActions::FirstTriggered(gamepad);
                if (!pressed.empty()) { chosen = pressed; return; }
                ImGui::Separator();
            } else if (ImGui::Button(gamepad ? "入力して割り当て (パッドを押す)" : "入力して割り当て (キーを押す)")) {
                listening_ = true;
            }
            ImGui::SetNextItemWidth(220.0f);
            ImGui::InputTextWithHint("##filter", "探す (例 : Space / 左 / LB)", filter_, sizeof(filter_));
            const std::string filter = Lower(filter_);
            ImGui::BeginChild("##list", ImVec2(320.0f, 300.0f), ImGuiChildFlags_Borders);
            std::string group;
            for (const InputActions::Control& c : gamepad ? InputActions::GamepadControls() : InputActions::KeyboardControls()) {
                if (!filter.empty() && Lower(c.name).find(filter) == std::string::npos && Lower(c.label).find(filter) == std::string::npos) continue;
                if (group != c.group) {
                    group = c.group;
                    ImGui::SeparatorText(c.group);
                }
                char line[160];
                std::snprintf(line, sizeof(line), "%s##%s", c.label, c.name);
                if (ImGui::Selectable(line)) chosen = c.name;
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", c.name);
                if (ImGui::IsItemHovered() || std::string(c.label) != c.name) {
                    ImGui::SameLine(200.0f);
                    ImGui::TextDisabled("%s", c.name);
                }
            }
            ImGui::EndChild();
        }

        // プロジェクトのフォルダからの相対パス ("resources/..." の形)
        static std::string Normalize(const std::string& p) {
            namespace fs = std::filesystem;
            std::error_code ec;
            fs::path q = ProjectPaths::FromUtf8(p);
            if (q.is_absolute()) {
                const fs::path rel = q.lexically_relative(fs::current_path(ec));
                if (!rel.empty() && rel.generic_string().rfind("..", 0) != 0) q = rel;
            }
            return q.lexically_normal().generic_string();
        }

        static std::string Lower(std::string s) {
            for (char& ch : s) if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
            return s;
        }

        int CountName(const std::string& name) const {
            int n = 0;
            for (const auto& a : actions_) if (a.name == name) ++n;
            return n;
        }
        std::string UniqueName(const std::string& base) const {
            if (CountName(base) == 0) return base;
            for (int i = 1;; ++i) {
                const std::string name = base + std::to_string(i);
                if (CountName(name) == 0) return name;
            }
        }

        void Save() {
            error_.clear();
            if (!InputActions::SaveFile(path_, actions_, error_)) return;
            if (path_ == InputActions::kDefaultPath) InputActions::GetInstance()->Reload();     // ゲームも読み直す
        }

        bool open_ = false;
        bool focus_ = false;
        bool loaded_ = false;
        std::string path_;
        std::string error_;
        std::vector<InputActions::Action> actions_;
        // 入力の一覧
        int pickAction_ = -1, pickList_ = -1, pickSlot_ = -1;
        bool pickerOpenRequest_ = false;
        bool listening_ = false;
        char filter_[64] = {};
    };

}
