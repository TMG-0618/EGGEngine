#pragma once
// ============================================================================
//  InputActions : 「行動の名前」→「キーボード・マウスの入力 / ゲームパッドの入力」をまとめて管理する (Unity の Input Actions のような物)
//
//  ・ファイル : resources/InputActions.inputactions.json (プロジェクトに 1 つ。Project ウィンドウでダブルクリック、
//               または メニューの Project → Input Actions... で専用のウィンドウを開いて編集する)
//  ・スクリプト (AngelScript) :
//      if (Input::GetAction("Jump", InputPattern::Trigger)) { ... }      // 押した瞬間
//      if (Input::GetAction("Dash")) { ... }                             // 押している間 (GetActionDown / GetActionUp もある)
//      float x = Input::GetAxis("Horizontal");                           // 種類が Axis のアクション (-1 〜 1)
//  ・C++ : InputActions::Get("Jump", InputActions::Pattern::Trigger) / InputActions::Axis("Horizontal")
//
//  アクションの種類
//    Button : 割り当てた入力のどれかを押していれば押している (スティックの向き・トリガーは半分より深く倒したら)
//    Axis   : + の入力 − の入力 で -1 〜 1 (キーは 1、スティック・トリガーは倒した量)。ボタンとして調べると |値| が 0.5 以上で押している
//
//  json
//    { "version": 1, "actions": [
//        { "name": "Jump", "type": "Button", "keyboard": [ "Space" ], "gamepad": [ "A" ] },
//        { "name": "Horizontal", "type": "Axis", "keyboard": [ "D", "RightArrow" ], "keyboardNegative": [ "A", "LeftArrow" ],
//          "gamepad": [ "LeftStickRight", "DPadRight" ], "gamepadNegative": [ "LeftStickLeft", "DPadLeft" ] } ] }
//    入力の名前は KeyboardControls() / GamepadControls() の name (キーは KeyCode の名前と同じ)
// ============================================================================
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>
#include <externals/nlohmann/json.hpp>
#include "EGGEngine/Input/Input.h"
#include "EGGEngine/Core/ProjectPaths.h"
#include "EGGEngine/DebugLog/DebugLog.h"

namespace EGGEngine {

    class InputActions {
    public:
        static constexpr const char* kDefaultPath = "resources/InputActions.inputactions.json";
        static constexpr const char* kExtension = ".inputactions.json";

        enum class Type { Button = 0, Axis = 1 };
        enum class Pattern { Press = 0, Trigger = 1, Release = 2 };     // 押している間 / 押した瞬間 / 離した瞬間

        struct Action {
            std::string name;
            Type type = Type::Button;
            std::vector<std::string> keyboard;          // Button : 入力 / Axis : + の入力
            std::vector<std::string> gamepad;
            std::vector<std::string> keyboardNegative;  // Axis : − の入力
            std::vector<std::string> gamepadNegative;
        };

        // 入力 1 つ。kind : 0 = キー (DirectInput のキーコード) / 1 = マウスのボタン / 2 = パッドのボタン (XInput のビット) / 3 = パッドのアナログ
        struct Control {
            const char* name;       // json に書く名前
            const char* label;      // ウィンドウに出す名前
            const char* group;      // ウィンドウの一覧の分け方
            int kind;
            int code;
        };

