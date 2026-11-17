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
#include "EGGEngine/Editor/AIAgent.h"

namespace fs = std::filesystem;

namespace EGGEngine {

    namespace {

        AIChatWindow* g_window = nullptr;

        const ImVec4 kUserColor(0.55f, 0.8f, 1.0f, 1.0f);
        const ImVec4 kAIColor(0.6f, 1.0f, 0.65f, 1.0f);
        const ImVec4 kErrorColor(1.0f, 0.45f, 0.45f, 1.0f);
        const ImVec4 kWarnColor(1.0f, 0.85f, 0.35f, 1.0f);
        const ImVec4 kDimColor(0.6f, 0.6f, 0.6f, 1.0f);

        // AI への答え方の決まり (Claude Code : システムプロンプトに足す / カスタム : 最初に付ける)
        const char* const kSystemIntro =
            "あなたは、自作ゲームエンジン「EGGEngine」のエディタに組み込まれたアシスタントです。\n"
            "チームの学生が AngelScript でゲームのスクリプトを書くのを手伝います。エンジンの説明 (CLAUDE.md / AGENTS.md) に必ず合わせてください。\n"
            "使える関数の全部は Assets/Scripts/as.predefined にあります。分からない API はそこを読んで確かめてください。\n"
            "C++ のエンジンのソースはここにはありません (ゲームのフォルダだけです)。\n"
            "\n"
            "# 答え方の決まり\n"
            "- 日本語で、短く分かりやすく答える。\n"
            "- スクリプトを直す・作るときは、そのファイルの「全体」を 1 つのコードブロックで書く (一部だけ・省略 (...) はしない)。\n"
            "  コードブロックの最初の行は ```angelscript:Assets/Scripts/<ファイル名>.as の形にする (エディタがこのパスに書き込みます)。\n"
            "  今あるファイルを直すときは、下の「今のスクリプト」と同じパスにする。新しいファイルは Assets/Scripts/ の下に置く。\n"
            "- 直したら、どこをなぜ変えたかを 1〜3 行で書く。\n"
            "- 今後も役に立つ教訓 (このエンジン・AngelScript の注意など) があれば、答えの最後に 1 行だけ\n"
            "  MEMO: <教訓> と書く (例 : MEMO: transform.position.x には直接代入できない。Vector3 に取り出して戻す)。無ければ書かない。\n"
            "- API に無い関数・プロパティは作らない。分からないときは正直に分からないと言う。\n"
            "- ファイルの書き換えは、エディタの「適用」ボタンで人が確かめてから行う。自分でファイルを書き換える道具が無いときは、コードブロックで示すだけにする。\n"
            "\n";

        // 選べるモデル (Claude Code のモデルの別名)。空 = Claude Code の設定のまま
        struct Choice { const char* value; const char* label; };
        const Choice kClaudeModels[] = {
            { "", "既定 (Claude Code の設定のまま)" },
            { "sonnet", "sonnet (速さと賢さのバランス)" },
            { "opus", "opus (一番賢い。遅め・使用量が多い)" },
            { "haiku", "haiku (一番速い・軽い)" },
            { "fable", "fable" },
        };
        const Choice kClaudeEfforts[] = {
            { "", "既定" },
            { "low", "low (すぐ答える)" },
            { "medium", "medium" },
            { "high", "high (よく考える)" },
            { "xhigh", "xhigh" },
            { "max", "max (一番よく考える。遅い)" },
        };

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


    } // namespace

    AIChatWindow::AIChatWindow() {
        isOpen_ = false;
        g_window = this;
        settings_ = AIAgent::LoadSettings();
        modelInput_ = settings_.tool == AIAgent::Tool::ClaudeCode ? settings_.claudeModel : settings_.customModel;
    }

    AIChatWindow::~AIChatWindow() {
        if (g_window == this) g_window = nullptr;
    }

    void AIChatWindow::Finalize() {
        // AI のプロセスを止めてから終わる
        chatJob_.reset();
        versionJob_.reset();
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
        AIAgent::SaveSettings(settings_);
    }

    std::string AIChatWindow::ToolLabel() const {
        if (settings_.tool == AIAgent::Tool::ClaudeCode) {
            return settings_.claudeModel.empty() ? std::string("Claude Code") : "Claude Code (" + settings_.claudeModel + ")";
        }
        return settings_.customModel.empty() ? std::string("カスタム") : "カスタム (" + settings_.customModel + ")";
    }

