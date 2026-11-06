#pragma once
// ============================================================
// AIClient : エディタの AI アシスタントが、AI と話すための通信 (エディタ専用)
//
//   ・Ollama : 自分の PC で AI を動かす (無料・ネット不要)。http://localhost:11434
//   ・Gemini : Google の AI (API キーの無料枠)。お支払い (Billing) を設定していないキーなら、
//              上限を超えてもエラー (429) になるだけで、お金はかからない
//   ・送るのはボタンを押したときだけ。失敗しても自動でやり直さない (無料枠を勝手に使わない)
//   ・設定 (API キーなど) は %APPDATA%/EGGEngine/AIAssistant.json。プロジェクトには入れない (git に上がらない)
//
//   通信は別のスレッドで行う (Job)。画面は毎フレーム Job の中身を読んで表示する
// ============================================================
#ifdef EGG_EDITOR
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace EGGEngine::AIAssist {

    enum class Provider { Ollama = 0, Gemini = 1 };

    struct Settings {
        Provider provider = Provider::Ollama;
        std::string ollamaUrl = "http://localhost:11434";
        std::string ollamaModel = "qwen2.5-coder:14b";
        int ollamaContext = 16384;          // 一度に読める長さ (トークン)。大きいほど VRAM を使う
        std::string geminiKey;
        std::string geminiModel = "gemini-2.5-flash";
        // 今日 Gemini に送った回数 (目安の表示用)
        std::string countDate;
        int countToday = 0;
    };
    Settings LoadSettings();
    void SaveSettings(const Settings& settings);
    std::string Today();                    // "2026-11-06"

    struct ChatMessage {
        bool fromUser = true;
        std::string text;
    };

    // 別スレッドで動く 1 つの仕事 (チャット・モデルの一覧・モデルのダウンロード)
    class Job {
    public:
        ~Job();
        bool Running() const { return running_.load(); }
        bool Finished() const { return finished_.load(); }
        void Cancel();

        // 読む側 (画面) 用。中身のコピーを返す
        std::string Text() const;           // チャットの返事 (届いた所まで)
        std::string Error() const;          // 空なら成功
        std::string Status() const;         // ダウンロードの状態など
        float Progress() const { return progress_.load(); }   // 0〜1 (分からなければ -1)
        std::vector<std::string> Items() const;               // モデルの一覧

        // ---- 始める (どれか 1 つ) ----
        static std::unique_ptr<Job> Chat(const Settings& settings, const std::string& system, const std::vector<ChatMessage>& history);
        static std::unique_ptr<Job> ListModels(const Settings& settings);
        static std::unique_ptr<Job> PullModel(const Settings& settings, const std::string& model);

        // 書く側 (通信のスレッド) 用
        void AppendText(const std::string& text);
        void SetError(const std::string& error);
        void SetStatus(const std::string& status);
        void SetProgress(float value) { progress_.store(value); }
        void SetItems(std::vector<std::string> items);
        const std::atomic<bool>& CancelFlag() const { return cancel_; }
        std::atomic<void*>& ActiveHandle() { return activeHandle_; }

    private:
        void Run(std::function<void(Job&)> work);

        std::thread thread_;
        std::atomic<bool> running_{ false };
        std::atomic<bool> finished_{ false };
        std::atomic<bool> cancel_{ false };
        std::atomic<float> progress_{ -1.0f };
        std::atomic<void*> activeHandle_{ nullptr };     // 止めるときに閉じる通信のハンドル
        mutable std::mutex mutex_;
        std::string text_, error_, status_;
        std::vector<std::string> items_;
    };

} // namespace EGGEngine::AIAssist
#endif