        // ---------------- 入力の一覧 ----------------
        static const std::vector<Control>& KeyboardControls() {
            static const std::vector<Control> list = {
                { "A", "A", "文字", 0, 0x1E }, { "B", "B", "文字", 0, 0x30 }, { "C", "C", "文字", 0, 0x2E }, { "D", "D", "文字", 0, 0x20 },
                { "E", "E", "文字", 0, 0x12 }, { "F", "F", "文字", 0, 0x21 }, { "G", "G", "文字", 0, 0x22 }, { "H", "H", "文字", 0, 0x23 },
                { "I", "I", "文字", 0, 0x17 }, { "J", "J", "文字", 0, 0x24 }, { "K", "K", "文字", 0, 0x25 }, { "L", "L", "文字", 0, 0x26 },
                { "M", "M", "文字", 0, 0x32 }, { "N", "N", "文字", 0, 0x31 }, { "O", "O", "文字", 0, 0x18 }, { "P", "P", "文字", 0, 0x19 },
                { "Q", "Q", "文字", 0, 0x10 }, { "R", "R", "文字", 0, 0x13 }, { "S", "S", "文字", 0, 0x1F }, { "T", "T", "文字", 0, 0x14 },
                { "U", "U", "文字", 0, 0x16 }, { "V", "V", "文字", 0, 0x2F }, { "W", "W", "文字", 0, 0x11 }, { "X", "X", "文字", 0, 0x2D },
                { "Y", "Y", "文字", 0, 0x15 }, { "Z", "Z", "文字", 0, 0x2C },
                { "Alpha1", "1", "数字", 0, 0x02 }, { "Alpha2", "2", "数字", 0, 0x03 }, { "Alpha3", "3", "数字", 0, 0x04 }, { "Alpha4", "4", "数字", 0, 0x05 },
                { "Alpha5", "5", "数字", 0, 0x06 }, { "Alpha6", "6", "数字", 0, 0x07 }, { "Alpha7", "7", "数字", 0, 0x08 }, { "Alpha8", "8", "数字", 0, 0x09 },
                { "Alpha9", "9", "数字", 0, 0x0A }, { "Alpha0", "0", "数字", 0, 0x0B },
                { "Space", "Space", "よく使う", 0, 0x39 }, { "Return", "Enter", "よく使う", 0, 0x1C }, { "Escape", "Esc", "よく使う", 0, 0x01 },
                { "Tab", "Tab", "よく使う", 0, 0x0F }, { "Backspace", "Backspace", "よく使う", 0, 0x0E },
                { "LeftShift", "左 Shift", "よく使う", 0, 0x2A }, { "RightShift", "右 Shift", "よく使う", 0, 0x36 },
                { "LeftControl", "左 Ctrl", "よく使う", 0, 0x1D }, { "RightControl", "右 Ctrl", "よく使う", 0, 0x9D },
                { "LeftAlt", "左 Alt", "よく使う", 0, 0x38 }, { "RightAlt", "右 Alt", "よく使う", 0, 0xB8 },
                { "UpArrow", "↑", "矢印", 0, 0xC8 }, { "DownArrow", "↓", "矢印", 0, 0xD0 }, { "LeftArrow", "←", "矢印", 0, 0xCB }, { "RightArrow", "→", "矢印", 0, 0xCD },
                { "F1", "F1", "ファンクション", 0, 0x3B }, { "F2", "F2", "ファンクション", 0, 0x3C }, { "F3", "F3", "ファンクション", 0, 0x3D },
                { "F4", "F4", "ファンクション", 0, 0x3E }, { "F5", "F5", "ファンクション", 0, 0x3F }, { "F6", "F6", "ファンクション", 0, 0x40 },
                { "F7", "F7", "ファンクション", 0, 0x41 }, { "F8", "F8", "ファンクション", 0, 0x42 }, { "F9", "F9", "ファンクション", 0, 0x43 },
                { "F10", "F10", "ファンクション", 0, 0x44 }, { "F11", "F11", "ファンクション", 0, 0x57 }, { "F12", "F12", "ファンクション", 0, 0x58 },
                { "Insert", "Insert", "編集", 0, 0xD2 }, { "Delete", "Delete", "編集", 0, 0xD3 }, { "Home", "Home", "編集", 0, 0xC7 },
                { "End", "End", "編集", 0, 0xCF }, { "PageUp", "PageUp", "編集", 0, 0xC9 }, { "PageDown", "PageDown", "編集", 0, 0xD1 },
                { "CapsLock", "CapsLock", "編集", 0, 0x3A },
                { "Minus", "-", "記号", 0, 0x0C }, { "Equals", "= (英語配列)", "記号", 0, 0x0D }, { "Circumflex", "^ (日本語配列)", "記号", 0, 0x90 },
                { "Yen", "\\ ¥ (日本語配列)", "記号", 0, 0x7D }, { "At", "@ (日本語配列)", "記号", 0, 0x91 }, { "LeftBracket", "[", "記号", 0, 0x1A },
                { "RightBracket", "]", "記号", 0, 0x1B }, { "Semicolon", ";", "記号", 0, 0x27 }, { "Colon", ": (日本語配列)", "記号", 0, 0x92 },
                { "Apostrophe", "' (英語配列)", "記号", 0, 0x28 }, { "Grave", "` 半角/全角", "記号", 0, 0x29 }, { "Backslash", "\\ ] (英語 \\ / 日本語 ])", "記号", 0, 0x2B },
                { "Comma", ",", "記号", 0, 0x33 }, { "Period", ".", "記号", 0, 0x34 }, { "Slash", "/", "記号", 0, 0x35 },
                { "Ro", "\\ _ ろ (日本語配列)", "記号", 0, 0x73 },
                { "Keypad0", "テンキー 0", "テンキー", 0, 0x52 }, { "Keypad1", "テンキー 1", "テンキー", 0, 0x4F }, { "Keypad2", "テンキー 2", "テンキー", 0, 0x50 },
                { "Keypad3", "テンキー 3", "テンキー", 0, 0x51 }, { "Keypad4", "テンキー 4", "テンキー", 0, 0x4B }, { "Keypad5", "テンキー 5", "テンキー", 0, 0x4C },
                { "Keypad6", "テンキー 6", "テンキー", 0, 0x4D }, { "Keypad7", "テンキー 7", "テンキー", 0, 0x47 }, { "Keypad8", "テンキー 8", "テンキー", 0, 0x48 },
                { "Keypad9", "テンキー 9", "テンキー", 0, 0x49 }, { "KeypadEnter", "テンキー Enter", "テンキー", 0, 0x9C }, { "KeypadPlus", "テンキー +", "テンキー", 0, 0x4E },
                { "KeypadMinus", "テンキー -", "テンキー", 0, 0x4A }, { "KeypadMultiply", "テンキー *", "テンキー", 0, 0x37 }, { "KeypadDivide", "テンキー /", "テンキー", 0, 0xB5 },
                { "KeypadPeriod", "テンキー .", "テンキー", 0, 0x53 },
                { "MouseLeft", "マウス 左", "マウス", 1, 0 }, { "MouseRight", "マウス 右", "マウス", 1, 1 }, { "MouseMiddle", "マウス ホイール押し込み", "マウス", 1, 2 },
                { "MouseBack", "マウス 戻る", "マウス", 1, 3 }, { "MouseForward", "マウス 進む", "マウス", 1, 4 },
            };
            return list;
        }

