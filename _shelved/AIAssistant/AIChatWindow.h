#pragma once
// ============================================================
// AIChatWindow : エディタの中で AI とチャットして、スクリプトを手伝ってもらうウィンドウ (AI Assistant)
//
//   ・AI は Ollama (自分の PC・無料) か Gemini (無料枠) を選ぶ。設定は自分の PC だけに保存 (AIClient.h)
//   ・送るたびに、エンジンの説明 (AGENTS.md と同じ)・選択中のオブジェクトのスクリプト・今のエラー を自動で付ける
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
#include "EGGEngine/Editor/AIClient.h"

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
        void StartListModels();
        void Apply(const std::string& path, const std::string& code, const std::string& memo);
        void Revert(const std::string& path);
        void SaveSettings();

        std::string BuildSystemPrompt(size_t& scriptCount, size_t& errorCount);
        std::string ResolvePath(const std::string& info, const std::string& code) const;

        AIAssist::Settings settings_;
        std::unique_ptr<AIAssist::Job> chatJob_;
        std::unique_ptr<AIAssist::Job> listJob_;
        std::unique_ptr<AIAssist::Job> pullJob_;
        std::vector<std::string> models_;
        std::string listError_;
        std::string pullModel_;
        bool listedOnce_ = false;

        std::vector<Entry> entries_;
        std::string input_;
        bool focusInput_ = false;
        bool scrollToBottom_ = false;
        size_t lastStreamSize_ = 0;

        bool includeScripts_ = true;
        bool includeErrors_ = true;
        bool includeApi_ = false;
        bool showKey_ = false;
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
