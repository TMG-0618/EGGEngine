#include "AIChatWindow.h"
#ifdef EGG_EDITOR
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>
#include "externals/imgui/imgui.h"
#include "EGGEngine/Core/ProjectPaths.h"
#include "EGGEngine/Scripting/AIGuide.h"
#include "EGGEngine/Scripting/ScriptEngine.h"

namespace fs = std::filesystem;

namespace EGGEngine {

    namespace {

        AIChatWindow* g_window = nullptr;

        const ImVec4 kUserColor(0.55f, 0.8f, 1.0f, 1.0f);
        const ImVec4 kAIColor(0.6f, 1.0f, 0.65f, 1.0f);
        const ImVec4 kErrorColor(1.0f, 0.45f, 0.45f, 1.0f);
        const ImVec4 kWarnColor(1.0f, 0.85f, 0.35f, 1.0f);
        const ImVec4 kDimColor(0.6f, 0.6f, 0.6f, 1.0f);

        // AI への最初の説明 (この後にエンジンの説明・スクリプト・エラーが続く)
        const char* const kSystemIntro =
            "あなたは、自作ゲームエンジン「EGGEngine」のエディタに組み込まれたアシスタントです。\n"
            "チームの学生が AngelScript でゲームのスクリプトを書くのを手伝います。下の説明に必ず合わせてください。\n"
            "\n"
            "# 答え方の決まり\n"
            "- 日本語で、短く分かりやすく答える。\n"
            "- スクリプトを直す・作るときは、そのファイルの「全体」を 1 つのコードブロックで書く (一部だけ・省略 (...) はしない)。\n"
            "  コードブロックの最初の行は ```angelscript:Assets/Scripts/<ファイル名>.as の形にする (エディタがこのパスに書き込みます)。\n"
            "  今あるファイルを直すときは、下の「今のスクリプト」と同じパスにする。新しいファイルは Assets/Scripts/ の下に置く。\n"
            "- 直したら、どこをなぜ変えたかを 1〜3 行で書く。\n"
            "- 今後も役に立つ教訓 (このエンジン・AngelScript の注意など) があれば、答えの最後に 1 行だけ\n"
            "  MEMO: <教訓> と書く (例 : MEMO: transform.position.x には直接代入できない。Vector3 に取り出して戻す)。無ければ書かない。\n"
            "- 下の API に無い関数・プロパティは作らない。分からないときは正直に分からないと言う。\n"
            "\n";

        // std::string を ImGui で編集する (imgui_stdlib と同じ)
        int ResizeCallback(ImGuiInputTextCallbackData* data) {
            if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
                auto* text = static_cast<std::string*>(data->UserData);
                text->resize(static_cast<size_t>(data->BufTextLen));
                data->Buf = text->data();
            }
            return 0;
        }
        bool InputString(const char* label, std::string& text, ImGuiInputTextFlags flags = 0) {
            return ImGui::InputText(label, text.data(), text.capacity() + 1, flags | ImGuiInputTextFlags_CallbackResize, ResizeCallback, &text);
        }
        bool InputStringMultiline(const char* label, std::string& text, const ImVec2& size, ImGuiInputTextFlags flags = 0) {
            return ImGui::InputTextMultiline(label, text.data(), text.capacity() + 1, size, flags | ImGuiInputTextFlags_CallbackResize, ResizeCallback, &text);
        }

        bool ReadFile(const fs::path& path, std::string& out) {
            std::ifstream in(path, std::ios::binary);
            if (!in) return false;
            std::ostringstream s;
            s << in.rdbuf();
            out = s.str();
            return true;
        }

        bool WriteFile(const fs::path& path, const std::string& text) {
            std::error_code ec;
            if (path.has_parent_path()) fs::create_directories(path.parent_path(), ec);
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            return static_cast<bool>(out);
        }

        std::string Trim(const std::string& s) {
            const size_t a = s.find_first_not_of(" \t\r\n");
            if (a == std::string::npos) return std::string();
            const size_t b = s.find_last_not_of(" \t\r\n");
            return s.substr(a, b - a + 1);
        }

