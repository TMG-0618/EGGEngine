#pragma once
// ============================================================
// AIChatWindow : エディタの中で AI とチャットして、スクリプトを手伝ってもらうウィンドウ (AI Assistant)
//
//   ・AI は各自の PC に入っている AI ツールを裏で呼ぶ (AIAgent.h)。おすすめは Claude Code (モデル・考える深さを選べる)。
//     ほかの CLI も「カスタム」で exe と引数を書けば使える。設定は各自の UserSettings/AIAssistant.json
//   ・質問はこのウィンドウから送り、答えはこのウィンドウに少しずつ出る (外の画面は出ない)
//   ・送るたびに、選択中のオブジェクトのスクリプト・今のエラーを自動で付ける。
//     エンジンの説明は、Claude Code ならプロジェクトの CLAUDE.md を自分で読む (カスタムなら付けて送る)
//   ・AI の答えのコード (```angelscript:Assets/Scripts/X.as) は、差分を見てから「適用」でファイルに書く。元に戻せる
//   ・適用してコンパイルが通ったら、教訓を AI_MEMORY.md に残せる (次から AI が覚えている。git でチームに共有)
//   ・送るのはボタンを押したときだけ。自動で送ったり、やり直したりはしない
// ============================================================
#ifdef EGG_EDITOR
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "EGGEngine/Editor/EditorWindow.h"
#include "EGGEngine/Editor/AIAgent.h"

namespace EGGEngine {

    class AIChatWindow : public EditorWindow {
    public:
        AIChatWindow();
        ~AIChatWindow() override;

        const char* GetName() const override { return "AI Assistant"; }
        void Update() override;
        void Draw() override;
        void Finalize() override;

        // メインメニューの「Scripts」に「AI アシスタント」を足す (ScriptEngine::DrawMenu の後に呼ぶ)
        static void DrawMenu();

    private:
        // 会話の 1 つ
        struct Entry {
            bool fromUser = true;
            std::string text;
            std::string error;
            std::string memo;                   // AI が書いた "MEMO: ..." (教訓)
            std::string model;                  // 答えた AI の名前
            bool streaming = false;
        };
        // 適用したファイルの、前の中身 (元に戻す用)
        struct Backup {
            bool existed = false;
            std::string text;
        };
        enum class ApplyState { None, Waiting, Succeeded, Failed };

        void DrawSettings();
        void DrawConversation();
        void DrawEntry(size_t index, Entry& entry);
        void DrawCodeBlock(size_t entryIndex, size_t blockIndex, const std::string& info, const std::string& code);
        void DrawApplyResult();
        void DrawInput();
        void DrawDiffPopup();

        void Send(const std::string& question);
        void ClearConversation();
        void Apply(const std::string& path, const std::string& code, const std::string& memo);
        void Revert(const std::string& path);
        void SaveSettings();
        std::string ToolLabel() const;

        // 送るたびに付ける物 (選択中のスクリプト・エラー)
        std::string BuildContext(size_t& scriptCount, size_t& errorCount);
        // エンジンの説明 (AGENTS.md と同じ。カスタムのときに付ける)
        std::string BuildGuide();
        std::string ResolvePath(const std::string& info, const std::string& code) const;

        AIAgent::Settings settings_;
        std::unique_ptr<AIAgent::Job> chatJob_;
        std::unique_ptr<AIAgent::Job> versionJob_;
        std::string versionText_;               // 「接続を確かめる」の結果
        std::string sessionId_;                 // Claude Code の会話の ID (続きの質問に使う。会話を消すと空)
        std::string modelInput_;                // モデルを手で打つ欄

        std::vector<Entry> entries_;
        std::string input_;
        bool focusInput_ = false;
        bool scrollToBottom_ = false;
        size_t lastStreamSize_ = 0;

        bool includeScripts_ = true;
        bool includeErrors_ = true;
        bool includeApi_ = false;               // カスタムのとき : as.predefined (API の全部) を付ける
        size_t lastPromptBytes_ = 0;

        std::map<std::string, Backup> backups_;
        std::string appliedPath_;
        std::string appliedMemo_;
        ApplyState applyState_ = ApplyState::None;
        unsigned int generationBefore_ = 0;
        std::string memoInput_;

        // 差分の表示
        bool openDiff_ = false;
        std::string diffPath_;
        std::vector<std::pair<char, std::string>> diffLines_;      // '+' 足す / '-' 消す / ' ' 同じ
    };

} // namespace EGGEngine
#endif