        static const std::vector<Control>& GamepadControls() {
            static const std::vector<Control> list = {
                { "A", "A (下)", "ボタン", 2, 0x1000 }, { "B", "B (右)", "ボタン", 2, 0x2000 }, { "X", "X (左)", "ボタン", 2, 0x4000 }, { "Y", "Y (上)", "ボタン", 2, 0x8000 },
                { "LeftShoulder", "LB", "ボタン", 2, 0x0100 }, { "RightShoulder", "RB", "ボタン", 2, 0x0200 },
                { "LeftTrigger", "LT", "ボタン", 3, 8 }, { "RightTrigger", "RT", "ボタン", 3, 9 },
                { "Start", "Start (≡)", "ボタン", 2, 0x0010 }, { "Back", "Back (⧉)", "ボタン", 2, 0x0020 },
                { "LeftThumb", "L スティック押し込み (L3)", "ボタン", 2, 0x0040 }, { "RightThumb", "R スティック押し込み (R3)", "ボタン", 2, 0x0080 },
                { "DPadUp", "十字 ↑", "十字キー", 2, 0x0001 }, { "DPadDown", "十字 ↓", "十字キー", 2, 0x0002 },
                { "DPadLeft", "十字 ←", "十字キー", 2, 0x0004 }, { "DPadRight", "十字 →", "十字キー", 2, 0x0008 },
                { "LeftStickUp", "L スティック ↑", "スティック", 3, 0 }, { "LeftStickDown", "L スティック ↓", "スティック", 3, 1 },
                { "LeftStickLeft", "L スティック ←", "スティック", 3, 2 }, { "LeftStickRight", "L スティック →", "スティック", 3, 3 },
                { "RightStickUp", "R スティック ↑", "スティック", 3, 4 }, { "RightStickDown", "R スティック ↓", "スティック", 3, 5 },
                { "RightStickLeft", "R スティック ←", "スティック", 3, 6 }, { "RightStickRight", "R スティック →", "スティック", 3, 7 },
            };
            return list;
        }

        static const Control* FindControl(bool gamepad, const std::string& name) {
            for (const Control& c : gamepad ? GamepadControls() : KeyboardControls()) if (name == c.name) return &c;
            return nullptr;
        }

