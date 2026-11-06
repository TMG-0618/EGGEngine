#pragma once
// ============================================================
// AIGuide : AI アシスタント (Copilot / Claude / ChatGPT / Cursor など) にエンジンの使い方を教えるための文章
//
//   ・プロジェクトを開くと、プロジェクトの直下に次のファイルを作る (中身は同じ)
//       AGENTS.md                         … Codex / Cursor / Gemini CLI などが自動で読む
//       CLAUDE.md                         … Claude Code が自動で読む
//       .github/copilot-instructions.md   … GitHub Copilot (VSCode / Visual Studio) が自動で読む
//     Assets/Scripts/ にも AGENTS.md と .github/copilot-instructions.md を置く (VSCode を Assets/Scripts で開いたとき用)
//     先頭に印 (kMarker) が無いファイルは、人が書いた物なので上書きしない
//   ・AI_NOTES.md : チームで AI に伝えたいこと (このゲームのルールなど) を書くファイル。ガイドの最後に付ける
//   ・AI_MEMORY.md : AI アシスタントで直せたときの教訓を書き足していくファイル。これもガイドの最後に付ける (使うほど賢くなる)
//   ・「AI に聞く用にコピー」 : ガイド + API の全部 + 今のスクリプト + エラー をクリップボードへ (ChatGPT などに貼る)
//   エンジン (C++) のソースは入れない (スクリプトから使う所だけ)
// ============================================================
#include <string>
#include <vector>

namespace EGGEngine::AIGuide {

    // 自動で作ったファイルの印 (1 行目)。これが無いファイルは上書きしない
    inline constexpr const char* kMarker = "<!-- EGGEngine が自動で作るファイルです";
    inline constexpr const char* kNotesFile = "AI_NOTES.md";
    // AI アシスタントで「うまくいった直し方」を書き足していくファイル (チームで共有。ガイドの最後に付ける)
    inline constexpr const char* kMemoryFile = "AI_MEMORY.md";

    // ガイドを作るのに使う、エンジンから集めた情報
    struct ComponentField {
        std::string type;                   // スクリプトでの型 ("float" "Vector3" など)
        std::string name;
    };
    struct ComponentInfo {
        std::string type;                   // "Rigidbody"
        std::string category;               // Add Component の見出し
        bool isAction = false;              // Execute() で動かせる物
        std::vector<ComponentField> fields;
    };
    struct ScriptInfo {
        std::string path;                   // "Assets/Scripts/Kit/Health.as"
        std::string summary;                // ファイルの先頭のコメントの 1 行
    };
    struct GuideInput {
        std::vector<ComponentInfo> components;
        std::vector<ScriptInfo> kitScripts;     // Assets/Scripts/Kit
        std::vector<ScriptInfo> userScripts;    // それ以外の自分のスクリプト
    };

    // AGENTS.md などの中身 (Markdown)
    std::string BuildGuide(const GuideInput& input);

    // 作業フォルダ (= プロジェクトのフォルダ) の直下にガイドを書く。書けなかった物・飛ばした物は messages に入れる
    void WriteGuideFiles(const std::string& guide, std::vector<std::string>& messages);

    // AI_MEMORY.md に 1 行書き足す (無ければ作る)。書けたら true
    bool AppendMemory(const std::string& line);

    // ファイルの先頭のコメントから、説明の 1 行を取り出す (無ければ空)
    std::string SummaryOf(const std::string& scriptText);

    // チャットの AI に貼る文章
    struct ChatFile {
        std::string path;
        std::string text;
    };
    std::string BuildChatText(const std::string& guide, const std::string& predefined,
        const std::vector<ChatFile>& scripts, const std::vector<std::string>& errors, const std::string& selectedObject);

} // namespace EGGEngine::AIGuide