    void AIChatWindow::ClearConversation() {
        entries_.clear();
        sessionId_.clear();         // 次の質問は新しい会話
        lastPromptBytes_ = 0;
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
            e.model = chatJob_->Model();
            if (chatJob_->Finished()) {
                e.text = text;
                e.error = chatJob_->Error();
                e.memo = ExtractMemo(e.text, nullptr);
                e.streaming = false;
                // 会話の続き : Claude Code のセッション (途中で止めても、届いた所までは続きになる)
                const std::string session = chatJob_->SessionId();
                if (!session.empty()) sessionId_ = session;
                // AI が直接ファイルを書き換えた (設定でオンのとき) : コンパイルし直す
                if (chatJob_->EditedFiles()) {
                    ScriptEngine::GetInstance()->AddLog(0, "[AI] AI がファイルを書き換えました。コンパイルし直します");
                    ScriptEngine::GetInstance()->RequestCompile();
                }
                chatJob_.reset();
                scrollToBottom_ = true;
            }
        }
        if (versionJob_ && versionJob_->Finished()) {
            const std::string error = versionJob_->Error();
            versionText_ = error.empty() ? "見つかりました : " + versionJob_->Model() + "\n" + Trim(versionJob_->Text()) : error;
            versionJob_.reset();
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
    void AIChatWindow::DrawSettings() {
        const bool busy = chatJob_ != nullptr;
        ImGui::BeginDisabled(busy);
        // 1 行目 : どの AI ツールか
        int tool = static_cast<int>(settings_.tool);
        ImGui::TextUnformatted("AI :");
        ImGui::SameLine();
        bool changed = ImGui::RadioButton("Claude Code", &tool, 0);
        ImGui::SameLine();
        changed |= ImGui::RadioButton("カスタム (ほかの CLI)", &tool, 1);
        if (changed && tool != static_cast<int>(settings_.tool)) {
            settings_.tool = static_cast<AIAgent::Tool>(tool);
            modelInput_ = settings_.tool == AIAgent::Tool::ClaudeCode ? settings_.claudeModel : settings_.customModel;
            ClearConversation();        // 別の AI とは会話が続かない
            SaveSettings();
        }
        const bool claude = settings_.tool == AIAgent::Tool::ClaudeCode;

        // 2 行目 : モデル (と考える深さ)
        if (claude) {
            const char* modelLabel = nullptr;
            for (const Choice& c : kClaudeModels) if (settings_.claudeModel == c.value) modelLabel = c.label;
            ImGui::SetNextItemWidth(220.0f);
            if (ImGui::BeginCombo("モデル", modelLabel ? modelLabel : settings_.claudeModel.c_str())) {
                for (const Choice& c : kClaudeModels) {
                    if (ImGui::Selectable(c.label, settings_.claudeModel == c.value)) {
                        settings_.claudeModel = c.value;
                        modelInput_ = c.value;
                        SaveSettings();
                    }
                }
                ImGui::Separator();
                ImGui::TextDisabled("正式な名前 (例 : claude-sonnet-5-5) を打つ :");
                ImGui::SetNextItemWidth(200.0f);
                if (InputString("##modelName", modelInput_, ImGuiInputTextFlags_EnterReturnsTrue)) {
                    settings_.claudeModel = Trim(modelInput_);
                    SaveSettings();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndCombo();
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("使う Claude のモデル (claude --model)。会話の途中で変えると、次の質問から変わります");
            ImGui::SameLine();
            const char* effortLabel = "既定";
            for (const Choice& c : kClaudeEfforts) if (settings_.claudeEffort == c.value) effortLabel = c.label;
            ImGui::SetNextItemWidth(150.0f);
            if (ImGui::BeginCombo("考える深さ", effortLabel)) {
                for (const Choice& c : kClaudeEfforts) {
                    if (ImGui::Selectable(c.label, settings_.claudeEffort == c.value)) { settings_.claudeEffort = c.value; SaveSettings(); }
                }
                ImGui::EndCombo();
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("深いほど難しい問題に強いが、答えが遅くなり、使用量も増えます (claude --effort)。\n選べる深さはモデルによって違います");
        } else {
            ImGui::SetNextItemWidth(220.0f);
            if (InputString("モデル##custom", modelInput_)) { settings_.customModel = Trim(modelInput_); SaveSettings(); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("引数の {model} がこの名前になります");
        }
        ImGui::EndDisabled();

        // 詳しい設定
        if (!ImGui::CollapsingHeader("設定")) return;
        ImGui::Indent();
        ImGui::BeginDisabled(busy);
        if (claude) {
            ImGui::TextWrapped("Claude Code を裏で起動して答えてもらいます (窓は出ません)。ログインしている自分のプラン (Pro / Max など) で動き、"
                "API キーの従量課金では動かしません (エディタは API キーを渡しません)。");
            ImGui::TextLinkOpenURL("Claude Code の入れ方", "https://code.claude.com/docs/en/setup");
            ImGui::TextDisabled("入れたら、一度ターミナルで claude を起動してログインしてください");
            if (InputString("claude の場所", settings_.claudePath)) { settings_.claudePath = Trim(settings_.claudePath); SaveSettings(); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("空なら自動で探します (PATH・%%USERPROFILE%%\\.local\\bin・%%APPDATA%%\\npm)");
            ImGui::SameLine();
            ImGui::BeginDisabled(versionJob_ != nullptr);
            if (ImGui::Button("確かめる")) { versionText_.clear(); versionJob_ = AIAgent::Job::CheckVersion(settings_); }
            ImGui::EndDisabled();
            if (versionJob_) ImGui::TextDisabled("調べています…");
            else if (!versionText_.empty()) {
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextDisabled("%s", versionText_.c_str());
                ImGui::PopTextWrapPos();
            }
            if (ImGui::Checkbox("AI に直接ファイルを書き換えさせる", &settings_.allowEdits)) SaveSettings();
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("オフ (おすすめ) : AI はファイルを読むだけ。直すコードは答えに出て、「差分を見る → 適用」で自分で確かめてから書き込みます。\n"
                    "オン : AI がプロジェクトのファイルを直接書き換えます (終わったらコンパイルし直します)。元に戻すのは git で");
            }
        } else {
            ImGui::TextWrapped("好きな AI の CLI を裏で起動します。質問 (エンジンの説明・会話の続きつき) を標準入力で渡し、標準出力に出た文をそのまま答えにします。");
            if (InputString("exe の場所", settings_.customPath)) { settings_.customPath = Trim(settings_.customPath); SaveSettings(); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(".exe / .cmd / .bat。例 : C:\\Users\\<名前>\\AppData\\Local\\Programs\\Ollama\\ollama.exe");
            if (InputString("引数", settings_.customArgs)) SaveSettings();
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("{model} がモデルの名前になります。例 (Ollama) : run {model}");
        }
        ImGui::TextDisabled("設定はこの PC の UserSettings/AIAssistant.json にだけ保存します (git には上がりません)");
        ImGui::EndDisabled();
        ImGui::Unindent();
    }

    // ============================================================
    // 会話
    // ============================================================
    void AIChatWindow::DrawConversation() {
        if (entries_.empty()) {
            ImGui::TextColored(kDimColor, "スクリプトのことを何でも聞いてください。");
            ImGui::TextColored(kDimColor, "送るたびに、選択中のオブジェクトのスクリプト・今のエラーを自動で付けます。");
            ImGui::TextColored(kDimColor, "AI はプロジェクトの説明 (CLAUDE.md) とスクリプトを自分で読めます。");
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
            const std::string activity = chatJob_ ? chatJob_->Activity() : std::string();
            ImGui::TextColored(kDimColor, "%s%s", activity.empty() ? "考え中" : activity.c_str(), kDots[static_cast<int>(ImGui::GetTime() * 3.0) % 4]);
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
    std::string AIChatWindow::BuildGuide() {
        ScriptEngine::AIContext context = ScriptEngine::GetInstance()->CollectAIContext();
        std::string guide = context.guide;
        // 1 行目の印のコメントは要らない
        if (guide.rfind(AIGuide::kMarker, 0) == 0) {
            const size_t end = guide.find("-->");
            if (end != std::string::npos) guide = guide.substr(guide.find('\n', end) + 1);
        }
        if (includeApi_ && !context.predefined.empty()) {
            guide += "\n## API の全部 (as.predefined)\n\n```angelscript\n" + context.predefined + "\n```\n";
        }
        return guide;
    }

    std::string AIChatWindow::BuildContext(size_t& scriptCount, size_t& errorCount) {
        ScriptEngine::AIContext context = ScriptEngine::GetInstance()->CollectAIContext();
        std::ostringstream o;
        scriptCount = 0;
        if (includeScripts_ && !context.scripts.empty()) {
            o << "## 今のスクリプト";
            if (!context.selectedObject.empty()) o << " (選択中のオブジェクト「" << context.selectedObject << "」に付いている物 / エラーの出ている物)";
            o << "\n";
            for (const AIGuide::ChatFile& f : context.scripts) {
                o << "\n### " << f.path << "\n\n```angelscript\n" << f.text;
                if (!f.text.empty() && f.text.back() != '\n') o << "\n";
                o << "```\n";
            }
            scriptCount = context.scripts.size();
        } else if (!context.selectedObject.empty()) {
            o << "(エディタで選択中のオブジェクト : 「" << context.selectedObject << "」)\n";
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
        const std::string context = BuildContext(scriptCount, errorCount);
        const bool claude = settings_.tool == AIAgent::Tool::ClaudeCode;

        AIAgent::Job::Request request;
        request.settings = settings_;
        std::ostringstream prompt;
        if (claude) {
            // Claude Code : 会話の続きは Claude Code が覚えている (--resume)。毎回送るのは今の状態と質問だけ
            request.systemAppend = kSystemIntro;
            request.resumeSession = sessionId_;
            if (!context.empty()) prompt << "# エディタの今の状態 (自動で付けています)\n\n" << context << "\n";
            prompt << "# 質問\n\n" << text << "\n";
        } else {
            // カスタム : 毎回すべてを渡す (説明・最近の会話・今の状態・質問)
            prompt << kSystemIntro << BuildGuide() << "\n";
            const size_t first = entries_.size() > 12 ? entries_.size() - 12 : 0;
            bool header = false;
            for (size_t i = first; i < entries_.size(); ++i) {
                const Entry& e = entries_[i];
                if (e.text.empty()) continue;
                if (!header) { prompt << "\n# これまでの会話\n"; header = true; }
                prompt << "\n## " << (e.fromUser ? "質問" : "答え") << "\n\n" << e.text << "\n";
            }
            if (!context.empty()) prompt << "\n# エディタの今の状態\n\n" << context;
            prompt << "\n# 今の質問\n\n" << text << "\n";
        }
        request.prompt = prompt.str();
        lastPromptBytes_ = request.prompt.size();

        Entry user;
        user.fromUser = true;
        user.text = text;
        entries_.push_back(user);
        Entry answer;
        answer.fromUser = false;
        answer.streaming = true;
        answer.model = ToolLabel();
        entries_.push_back(answer);
        lastStreamSize_ = 0;
        scrollToBottom_ = true;

        chatJob_ = AIAgent::Job::Start(request);
        ScriptEngine::GetInstance()->AddLog(0, "[AI] " + ToolLabel() + " に送りました (" + std::to_string(request.prompt.size() / 1024) +
            " KB・スクリプト " + std::to_string(scriptCount) + " 個・エラー " + std::to_string(errorCount) + " 件" +
            (claude && !sessionId_.empty() ? "・会話の続き" : "") + ")");
    }

    void AIChatWindow::DrawInput() {
        // 付けて送る物
        ImGui::Checkbox("スクリプト", &includeScripts_);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("選択中のオブジェクトに付いているスクリプトと、エラーの出ているスクリプトの中身を付ける");
        ImGui::SameLine();
        ImGui::Checkbox("エラー", &includeErrors_);
        if (settings_.tool == AIAgent::Tool::Custom) {
            ImGui::SameLine();
            ImGui::Checkbox("API の全部", &includeApi_);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("as.predefined (使える関数の全部) を付ける。AI の間違いが減りますが長くなります");
        } else if (!sessionId_.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(kDimColor, "会話の続き");
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Claude Code が前のやり取りを覚えています。新しい話にするときは「会話を消す」");
        }
        if (lastPromptBytes_ > 0) {
            ImGui::SameLine();
            ImGui::TextColored(kDimColor, "前回 %.1f KB", static_cast<double>(lastPromptBytes_) / 1024.0);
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
        if (ImGui::Button("会話を消す", ImVec2(buttonWidth, 0.0f))) ClearConversation();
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