        // 入力 1 つの今の値 (0 〜 1)。previous = true なら 1 フレーム前
        static float ControlValue(const Control& c, bool previous) {
            const Input* in = Input::GetInstance();
            switch (c.kind) {
            case 0: {
                const uint8_t key = static_cast<uint8_t>(c.code & 0xFF);
                return (previous ? in->WasKeyDown(key) : in->IsKeyDown(key)) ? 1.0f : 0.0f;
            }
            case 1: {
                const auto b = static_cast<Input::MouseButton>(c.code);
                return (previous ? in->WasMouseButtonDown(b) : in->IsMouseButtonDown(b)) ? 1.0f : 0.0f;
            }
            case 2:
                return (in->GetPadState(previous).wButtons & static_cast<WORD>(c.code)) != 0 ? 1.0f : 0.0f;
            case 3: {
                const XINPUT_GAMEPAD& pad = in->GetPadState(previous);
                constexpr float kDeadZone = 0.2f;
                auto stick = [&](short v, float sign) {
                    const float s = (std::clamp)(v / 32767.0f, -1.0f, 1.0f) * sign;
                    return s <= kDeadZone ? 0.0f : (std::min)(1.0f, (s - kDeadZone) / (1.0f - kDeadZone));
                };
                switch (c.code) {
                case 0: return stick(pad.sThumbLY, 1.0f);
                case 1: return stick(pad.sThumbLY, -1.0f);
                case 2: return stick(pad.sThumbLX, -1.0f);
                case 3: return stick(pad.sThumbLX, 1.0f);
                case 4: return stick(pad.sThumbRY, 1.0f);
                case 5: return stick(pad.sThumbRY, -1.0f);
                case 6: return stick(pad.sThumbRX, -1.0f);
                case 7: return stick(pad.sThumbRX, 1.0f);
                case 8: return pad.bLeftTrigger / 255.0f;
                case 9: return pad.bRightTrigger / 255.0f;
                default: return 0.0f;
                }
            }
            default:
                return 0.0f;
            }
        }

        // 割り当てた入力の一番大きい値
        static float BindingsValue(const std::vector<std::string>& names, bool gamepad, bool previous) {
            float v = 0.0f;
            for (const std::string& n : names) {
                if (const Control* c = FindControl(gamepad, n)) v = (std::max)(v, ControlValue(*c, previous));
            }
            return v;
        }

        // アクションの値。Button : 0 〜 1 / Axis : -1 〜 1
        static float ActionValue(const Action& a, bool previous) {
            const float positive = (std::max)(BindingsValue(a.keyboard, false, previous), BindingsValue(a.gamepad, true, previous));
            if (a.type == Type::Button) return positive;
            const float negative = (std::max)(BindingsValue(a.keyboardNegative, false, previous), BindingsValue(a.gamepadNegative, true, previous));
            return (std::clamp)(positive - negative, -1.0f, 1.0f);
        }
        static bool ActionPressed(const Action& a, bool previous) { return std::fabs(ActionValue(a, previous)) >= 0.5f; }

        // 今のフレームで押された入力の名前 (ウィンドウの「入力して割り当て」用。無ければ空)
        static std::string FirstTriggered(bool gamepad) {
            for (const Control& c : gamepad ? GamepadControls() : KeyboardControls()) {
                if (c.kind == 1) continue;      // マウスはウィンドウをクリックするのと区別できないので、一覧から選ぶ
                if (ControlValue(c, false) >= 0.5f && ControlValue(c, true) < 0.5f) return c.name;
            }
            return std::string();
        }

        // ---------------- ファイル ----------------
        static const char* TypeName(Type t) { return t == Type::Axis ? "Axis" : "Button"; }

        static nlohmann::json ToJson(const std::vector<Action>& actions) {
            nlohmann::json list = nlohmann::json::array();
            for (const Action& a : actions) {
                nlohmann::json j;
                j["name"] = a.name;
                j["type"] = TypeName(a.type);
                j["keyboard"] = a.keyboard;
                j["gamepad"] = a.gamepad;
                if (a.type == Type::Axis) {
                    j["keyboardNegative"] = a.keyboardNegative;
                    j["gamepadNegative"] = a.gamepadNegative;
                }
                list.push_back(j);
            }
            nlohmann::json root;
            root["version"] = 1;
            root["actions"] = list;
            return root;
        }

        static std::vector<Action> FromJson(const nlohmann::json& root) {
            std::vector<Action> out;
            const auto it = root.find("actions");
            if (!root.is_object() || it == root.end() || !it->is_array()) return out;
            auto strings = [](const nlohmann::json& j, const char* key) {
                std::vector<std::string> v;
                if (const auto s = j.find(key); s != j.end() && s->is_array()) for (const auto& e : *s) if (e.is_string()) v.push_back(e.get<std::string>());
                return v;
            };
            for (const auto& j : *it) {
                if (!j.is_object()) continue;
                Action a;
                a.name = j.value("name", std::string());
                a.type = j.value("type", std::string("Button")) == "Axis" ? Type::Axis : Type::Button;
                a.keyboard = strings(j, "keyboard");
                a.gamepad = strings(j, "gamepad");
                a.keyboardNegative = strings(j, "keyboardNegative");
                a.gamepadNegative = strings(j, "gamepadNegative");
                out.push_back(std::move(a));
            }
            return out;
        }

