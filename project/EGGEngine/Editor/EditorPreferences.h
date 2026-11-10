#pragma once
// ============================================================
// EditorPreferences : エディタの「自分だけの設定」(ワークスペース)
//
//   ・保存先は UserSettings/ フォルダ (project の直下)。このフォルダは .gitignore で git に上げない
//     → テーマやウィンドウの配置を人それぞれに変えても、ほかの人の設定とぶつからない
//   ・UserSettings/ に置くもの
//       EditorPreferences.json   : テーマなど (このクラス)
//       EditorWindowStates.json  : シーンごとの、開いているウィンドウ (Editor)
//       imgui.ini                : ウィンドウの位置・ドッキングの配置 (ImGui)
//   ・ファイルが無ければ初期値で始まる (初めて開いた人は Chrome テーマ・シャープなフォント)
//   ※チームで共有したい設定は、今まで通り resources/ProjectSettings/ProjectSettings.json (Project Settings) に置く
// ============================================================
#include <string>

namespace EGGEngine {

    class EditorPreferences {
    public:
        static constexpr const char* kDirectory = "UserSettings";
        static constexpr const char* kDefaultTheme = "Chrome";
        // エディタの文字 : "Sharp" = Bahnschrift + Meiryo UI (ロゴに合わせた角ばった字) /
        //                  "Clean" = Segoe UI + Meiryo UI / "Classic" = MS ゴシック (前の見た目)
        static constexpr const char* kFontSharp = "Sharp";
        static constexpr const char* kFontClean = "Clean";
        static constexpr const char* kFontClassic = "Classic";

        static EditorPreferences& Get();

        // UserSettings/<fileName> のパス
        static std::string Path(const char* fileName);
        // UserSettings/ が無ければ作る
        static void EnsureDirectory();
        // 前の場所 (oldPath) にある設定ファイルを、UserSettings/ にまだ無ければコピーして引き継ぐ
        static void MigrateFile(const std::string& oldPath, const char* fileName);

        void Load();
        void Save() const;

        const std::string& GetTheme() const { return theme_; }
        // テーマを変えて、すぐ保存する
        void SetTheme(const std::string& theme);

        // カスタムテーマの 4 色 (RGB。0 〜 1)。並びは 背景・暗い色・差し色・薄い色
        struct Rgb { float r, g, b; };
        struct CustomColors { Rgb background, dark, accent, light; };
        const CustomColors& GetCustomColors() const { return custom_; }
        void SetCustomColors(const CustomColors& colors, bool save);

        // エディタの文字 (kFontSharp / kFontClean / kFontClassic)。変えたら次に起動したときから
        const std::string& GetFont() const { return font_; }
        void SetFont(const std::string& font);

        // Performance : FPS を何フレームごとに更新するか (Time::SetFPSUpdateInterval) / CPU・GPU の使用率を測る間隔 (秒)
        int GetFpsUpdateInterval() const { return fpsUpdateInterval_; }
        void SetFpsUpdateInterval(int frames, bool save);
        float GetUsageInterval() const { return usageInterval_; }
        void SetUsageInterval(float seconds, bool save);

    private:
        EditorPreferences() = default;
        std::string theme_ = kDefaultTheme;
        std::string font_ = kFontSharp;
        int fpsUpdateInterval_ = 30;
        float usageInterval_ = 0.5f;
        // 初期値は Dawn (暁) と同じ色
        CustomColors custom_{ { 0.01f, 0.01f, 0.01f }, { 0.10f, 0.042f, 0.042f }, { 0.55f, 0.20f, 0.20f }, { 0.95f, 0.52f, 0.52f } };
    };

} // namespace EGGEngine
