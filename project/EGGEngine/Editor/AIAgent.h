#pragma once
// ============================================================
// AIAgent : エディタの AI アシスタント (AIChatWindow) が、各自の PC に入っている AI ツールを呼ぶための仕組み (エディタ専用)
//
//   AI はエディタの中では動かさない。各自が入れている AI の CLI (コマンドで動く版) を、裏で (窓を出さずに) 起動して、
//   質問を渡し、返ってくる文を少しずつ読んでチャットウィンドウに出す。
//
//   ・Claude Code (おすすめ) : claude -p … --output-format stream-json で呼ぶ。
//       モデル (sonnet / opus / haiku / fable / 正式な名前) と、考える深さ (effort) を選べる。
//       会話は Claude Code のセッション (--resume <session_id>) で続ける。
//       プロジェクトの CLAUDE.md (エンジンの説明。ScriptEngine が自動で作る) を Claude Code が自分で読む。
//       使える道具は「読む・探す」だけ (Read / Grep / Glob)。ファイルの書き換えはエディタの「差分を見る → 適用」で行う。
//       設定の「AI に直接書き換えさせる」をオンにしたときだけ、Edit / Write も使える (acceptEdits)
//   ・カスタム : 好きな CLI の exe と引数を書く ({model} をモデルの名前に置き換える)。
//       質問 (会話の続き・エンジンの説明つき) を標準入力で渡し、標準出力の文をそのまま出す
//
//   お金について : 各自がログインしているサブスクリプション (Claude Pro / Max など) で動かす。
//       子プロセスには ANTHROPIC_API_KEY / ANTHROPIC_AUTH_TOKEN を渡さない (API キーの従量課金で動かないように)。
//       送るのはボタンを押したときだけ。失敗しても自動でやり直さない
//
//   設定は UserSettings/AIAssistant.json (各自の PC だけ。git に上げない)
// ============================================================
#ifdef EGG_EDITOR
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace EGGEngine::AIAgent {

    enum class Tool { ClaudeCode = 0, Custom = 1 };

    struct Settings {
        Tool tool = Tool::ClaudeCode;
        // ---- Claude Code ----
        std::string claudePath;             // 空なら自動で探す (claude.exe / claude.cmd)
        std::string claudeModel;            // 空なら Claude Code の設定のまま。sonnet / opus / haiku / fable / 正式な名前
        std::string claudeEffort;           // 空なら既定。low / medium / high / xhigh / max
        bool allowEdits = false;            // AI に直接ファイルを書き換えさせる
        // ---- カスタム ----
        std::string customPath;             // exe (または .cmd / .bat) のパス
        std::string customArgs;             // 引数。{model} がモデルの名前になる
        std::string customModel;
    };
    Settings LoadSettings();
    void SaveSettings(const Settings& settings);

    // Claude Code の場所 (設定のパス → PATH → %USERPROFILE%\.local\bin → %APPDATA%\npm)。見つからなければ空
    std::wstring FindClaude(const std::string& configured);

    // 1 回の質問 (別スレッドで AI のプロセスを動かす)
    class Job {
    public:
        struct Request {
            Settings settings;
            std::string prompt;             // 標準入力で渡す文 (質問・選択中のスクリプト・エラーなど)
            std::string systemAppend;       // Claude Code : システムプロンプトに足す決まり (答え方)
            std::string resumeSession;      // Claude Code : 続ける会話の session_id (空なら新しい会話)
        };

        ~Job();
        static std::unique_ptr<Job> Start(const Request& request);
        // Claude Code の版を調べる (claude --version)。結果は Text()
        static std::unique_ptr<Job> CheckVersion(const Settings& settings);

        bool Running() const { return running_.load(); }
        bool Finished() const { return finished_.load(); }
        void Cancel();

        // 読む側 (画面) 用。中身のコピーを返す
        std::string Text() const;           // 答え (届いた所まで)
        std::string Error() const;          // 空なら成功
        std::string Activity() const;       // 今していること (「Player.as を読んでいます」など)
        std::string SessionId() const;      // Claude Code の会話の ID (続きの質問に使う)
        std::string Model() const;          // 実際に答えたモデル
        bool EditedFiles() const { return editedFiles_.load(); }   // AI がファイルを書き換えた (コンパイルし直す)

    private:
        Job() = default;
        void Run(std::wstring commandLine, std::string input, bool streamJson, bool rawText);
        void HandleJsonLine(const std::string& line);
        void Append(const std::string& text);
        void SetError(const std::string& error);
        void SetActivity(const std::string& activity);

        std::thread thread_;
        std::atomic<bool> running_{ false };
        std::atomic<bool> finished_{ false };
        std::atomic<bool> cancel_{ false };
        std::atomic<bool> editedFiles_{ false };
        std::atomic<void*> process_{ nullptr };      // 止めるときに終わらせるプロセス (Job オブジェクト)
        bool sawDelta_ = false;                      // 少しずつ届く文 (text_delta) を受け取ったか
        mutable std::mutex mutex_;
        std::string text_, error_, activity_, sessionId_, model_, stderr_;
    };

} // namespace EGGEngine::AIAgent
#endif