        // 書き込んでよいパスか : Assets/Scripts の下の .as だけ (エンジンが作る EGGEngine フォルダ・.. は不可)
        bool IsSafeScriptPath(const std::string& path) {
            if (path.rfind("Assets/Scripts/", 0) != 0) return false;
            if (path.size() < 4 || path.compare(path.size() - 3, 3, ".as") != 0) return false;
            if (path.find("..") != std::string::npos || path.find(':') != std::string::npos || path.find('\\') != std::string::npos) return false;
            if (path.rfind("Assets/Scripts/EGGEngine/", 0) == 0) return false;
            for (unsigned char c : path) if (c < 0x20 || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return false;
            return true;
        }

        // 文章とコードブロックに分ける
        struct Segment {
            bool code = false;
            bool closed = true;         // コードブロックが閉じているか (届いている途中なら false)
            std::string info;           // ``` の後ろ (angelscript:Assets/Scripts/X.as など)
            std::string text;
        };
        std::vector<Segment> Split(const std::string& text) {
            std::vector<Segment> result;
            Segment current;
            std::istringstream in(text);
            std::string line;
            while (std::getline(in, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                const std::string trimmed = Trim(line);
                if (trimmed.rfind("```", 0) == 0) {
                    if (!current.code) {
                        if (!Trim(current.text).empty()) result.push_back(current);
                        current = Segment{};
                        current.code = true;
                        current.closed = false;
                        current.info = Trim(trimmed.substr(3));
                    } else {
                        current.closed = true;
                        result.push_back(current);
                        current = Segment{};
                    }
                    continue;
                }
                current.text += line + "\n";
            }
            if (current.code || !Trim(current.text).empty()) result.push_back(current);
            return result;
        }

        // "MEMO: ..." の行を取り出す (表示からは除く)
        std::string ExtractMemo(const std::string& text, std::string* without) {
            std::string memo;
            std::string rest;
            std::istringstream in(text);
            std::string line;
            bool inCode = false;
            while (std::getline(in, line)) {
                const std::string trimmed = Trim(line);
                if (trimmed.rfind("```", 0) == 0) inCode = !inCode;
                if (!inCode) {
                    std::string body = trimmed;
                    if (body.rfind("**", 0) == 0) body.erase(0, 2);
                    if (body.rfind("MEMO:", 0) == 0 || body.rfind("MEMO：", 0) == 0) {
                        const size_t colon = body.rfind("MEMO:", 0) == 0 ? 5 : std::string("MEMO：").size();
                        memo = Trim(body.substr(colon));
                        if (memo.size() >= 2 && memo.compare(memo.size() - 2, 2, "**") == 0) memo.resize(memo.size() - 2);
                        continue;
                    }
                }
                rest += line + "\n";
            }
            if (without) *without = rest;
            return memo;
        }

        // 行の差分 (前と後ろの同じ所を除いてから、最長共通部分列)
        std::vector<std::pair<char, std::string>> DiffLines(const std::string& before, const std::string& after) {
            auto lines = [](const std::string& text) {
                std::vector<std::string> v;
                std::istringstream in(text);
                std::string line;
                while (std::getline(in, line)) { if (!line.empty() && line.back() == '\r') line.pop_back(); v.push_back(line); }
                return v;
            };
            const std::vector<std::string> a = lines(before), b = lines(after);
            size_t head = 0;
            while (head < a.size() && head < b.size() && a[head] == b[head]) ++head;
            size_t tail = 0;
            while (tail < a.size() - head && tail < b.size() - head && a[a.size() - 1 - tail] == b[b.size() - 1 - tail]) ++tail;
            const size_t n = a.size() - head - tail, m = b.size() - head - tail;

            std::vector<std::pair<char, std::string>> out;
            for (size_t i = 0; i < head; ++i) out.push_back({ ' ', a[i] });
            if (n * m > 4000000) {
                for (size_t i = 0; i < n; ++i) out.push_back({ '-', a[head + i] });
                for (size_t j = 0; j < m; ++j) out.push_back({ '+', b[head + j] });
            } else {
                std::vector<int> dp((n + 1) * (m + 1), 0);
                auto at = [&](size_t i, size_t j) -> int& { return dp[i * (m + 1) + j]; };
                for (size_t i = n; i-- > 0;) {
                    for (size_t j = m; j-- > 0;) {
                        at(i, j) = a[head + i] == b[head + j] ? at(i + 1, j + 1) + 1 : (std::max)(at(i + 1, j), at(i, j + 1));
                    }
                }
                size_t i = 0, j = 0;
                while (i < n || j < m) {
                    if (i < n && j < m && a[head + i] == b[head + j]) { out.push_back({ ' ', a[head + i] }); ++i; ++j; }
                    else if (j < m && (i == n || at(i, j + 1) >= at(i + 1, j))) { out.push_back({ '+', b[head + j] }); ++j; }
                    else { out.push_back({ '-', a[head + i] }); ++i; }
                }
            }
            for (size_t i = a.size() - tail; i < a.size(); ++i) out.push_back({ ' ', a[i] });
            return out;
        }

        // 書き込む文字列 : 前のファイルの改行 (CRLF / LF) に合わせ、最後に改行を付ける
        std::string MatchNewlines(std::string code, const std::string& previous) {
            std::string lf;
            lf.reserve(code.size());
            for (size_t i = 0; i < code.size(); ++i) if (!(code[i] == '\r' && i + 1 < code.size() && code[i + 1] == '\n')) lf += code[i];
            while (!lf.empty() && lf.back() == '\n') lf.pop_back();
            lf += '\n';
            if (previous.find("\r\n") == std::string::npos) return lf;
            std::string crlf;
            crlf.reserve(lf.size() + lf.size() / 20);
            for (char c : lf) { if (c == '\n') crlf += '\r'; crlf += c; }
            return crlf;
        }

        std::string ProviderLabel(const AIAssist::Settings& s) {
            return s.provider == AIAssist::Provider::Gemini ? "Gemini (" + s.geminiModel + ")" : "Ollama (" + s.ollamaModel + ")";
        }

    } // namespace

    AIChatWindow::AIChatWindow() {
        isOpen_ = false;
        g_window = this;
        settings_ = AIAssist::LoadSettings();
        includeApi_ = settings_.provider == AIAssist::Provider::Gemini;
    }

    AIChatWindow::~AIChatWindow() {
        if (g_window == this) g_window = nullptr;
    }

    void AIChatWindow::Finalize() {
        // 通信のスレッドを止めてから終わる
        chatJob_.reset();
        listJob_.reset();
        pullJob_.reset();
    }

    void AIChatWindow::DrawMenu() {
        if (!g_window) return;
        if (ImGui::BeginMenu("Scripts")) {
            ImGui::Separator();
            if (ImGui::MenuItem("AI アシスタント", nullptr, g_window->IsOpen())) g_window->SetOpen(!g_window->IsOpen());
            ImGui::EndMenu();
        }
    }

    void AIChatWindow::SaveSettings() {
        AIAssist::SaveSettings(settings_);
    }

    // ============================================================
    // 毎フレーム
    // ============================================================
    void AIChatWindow::Update() {
        // 返事が届いた / 終わった
        if (chatJob_ && !entries_.empty() && entries_.back().streaming) {
            Entry& e = entries_.back();
            const std::string text = chatJob_->Text();
            if (text.size() != lastStreamSize_) { e.text = text; lastStreamSize_ = text.size(); scrollToBottom_ = true; }
            if (chatJob_->Finished()) {
                e.text = text;
                e.error = chatJob_->Error();
                e.memo = ExtractMemo(e.text, nullptr);
                e.streaming = false;
                chatJob_.reset();
                scrollToBottom_ = true;
            }
        }
        if (listJob_ && listJob_->Finished()) {
            listError_ = listJob_->Error();
            if (listError_.empty()) models_ = listJob_->Items();
            listJob_.reset();
        }
        if (pullJob_ && pullJob_->Finished() && pullJob_->Error().empty() && pullModel_.empty() == false) {
            // 入れ終わったら一覧を読み直す (pullJob_ は結果を見せるために残す)
            pullModel_.clear();
            StartListModels();
        }

        // 適用した後のコンパイル (Play 中は止めるまで待つ)
        if (applyState_ == ApplyState::Waiting) {
            ScriptEngine* scripts = ScriptEngine::GetInstance();
            if (scripts->Generation() != generationBefore_) applyState_ = ApplyState::Succeeded;
            else if (scripts->HasCompileErrors()) applyState_ = ApplyState::Failed;
        }
    }

    void AIChatWindow::Draw() {
        ImGui::SetNextWindowSize(ImVec2(560.0f, 640.0f), ImGuiCond_FirstUseEver);
        if (!ImGui::Begin(GetName(), &isOpen_)) { ImGui::End(); return; }
        if (!listedOnce_) {
            listedOnce_ = true;
            // Ollama は自分の PC なので、開いたときに一覧を見ておく (動いているかが分かる)。Gemini はボタンを押したときだけ
            if (settings_.provider == AIAssist::Provider::Ollama) StartListModels();
        }

        DrawSettings();
        ImGui::Separator();
        const float inputHeight = ImGui::GetTextLineHeightWithSpacing() * 6.5f + ImGui::GetFrameHeightWithSpacing() * 2.0f;
        const float applyHeight = applyState_ == ApplyState::None ? 0.0f : ImGui::GetFrameHeightWithSpacing() * 3.2f;
        ImGui::BeginChild("##Conversation", ImVec2(0.0f, -(inputHeight + applyHeight)), ImGuiChildFlags_Borders);
        DrawConversation();
        ImGui::EndChild();
        DrawApplyResult();
        DrawInput();
        DrawDiffPopup();
        ImGui::End();
    }

    // ============================================================
    // 設定
    // ============================================================
    void AIChatWindow::StartListModels() {
        listError_.clear();
        listJob_ = AIAssist::Job::ListModels(settings_);
    }

    void AIChatWindow::DrawSettings() {
        // 1 行目 : どの AI か
        int provider = static_cast<int>(settings_.provider);
        ImGui::TextUnformatted("AI :");
        ImGui::SameLine();
        bool changed = ImGui::RadioButton("Ollama (自分の PC・無料)", &provider, 0);
        ImGui::SameLine();
        changed |= ImGui::RadioButton("Gemini (無料枠)", &provider, 1);
        if (changed) {
            settings_.provider = static_cast<AIAssist::Provider>(provider);
            includeApi_ = settings_.provider == AIAssist::Provider::Gemini;
            models_.clear();
            listError_.clear();
            SaveSettings();
            if (settings_.provider == AIAssist::Provider::Ollama || !settings_.geminiKey.empty()) StartListModels();
        }
        const bool gemini = settings_.provider == AIAssist::Provider::Gemini;

        // 2 行目 : モデル
        std::string& model = gemini ? settings_.geminiModel : settings_.ollamaModel;
        ImGui::SetNextItemWidth((std::max)(160.0f, ImGui::GetContentRegionAvail().x - 260.0f));
        if (ImGui::BeginCombo("##Model", model.c_str())) {
            if (models_.empty()) ImGui::TextDisabled(listJob_ ? "読み込み中…" : "(一覧なし。「一覧」を押す)");
            for (const std::string& m : models_) {
                if (ImGui::Selectable(m.c_str(), m == model)) { model = m; SaveSettings(); }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(listJob_ != nullptr);
        if (ImGui::Button("一覧")) StartListModels();
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("使えるモデルの一覧を読み直す");
        if (gemini) {
            ImGui::SameLine();
            const bool today = settings_.countDate == AIAssist::Today();
            ImGui::TextDisabled("今日 %d 回", today ? settings_.countToday : 0);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("今日この PC から Gemini に送った回数 (目安)。無料枠には 1 日の回数の上限があります");
        }

        // Ollama が動いていない / モデルが無い
        if (!listError_.empty()) ImGui::TextColored(kErrorColor, "%s", listError_.c_str());
        if (!gemini && listError_.empty() && !listJob_ && listedOnce_ && !models_.empty() &&
            std::find(models_.begin(), models_.end(), settings_.ollamaModel) == models_.end() &&
            std::find(models_.begin(), models_.end(), settings_.ollamaModel + ":latest") == models_.end()) {
            ImGui::TextColored(kWarnColor, "モデル「%s」はまだ入っていません。", settings_.ollamaModel.c_str());
        }
        if (!gemini && listError_.empty() && !listJob_ && models_.empty() && listedOnce_) {
            ImGui::TextColored(kWarnColor, "Ollama にモデルが 1 つも入っていません。下の設定の「モデルを入れる」を押してください。");
        }
        if (pullJob_) {
            const float p = pullJob_->Progress();
            ImGui::ProgressBar(p < 0.0f ? 0.0f : p, ImVec2(-80.0f, 0.0f), pullJob_->Status().c_str());
            ImGui::SameLine();
            if (pullJob_->Running()) { if (ImGui::Button("止める##pull")) pullJob_->Cancel(); }
            else if (ImGui::Button("閉じる##pull")) pullJob_.reset();
            if (pullJob_ && pullJob_->Finished() && !pullJob_->Error().empty()) ImGui::TextColored(kErrorColor, "%s", pullJob_->Error().c_str());
        }

        // 詳しい設定
        if (!ImGui::CollapsingHeader("設定")) return;
        ImGui::Indent();
        if (!gemini) {
            ImGui::TextWrapped("Ollama : AI を自分の PC で動かします。お金はかからず、ネットも要りません (最初にモデルのダウンロードだけ要ります)。");
            ImGui::TextLinkOpenURL("Ollama を入れる (ollama.com)", "https://ollama.com/download");
            ImGui::TextDisabled("おすすめ : RTX 4060 (VRAM 8GB) → qwen2.5-coder:7b / RTX 4070 以上 (12GB〜) → qwen2.5-coder:14b");
            if (InputString("モデルの名前", settings_.ollamaModel)) SaveSettings();
            ImGui::SameLine();
            ImGui::BeginDisabled(pullJob_ && pullJob_->Running());
            if (ImGui::Button("モデルを入れる")) ImGui::OpenPopup("##ConfirmPull");
            ImGui::EndDisabled();
            if (ImGui::BeginPopup("##ConfirmPull")) {
                ImGui::Text("「%s」をダウンロードします (数 GB。無料)。", settings_.ollamaModel.c_str());
                ImGui::TextDisabled("ダウンロードの間もエディタは使えます");
                if (ImGui::Button("ダウンロードする")) {
                    pullModel_ = settings_.ollamaModel;
                    pullJob_ = AIAssist::Job::PullModel(settings_, pullModel_);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("やめる")) ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
            if (ImGui::SliderInt("一度に読める長さ", &settings_.ollamaContext, 4096, 65536, "%d トークン")) SaveSettings();
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("大きいほど長い説明・スクリプトを読めますが、VRAM を使い遅くなります。\n12GB なら 16384、16GB 以上なら 32768 くらいまで");
            if (InputString("URL", settings_.ollamaUrl)) SaveSettings();
        } else {
            ImGui::TextColored(kWarnColor, "お金がかからないように :");
            ImGui::TextWrapped("・API キーは Google AI Studio で作り、お支払い (Billing) の設定はしないでください。"
                "設定していないキーなら、上限を超えてもエラーになるだけで、お金はかかりません。");
            ImGui::TextWrapped("・このエディタは、ボタンを押したときだけ送ります。失敗しても自動でやり直しません。");
            ImGui::TextWrapped("・無料枠では、送った内容が Google のサービスの改善に使われることがあります (秘密の物は送らない)。");
            ImGui::TextLinkOpenURL("API キーを作る (Google AI Studio)", "https://aistudio.google.com/apikey");
            if (InputString("API キー", settings_.geminiKey, showKey_ ? 0 : ImGuiInputTextFlags_Password)) {
                settings_.geminiKey = Trim(settings_.geminiKey);
                SaveSettings();
            }
            ImGui::SameLine();
            ImGui::Checkbox("表示", &showKey_);
            ImGui::TextDisabled("キーはこの PC (%%APPDATA%%/EGGEngine/AIAssistant.json) にだけ保存します。プロジェクト・git には入りません");
            if (InputString("モデルの名前##gemini", settings_.geminiModel)) SaveSettings();
        }
        ImGui::Unindent();
    }

    // ============================================================
    // 会話
    // ============================================================
    void AIChatWindow::DrawConversation() {
        if (entries_.empty()) {
            ImGui::TextColored(kDimColor, "スクリプトのことを何でも聞いてください。");
            ImGui::TextColored(kDimColor, "送るたびに、エンジンの説明・選択中のオブジェクトのスクリプト・今のエラーを自動で付けます。");
            ImGui::TextColored(kDimColor, "例 : 「スペースでジャンプするようにして」「このエラーを直して」「敵が近づいてくる Enemy.as を作って」");
        }
        for (size_t i = 0; i < entries_.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            DrawEntry(i, entries_[i]);
            ImGui::PopID();
        }
        if (scrollToBottom_) {
            // いちばん下を見ているときだけ付いていく
            if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - ImGui::GetTextLineHeight() * 8.0f) ImGui::SetScrollHereY(1.0f);
            scrollToBottom_ = false;
        }
    }

    void AIChatWindow::DrawEntry(size_t index, Entry& entry) {
        if (index > 0) ImGui::Separator();
        if (entry.fromUser) {
            ImGui::TextColored(kUserColor, "あなた");
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(entry.text.c_str());
            ImGui::PopTextWrapPos();
            return;
        }
        ImGui::TextColored(kAIColor, "AI");
        ImGui::SameLine();
        ImGui::TextDisabled("%s", entry.model.c_str());
        if (!entry.streaming && !entry.text.empty()) {
            ImGui::SameLine();
            if (ImGui::SmallButton("答えをコピー")) ImGui::SetClipboardText(entry.text.c_str());
        }

        std::string shown;
        ExtractMemo(entry.text, &shown);
        const std::vector<Segment> segments = Split(shown);
        size_t block = 0;
        for (const Segment& s : segments) {
            if (!s.code) {
                std::string text = s.text;
                // 太字の ** は外す (ImGui では出せないので)
                for (size_t p; (p = text.find("**")) != std::string::npos;) text.erase(p, 2);
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextUnformatted(Trim(text).c_str());
                ImGui::PopTextWrapPos();
            } else {
                ImGui::PushID(static_cast<int>(block));
                DrawCodeBlock(index, block, s.closed || !entry.streaming ? s.info : std::string(), s.text);
                ImGui::PopID();
                ++block;
            }
        }
        if (entry.streaming) {
            static const char* const kDots[] = { "", ".", "..", "..." };
            ImGui::TextColored(kDimColor, "考え中%s", kDots[static_cast<int>(ImGui::GetTime() * 3.0) % 4]);
        }
        if (!entry.memo.empty()) {
            ImGui::TextColored(kDimColor, "メモ (教訓) : %s", entry.memo.c_str());
        }
        if (!entry.error.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(entry.error.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        }
    }

    void AIChatWindow::DrawCodeBlock(size_t entryIndex, size_t /*blockIndex*/, const std::string& info, const std::string& code) {
        const bool streamingBlock = info.empty() && entries_[entryIndex].streaming;
        const std::string path = streamingBlock ? std::string() : ResolvePath(info, code);
        ScriptEngine* scripts = ScriptEngine::GetInstance();

        // 見出し : 書き込む先とボタン
        if (!path.empty()) {
            std::error_code ec;
            const bool exists = fs::exists(ProjectPaths::FromUtf8(path), ec);
            ImGui::TextColored(kWarnColor, "%s%s", path.c_str(), exists ? "" : " (新しいファイル)");
            ImGui::SameLine();
            if (ImGui::SmallButton("差分を見る")) {
                std::string before;
                ReadFile(ProjectPaths::FromUtf8(path), before);
                diffPath_ = path;
                diffLines_ = DiffLines(before, code);
                openDiff_ = true;
            }
            ImGui::SameLine();
            const bool busy = applyState_ == ApplyState::Waiting;
            ImGui::BeginDisabled(busy);
            if (ImGui::SmallButton(exists ? "適用" : "作る")) Apply(path, code, entries_[entryIndex].memo);
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("このコードをファイルに書き込んで、コンパイルします (「元に戻す」で戻せます)");
            if (backups_.count(path)) {
                ImGui::SameLine();
                if (ImGui::SmallButton("元に戻す")) Revert(path);
            }
            ImGui::SameLine();
        } else if (!streamingBlock && !info.empty()) {
            ImGui::TextDisabled("%s", info.c_str());
            ImGui::SameLine();
        }
        if (ImGui::SmallButton("コピー")) ImGui::SetClipboardText(code.c_str());
        (void)scripts;

        // 中身 (選んでコピーできるように、読むだけの入力欄で出す)
        const int lines = static_cast<int>(std::count(code.begin(), code.end(), '\n')) + 1;
        const float height = ImGui::GetTextLineHeight() * static_cast<float>((std::min)(lines, 18)) + ImGui::GetStyle().FramePadding.y * 2.0f + 4.0f;
        std::string buffer = code;
        ImGui::InputTextMultiline("##code", buffer.data(), buffer.size() + 1, ImVec2(-1.0f, height), ImGuiInputTextFlags_ReadOnly);
    }

    // ============================================================
    // 適用 / 元に戻す
    // ============================================================
    std::string AIChatWindow::ResolvePath(const std::string& info, const std::string& code) const {
        auto clean = [](std::string p) {
            p = Trim(p);
            std::replace(p.begin(), p.end(), '\\', '/');
            while (!p.empty() && (p.front() == '`' || p.front() == '"' || p.front() == '\'')) p.erase(p.begin());
            while (!p.empty() && (p.back() == '`' || p.back() == '"' || p.back() == '\'')) p.pop_back();
            if (p.rfind("./", 0) == 0) p.erase(0, 2);
            return p;
        };
        // ファイル名だけなら、今あるスクリプトから探す (無ければ Assets/Scripts の直下)
        auto complete = [](const std::string& p) -> std::string {
            if (p.rfind("Assets/Scripts/", 0) == 0) return p;
            if (p.rfind("Scripts/", 0) == 0) return "Assets/" + p;
            const std::string fileName = p.substr(p.find_last_of('/') == std::string::npos ? 0 : p.find_last_of('/') + 1);
            std::error_code ec;
            for (fs::recursive_directory_iterator it(ScriptEngine::kScriptsDir, ec), end; !ec && it != end; it.increment(ec)) {
                if (!it->is_regular_file(ec)) continue;
                if (ProjectPaths::ToUtf8(it->path().filename()) == fileName) {
                    std::string found = ProjectPaths::ToUtf8(it->path());
                    std::replace(found.begin(), found.end(), '\\', '/');
                    return found;
                }
            }
            return std::string("Assets/Scripts/") + fileName;
        };

        // 1. ```angelscript:Assets/Scripts/X.as / ```angelscript Assets/Scripts/X.as
        std::string candidate;
        const size_t colon = info.find(':');
        if (colon != std::string::npos) candidate = info.substr(colon + 1);
        else if (info.find(".as") != std::string::npos) {
            std::istringstream words(info);
            for (std::string w; words >> w;) if (w.size() > 3 && w.compare(w.size() - 3, 3, ".as") == 0) candidate = w;
        }
        // 2. 最初の行のコメント // Assets/Scripts/X.as
        if (candidate.empty()) {
            std::istringstream in(code);
            std::string line;
            while (std::getline(in, line)) {
                line = Trim(line);
                if (line.empty()) continue;
                if (line.rfind("//", 0) == 0) {
                    std::istringstream words(line.substr(2));
                    for (std::string w; words >> w;) if (w.size() > 3 && w.compare(w.size() - 3, 3, ".as") == 0) { candidate = w; break; }
                }
                break;
            }
        }
        // 3. class Name : Component
        if (candidate.empty()) {
            const size_t c = code.find("class ");
            if (c != std::string::npos) {
                size_t p = c + 6;
                std::string name;
                while (p < code.size() && (std::isalnum(static_cast<unsigned char>(code[p])) || code[p] == '_')) name += code[p++];
                const size_t base = code.find("Component", p);
                const size_t brace = code.find('{', p);
                if (!name.empty() && base != std::string::npos && brace != std::string::npos && base < brace) {
                    if (const ScriptTypeInfo* type = ScriptEngine::GetInstance()->FindType(name)) candidate = type->file;
                    else candidate = name + ".as";
                }
            }
        }
        if (candidate.empty()) return std::string();
        const std::string path = complete(clean(candidate));
        return IsSafeScriptPath(path) ? path : std::string();
    }

    void AIChatWindow::Apply(const std::string& path, const std::string& code, const std::string& memo) {
        if (!IsSafeScriptPath(path)) return;
        const fs::path file = ProjectPaths::FromUtf8(path);
        Backup backup;
        backup.existed = ReadFile(file, backup.text);
        // 元に戻す用は、最初に適用する前の中身を残す (2 回目以降の適用で上書きしない)
        if (!backups_.count(path)) backups_[path] = backup;
        ScriptEngine* scripts = ScriptEngine::GetInstance();
        if (!WriteFile(file, MatchNewlines(code, backup.text))) {
            scripts->AddLog(2, "[AI] " + path + " に書き込めませんでした");
            return;
        }
        scripts->AddLog(0, "[AI] " + path + " に AI のコードを書き込みました");
        appliedPath_ = path;
        appliedMemo_ = memo;
        memoInput_ = memo;
        generationBefore_ = scripts->Generation();
        applyState_ = ApplyState::Waiting;
        scripts->RequestCompile();
        if (scripts->Generation() != generationBefore_) applyState_ = ApplyState::Succeeded;
        else if (scripts->HasCompileErrors()) applyState_ = ApplyState::Failed;
    }

    void AIChatWindow::Revert(const std::string& path) {
        auto it = backups_.find(path);
        if (it == backups_.end()) return;
        const fs::path file = ProjectPaths::FromUtf8(path);
        ScriptEngine* scripts = ScriptEngine::GetInstance();
        std::error_code ec;
        if (it->second.existed) WriteFile(file, it->second.text);
        else fs::remove(file, ec);          // AI が作ったファイルなら消す
        scripts->AddLog(0, "[AI] " + path + " を AI の適用の前に戻しました");
        backups_.erase(it);
        if (appliedPath_ == path) applyState_ = ApplyState::None;
        scripts->RequestCompile();
    }

    void AIChatWindow::DrawApplyResult() {
        if (applyState_ == ApplyState::None) return;
        ImGui::BeginChild("##ApplyResult", ImVec2(0.0f, ImGui::GetFrameHeightWithSpacing() * 3.0f), ImGuiChildFlags_Borders);
        switch (applyState_) {
        case ApplyState::Waiting:
            ImGui::TextColored(kWarnColor, "%s に書き込みました。Play を止めるとコンパイルします。", appliedPath_.c_str());
            break;
        case ApplyState::Succeeded:
            ImGui::TextColored(kAIColor, "コンパイルが通りました (%s)。動きも確かめてください。", appliedPath_.c_str());
            ImGui::TextDisabled("うまくいったら、教訓を AI_MEMORY.md に残すと次から AI が覚えています (git でチーム全員の AI に共有)");
            ImGui::SetNextItemWidth(-200.0f);
            InputString("##memo", memoInput_);
            ImGui::SameLine();
            ImGui::BeginDisabled(Trim(memoInput_).empty());
            if (ImGui::Button("メモに残す")) {
                if (AIGuide::AppendMemory(Trim(memoInput_))) {
                    ScriptEngine::GetInstance()->WriteAIGuide();
                    ScriptEngine::GetInstance()->AddLog(0, "[AI] AI_MEMORY.md に書き足しました : " + Trim(memoInput_));
                }
                applyState_ = ApplyState::None;
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("残さない")) applyState_ = ApplyState::None;
            break;
        case ApplyState::Failed:
            ImGui::TextColored(kErrorColor, "まだコンパイルエラーがあります (%s)。", appliedPath_.c_str());
            ImGui::BeginDisabled(chatJob_ != nullptr);
            if (ImGui::Button("エラーを AI に送って直してもらう")) {
                applyState_ = ApplyState::None;
                Send("適用したらコンパイルエラーが出ました。下の「今出ているエラー」を見て直してください。");
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("元に戻す")) Revert(appliedPath_);
            ImGui::SameLine();
            if (ImGui::Button("閉じる")) applyState_ = ApplyState::None;
            break;
        default: break;
        }
        ImGui::EndChild();
    }

    // ============================================================
    // 送る
    // ============================================================
    std::string AIChatWindow::BuildSystemPrompt(size_t& scriptCount, size_t& errorCount) {
        ScriptEngine::AIContext context = ScriptEngine::GetInstance()->CollectAIContext();
        std::string guide = context.guide;
        // 1 行目の印のコメントは要らない
        if (guide.rfind(AIGuide::kMarker, 0) == 0) {
            const size_t end = guide.find("-->");
            if (end != std::string::npos) guide = guide.substr(guide.find('\n', end) + 1);
        }
        std::ostringstream o;
        o << kSystemIntro << guide;
        if (includeApi_ && !context.predefined.empty()) {
            o << "\n## API の全部 (as.predefined)\n\n```angelscript\n" << context.predefined << "\n```\n";
        }
        scriptCount = 0;
        if (includeScripts_ && !context.scripts.empty()) {
            o << "\n## 今のスクリプト";
            if (!context.selectedObject.empty()) o << " (選択中のオブジェクト「" << context.selectedObject << "」に付いている物 / エラーの出ている物)";
            o << "\n";
            for (const AIGuide::ChatFile& f : context.scripts) {
                o << "\n### " << f.path << "\n\n```angelscript\n" << f.text;
                if (!f.text.empty() && f.text.back() != '\n') o << "\n";
                o << "```\n";
            }
            scriptCount = context.scripts.size();
        } else if (!context.selectedObject.empty()) {
            o << "\n(選択中のオブジェクト : 「" << context.selectedObject << "」)\n";
        }
        errorCount = 0;
        if (includeErrors_ && !context.errors.empty()) {
            o << "\n## 今出ているエラー\n\n```\n";
            for (const std::string& e : context.errors) o << e << "\n";
            o << "```\n";
            errorCount = context.errors.size();
        }
        return o.str();
    }

    void AIChatWindow::Send(const std::string& question) {
        const std::string text = Trim(question);
        if (text.empty() || chatJob_) return;
        size_t scriptCount = 0, errorCount = 0;
        const std::string system = BuildSystemPrompt(scriptCount, errorCount);
        lastPromptBytes_ = system.size();

        // 会話の続き (最近の 12 件。エラーで終わった答えは入れない)
        std::vector<AIAssist::ChatMessage> history;
        const size_t first = entries_.size() > 12 ? entries_.size() - 12 : 0;
        for (size_t i = first; i < entries_.size(); ++i) {
            const Entry& e = entries_[i];
            if (e.text.empty()) continue;
            history.push_back({ e.fromUser, e.text });
        }
        // 先頭は自分の発言にする (Gemini の決まり)
        while (!history.empty() && !history.front().fromUser) history.erase(history.begin());
        history.push_back({ true, text });

        Entry user;
        user.fromUser = true;
        user.text = text;
        entries_.push_back(user);
        Entry answer;
        answer.fromUser = false;
        answer.streaming = true;
        answer.model = ProviderLabel(settings_);
        entries_.push_back(answer);
        lastStreamSize_ = 0;
        scrollToBottom_ = true;

        if (settings_.provider == AIAssist::Provider::Gemini) {
            const std::string today = AIAssist::Today();
            if (settings_.countDate != today) { settings_.countDate = today; settings_.countToday = 0; }
            ++settings_.countToday;
            SaveSettings();
        }
        chatJob_ = AIAssist::Job::Chat(settings_, system, history);
        ScriptEngine::GetInstance()->AddLog(0, "[AI] " + ProviderLabel(settings_) + " に送りました (説明 " +
            std::to_string(system.size() / 1024) + " KB・スクリプト " + std::to_string(scriptCount) + " 個・エラー " + std::to_string(errorCount) + " 件)");
    }

    void AIChatWindow::DrawInput() {
        // 付けて送る物
        ImGui::Checkbox("スクリプト", &includeScripts_);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("選択中のオブジェクトに付いているスクリプトと、エラーの出ているスクリプトの中身を付ける");
        ImGui::SameLine();
        ImGui::Checkbox("エラー", &includeErrors_);
        ImGui::SameLine();
        ImGui::Checkbox("API の全部", &includeApi_);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("as.predefined (使える関数の全部) を付ける。AI の間違いが減りますが長くなります。\n"
                "Ollama で付けるときは、設定の「一度に読める長さ」を 32768 以上にしてください");
        }
        if (lastPromptBytes_ > 0) {
            ImGui::SameLine();
            // 日本語まじりのだいたいの目安 (3 バイト ≒ 1 トークン)
            const int tokens = static_cast<int>(lastPromptBytes_ / 3);
            const bool tooLong = settings_.provider == AIAssist::Provider::Ollama && tokens > settings_.ollamaContext * 8 / 10;
            ImGui::TextColored(tooLong ? kWarnColor : kDimColor, "前回 約 %d トークン%s", tokens, tooLong ? " (長すぎて最初が切れているかも)" : "");
        }

        const float buttonWidth = 90.0f;
        if (focusInput_) { ImGui::SetKeyboardFocusHere(); focusInput_ = false; }
        InputStringMultiline("##input", input_, ImVec2(-(buttonWidth + ImGui::GetStyle().ItemSpacing.x), ImGui::GetTextLineHeightWithSpacing() * 4.5f));
        const bool ctrlEnter = ImGui::IsItemFocused() && ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Enter, false);
        ImGui::SameLine();
        ImGui::BeginGroup();
        if (chatJob_) {
            if (ImGui::Button("止める", ImVec2(buttonWidth, 0.0f))) chatJob_->Cancel();
        } else {
            ImGui::BeginDisabled(Trim(input_).empty());
            if (ImGui::Button("送る", ImVec2(buttonWidth, 0.0f)) || (ctrlEnter && !Trim(input_).empty())) {
                Send(input_);
                input_.clear();
                focusInput_ = true;
            }
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("Ctrl+Enter でも送れます");
        }
        ImGui::BeginDisabled(chatJob_ != nullptr || entries_.empty());
        if (ImGui::Button("会話を消す", ImVec2(buttonWidth, 0.0f))) { entries_.clear(); lastPromptBytes_ = 0; }
        ImGui::EndDisabled();
        ImGui::EndGroup();

        // よく使う頼み方
        ImGui::BeginDisabled(chatJob_ != nullptr);
        ScriptEngine* scripts = ScriptEngine::GetInstance();
        if (scripts->HasCompileErrors()) {
            if (ImGui::SmallButton("エラーを直して")) Send("今出ているコンパイルエラーの原因を説明して、直したファイルの全体を書いてください。");
            ImGui::SameLine();
        }
        if (ImGui::SmallButton("選択中のスクリプトを説明して")) Send("選択中のオブジェクトに付いているスクリプトが何をしているか、分かりやすく説明してください。");
        ImGui::SameLine();
        if (ImGui::SmallButton("改善点は?")) Send("選択中のオブジェクトのスクリプトで、バグになりそうな所・直した方がよい所を教えてください。");
        ImGui::EndDisabled();
    }

    void AIChatWindow::DrawDiffPopup() {
        if (openDiff_) { ImGui::OpenPopup("差分##AIDiff"); openDiff_ = false; }
        ImGui::SetNextWindowSize(ImVec2(720.0f, 520.0f), ImGuiCond_FirstUseEver);
        if (!ImGui::BeginPopupModal("差分##AIDiff", nullptr)) return;
        int added = 0, removed = 0;
        for (const auto& [kind, line] : diffLines_) { if (kind == '+') ++added; else if (kind == '-') ++removed; }
        ImGui::Text("%s", diffPath_.c_str());
        ImGui::SameLine();
        ImGui::TextColored(kAIColor, "+%d", added);
        ImGui::SameLine();
        ImGui::TextColored(kErrorColor, "-%d", removed);
        ImGui::BeginChild("##DiffBody", ImVec2(0.0f, -ImGui::GetFrameHeightWithSpacing()), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
        for (const auto& [kind, line] : diffLines_) {
            const ImVec4 color = kind == '+' ? kAIColor : kind == '-' ? kErrorColor : kDimColor;
            ImGui::TextColored(color, "%c %s", kind, line.c_str());
        }
        ImGui::EndChild();
        if (ImGui::Button("閉じる") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

} // namespace EGGEngine
#endif