        static bool LoadFile(const std::string& path, std::vector<Action>& out, std::string& error) {
            std::ifstream file(ProjectPaths::FromUtf8(path), std::ios::binary);
            if (!file) { error = "ファイルがありません : " + path; return false; }
            const nlohmann::json root = nlohmann::json::parse(file, nullptr, false);
            if (root.is_discarded()) { error = "json として読めません : " + path; return false; }
            out = FromJson(root);
            return true;
        }

        static bool SaveFile(const std::string& path, const std::vector<Action>& actions, std::string& error) {
            std::error_code ec;
            const std::filesystem::path p = ProjectPaths::FromUtf8(path);
            if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
            std::ofstream file(p, std::ios::binary);
            if (!file) { error = "書けません : " + path; return false; }
            file << ToJson(actions).dump(4);
            return true;
        }

        // 初めて作るときの中身 (よく使う物)
        static std::vector<Action> DefaultActions() {
            std::vector<Action> v;
            v.push_back({ "Submit", Type::Button, { "Return", "Space" }, { "A" }, {}, {} });
            v.push_back({ "Cancel", Type::Button, { "Escape", "Backspace" }, { "B" }, {}, {} });
            v.push_back({ "Pause", Type::Button, { "Escape" }, { "Start" }, {}, {} });
            v.push_back({ "Horizontal", Type::Axis, { "D", "RightArrow" }, { "LeftStickRight", "DPadRight" }, { "A", "LeftArrow" }, { "LeftStickLeft", "DPadLeft" } });
            v.push_back({ "Vertical", Type::Axis, { "W", "UpArrow" }, { "LeftStickUp", "DPadUp" }, { "S", "DownArrow" }, { "LeftStickDown", "DPadDown" } });
            return v;
        }

        // ---------------- ゲームから使う ----------------
        static InputActions* GetInstance() {
            static InputActions instance;
            return &instance;
        }

        // ファイルを読み直す (エディタのウィンドウが保存したとき)
        void Reload() {
            loaded_ = true;
            actions_.clear();
            warned_.clear();
            std::error_code ec;
            if (!std::filesystem::exists(kDefaultPath, ec)) return;
            std::string error;
            if (!LoadFile(kDefaultPath, actions_, error)) DebugLog::Warning("[InputActions] {}", error);
        }

        const Action* Find(const std::string& name) {
            if (!loaded_) Reload();
            for (const Action& a : actions_) if (a.name == name) return &a;
            return nullptr;
        }
        bool Has(const std::string& name) { return Find(name) != nullptr; }

        // 押しているか (pattern : 押している間 / 押した瞬間 / 離した瞬間)。無い名前は false (Console に 1 回だけ警告)
        bool GetButton(const std::string& name, Pattern pattern = Pattern::Press) {
            const Action* a = Find(name);
            if (!a) { Warn(name); return false; }
            const bool now = ActionPressed(*a, false);
            if (pattern == Pattern::Press) return now;
            const bool before = ActionPressed(*a, true);
            return pattern == Pattern::Trigger ? (now && !before) : (!now && before);
        }

        // -1 〜 1 (Button なら 0 〜 1)。found : その名前のアクションがあったか
        float GetAxis(const std::string& name, bool* found = nullptr) {
            const Action* a = Find(name);
            if (found) *found = a != nullptr;
            return a ? ActionValue(*a, false) : 0.0f;
        }

        static bool Get(const std::string& name, Pattern pattern = Pattern::Press) { return GetInstance()->GetButton(name, pattern); }
        static float Axis(const std::string& name) {
            bool found = false;
            const float v = GetInstance()->GetAxis(name, &found);
            if (!found) GetInstance()->Warn(name);
            return v;
        }

        const std::vector<Action>& GetActions() { if (!loaded_) Reload(); return actions_; }

    private:
        void Warn(const std::string& name) {
            if (!warned_.insert(name).second) return;
            DebugLog::Warning("[InputActions] アクション「{}」がありません ({} に追加してください)", name, kDefaultPath);
        }

        std::vector<Action> actions_;
        bool loaded_ = false;
        std::set<std::string> warned_;
    };

}
