#pragma once
// ============================================================
// PerformanceWindow : メニューバーの左上の FPS と、「Performance」ウィンドウ
//
//   ・メニューバーの一番左 (エンブレムの右) に、いつも FPS を出す。クリックすると Performance ウィンドウを開く / 閉じる
//     FPS は Time::GetFPS (fpsUpdateInterval フレームごとに、その間の平均で更新)。55 以上は白、30 以上は黄、それより下は赤
//   ・Performance ウィンドウ
//       FPS          : 1 フレームの時間のグラフ (毎フレーム)・FPS を何フレームごとに更新するか
//       CPU          : このエディタ (プロセス) と PC 全体の使用率。GetProcessTimes / GetSystemTimes の差から出す
//       GPU          : タスクマネージャーと同じ「GPU Engine」のパフォーマンスカウンター (PDH) から出す。
//                      エンジンの種類 (3D / Copy / Compute / Video …) ごとに足して、一番使っている物を使用率にする。
//                      このエディタが使っているアダプター (LUID) の物だけ数える
//       メモリ       : このプロセスの使用量 (ワーキングセット・専用) と、GPU のメモリ (DXGI の QueryVideoMemoryInfo)
//   ・使用率は別のスレッドで usageInterval 秒ごとに測る (PDH は 1 回に数 ms かかることがあるので、描画を止めない)。
//     ウィンドウを開いている間だけ測る。閉じるとスレッドも止める
//   ・設定 (更新するフレーム数・測る間隔) は各自の UserSettings/EditorPreferences.json
//
//   使い方 : Editor::DrawMenuBar の BeginMainMenuBar の中の最初で DrawMenuBarChip()、
//            EndMainMenuBar の後で Draw()。終了時に Shutdown()
// ============================================================
#ifdef EGG_EDITOR

#include <Windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>
#include <dxgi1_6.h>
#include <wrl.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "externals/imgui/imgui.h"
#include "EGGEngine/Time/Time.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Editor/EditorPreferences.h"
#include "EGGEngine/Editor/EditorTheme.h"
#include "EGGEngine/Editor/Windows/CharacterEditorWindow/EditorImageCache.h"

#pragma comment(lib, "pdh.lib")
#pragma comment(lib, "psapi.lib")

namespace EGGEngine {

    class PerformanceWindow {
    public:
        static PerformanceWindow* GetInstance() {
            static PerformanceWindow instance;
            return &instance;
        }

        ~PerformanceWindow() { Shutdown(); }

        // ImGui::BeginMainMenuBar() の中の最初で呼ぶ : エンブレムと FPS (クリックでウィンドウ)
        void DrawMenuBarChip() {
            ApplyPreferencesOnce();
            RecordFrame();

            DrawEmblem();

            const float fps = Time::GetInstance()->GetFPS();
            char label[32];
            std::snprintf(label, sizeof(label), "%3.0f FPS##fpsChip", fps);
            const float width = ImGui::CalcTextSize("000 FPS").x + ImGui::GetStyle().FramePadding.x * 2.0f;

            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
            ImGui::PushStyleColor(ImGuiCol_Button, open_ ? ImGui::GetStyleColorVec4(ImGuiCol_Header) : ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_HeaderHovered));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive));
            ImGui::PushStyleColor(ImGuiCol_Text, FpsColor(fps));
            if (ImGui::Button(label, ImVec2(width, 0.0f))) open_ = !open_;
            ImGui::PopStyleColor(4);
            ImGui::PopStyleVar();
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%.2f ms / フレーム (%d フレームごとに更新)\nクリックで Performance (CPU・GPU の使用率など)",
                    fps > 0.0f ? 1000.0f / fps : 0.0f, Time::GetInstance()->GetFPSUpdateInterval());
            }
            // 区切りの縦線
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
            dl->AddLine(ImVec2(max.x + 4.0f, min.y + 3.0f), ImVec2(max.x + 4.0f, max.y - 3.0f), ImGui::GetColorU32(ImGuiCol_Border));
            ImGui::SameLine(0.0f, 12.0f);
        }

        // ImGui::EndMainMenuBar() の後 (メニューの外) で毎フレーム呼ぶ
        void Draw() {
            if (!open_) { StopSampler(); return; }
            StartSampler();

            ImGui::SetNextWindowSize(ImVec2(440.0f, 600.0f), ImGuiCond_FirstUseEver);
            if (!ImGui::Begin("Performance", &open_)) { ImGui::End(); return; }

            Sample sample;
            std::vector<float> cpuProcess, cpuSystem, gpuProcess, gpuSystem;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                sample = latest_;
                cpuProcess = history_.cpuProcess; cpuSystem = history_.cpuSystem;
                gpuProcess = history_.gpuProcess; gpuSystem = history_.gpuSystem;
            }

            DrawFpsSection();
            DrawCpuSection(sample, cpuProcess, cpuSystem);
            DrawGpuSection(sample, gpuProcess, gpuSystem);
            DrawMemorySection(sample);
            DrawSettingsSection();
            ImGui::End();
        }

        // 終了時 : 測っているスレッドを止める
        void Shutdown() { StopSampler(); }

    private:
        PerformanceWindow() = default;

        static constexpr int kFrameHistory = 300;     // 1 フレームの時間のグラフ (フレーム)
        static constexpr size_t kUsageHistory = 120;  // 使用率のグラフ (回)

        struct Sample {
            bool valid = false;
            float cpuProcess = -1.0f, cpuSystem = -1.0f;        // %
            float gpuProcess = -1.0f, gpuSystem = -1.0f;        // % (-1 = 測れない)
            float gpu3DSystem = -1.0f;                          // 3D エンジンだけの、PC 全体の使用率
            std::string gpuTopEngine;                           // 一番使っているエンジンの種類 (3D など)
            unsigned long long workingSet = 0, privateBytes = 0;
            unsigned long long vramUsage = 0, vramBudget = 0;   // GPU のメモリ (このプロセス / 使ってよい量)
        };
        struct History {
            std::vector<float> cpuProcess, cpuSystem, gpuProcess, gpuSystem;
        };

        // ---------------- メニューバー ----------------
        static void DrawEmblem() {
            static ImTextureID emblem = 0;
            static bool tried = false;
            if (!tried) {
                tried = true;
                std::error_code ec;
                if (std::filesystem::exists(kEmblemPath, ec)) emblem = EditorImageCache::GetOrLoad(kEmblemPath);
            }
            if (!emblem) return;
            const float height = ImGui::GetFrameHeight() - 4.0f;
            const float width = height * (384.0f / 555.0f);      // 画像の縦横比
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(width, ImGui::GetFrameHeight()));
            ImGui::GetWindowDrawList()->AddImage(emblem, ImVec2(pos.x, pos.y + 2.0f), ImVec2(pos.x + width, pos.y + 2.0f + height));
            ImGui::SameLine(0.0f, 4.0f);
        }

        static ImVec4 FpsColor(float fps) {
            if (fps >= 55.0f) return EditorTheme::LightColor();
            if (fps >= 30.0f) return ImVec4(1.0f, 0.82f, 0.30f, 1.0f);
            return ImVec4(1.0f, 0.38f, 0.34f, 1.0f);
        }

        void ApplyPreferencesOnce() {
            if (preferencesApplied_) return;
            preferencesApplied_ = true;
            Time::GetInstance()->SetFPSUpdateInterval(EditorPreferences::Get().GetFpsUpdateInterval());
        }

        // 毎フレームの時間 (グラフ用)
        void RecordFrame() {
            frameMs_[frameCursor_] = Time::GetInstance()->GetDeltaTime() * 1000.0f;
            frameCursor_ = (frameCursor_ + 1) % kFrameHistory;
            if (frameCount_ < kFrameHistory) ++frameCount_;
        }

        // ---------------- ウィンドウの中身 ----------------
        void DrawFpsSection() {
            Time* time = Time::GetInstance();
            const float fps = time->GetFPS();
            ImGui::SeparatorText("FPS");
            ImGui::PushStyleColor(ImGuiCol_Text, FpsColor(fps));
            ImGui::Text("%.1f FPS", fps);
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ImGui::TextDisabled("%.2f ms / フレーム", fps > 0.0f ? 1000.0f / fps : 0.0f);

            // 1 フレームの時間 (古い → 新しい の順に並べ直す)
            float ordered[kFrameHistory] = {};
            float sum = 0.0f, worst = 0.0f;
            for (int i = 0; i < frameCount_; ++i) {
                const int index = (frameCursor_ - frameCount_ + i + kFrameHistory) % kFrameHistory;
                ordered[i] = frameMs_[index];
                sum += ordered[i];
                worst = (std::max)(worst, ordered[i]);
            }
            char overlay[64];
            std::snprintf(overlay, sizeof(overlay), "平均 %.2f ms / 最大 %.2f ms", frameCount_ ? sum / frameCount_ : 0.0f, worst);
            const float scale = (std::max)(1000.0f / 30.0f, worst * 1.1f);
            ImGui::PlotLines("##frameMs", ordered, frameCount_, 0, overlay, 0.0f, scale, ImVec2(-FLT_MIN, 70.0f));
            ImGui::TextDisabled("1 フレームの時間 (直近 %d フレーム)", frameCount_);

            int interval = time->GetFPSUpdateInterval();
            ImGui::SetNextItemWidth(160.0f);
            if (ImGui::SliderInt("フレームごとに FPS を更新", &interval, 1, 240)) {
                time->SetFPSUpdateInterval(interval);
                EditorPreferences::Get().SetFpsUpdateInterval(interval, false);
            }
            if (ImGui::IsItemDeactivatedAfterEdit()) EditorPreferences::Get().Save();
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("この数のフレームの平均で FPS を出す。小さいほど細かく変わる (1 = 毎フレーム)");
        }

        static void UsageBar(const char* label, float percent) {
            char text[48];
            if (percent < 0.0f) std::snprintf(text, sizeof(text), "%s : 測れません", label);
            else std::snprintf(text, sizeof(text), "%s : %.1f %%", label, percent);
            ImGui::ProgressBar(percent < 0.0f ? 0.0f : (std::min)(percent, 100.0f) / 100.0f, ImVec2(-FLT_MIN, 0.0f), text);
        }

        static void UsagePlot(const char* id, const std::vector<float>& a, const std::vector<float>& b, const char* overlay) {
            // 2 本を重ねて描く (明るい線 a = このエディタ、暗い線 b = PC 全体)。まだ無ければ 0 を 1 つ
            static const float kZero = 0.0f;
            const ImVec2 size(-FLT_MIN, 56.0f);
            const ImVec2 start = ImGui::GetCursorPos();
            ImGui::PushStyleColor(ImGuiCol_PlotLines, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::PlotLines(id, b.empty() ? &kZero : b.data(), b.empty() ? 1 : static_cast<int>(b.size()), 0, overlay, 0.0f, 100.0f, size);
            ImGui::PopStyleColor();
            const ImVec2 end = ImGui::GetCursorPos();
            ImGui::SetCursorPos(start);
            ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_PlotLines, EditorTheme::LightColor());
            std::string over = std::string(id) + "_process";
            ImGui::PlotLines(over.c_str(), a.empty() ? &kZero : a.data(), a.empty() ? 1 : static_cast<int>(a.size()), 0, nullptr, 0.0f, 100.0f, size);
            ImGui::PopStyleColor(3);
            ImGui::SetCursorPos(end);
        }

        void DrawCpuSection(const Sample& s, const std::vector<float>& process, const std::vector<float>& system) {
            ImGui::SeparatorText("CPU");
            if (!s.valid) { ImGui::TextDisabled("測っています…"); return; }
            UsageBar("このエディタ", s.cpuProcess);
            UsageBar("PC 全体", s.cpuSystem);
            UsagePlot("##cpu", process, system, nullptr);
            ImGui::TextDisabled("明るい線 = このエディタ / 暗い線 = PC 全体 (論理コア %u 個の合計を 100%%)", processorCount_);
        }

        void DrawGpuSection(const Sample& s, const std::vector<float>& process, const std::vector<float>& system) {
            ImGui::SeparatorText("GPU");
            if (!adapterName_.empty()) ImGui::TextDisabled("%s", adapterName_.c_str());
            if (!s.valid) { ImGui::TextDisabled("測っています…"); return; }
            if (s.gpuSystem < 0.0f) {
                ImGui::TextDisabled("GPU の使用率は測れませんでした (パフォーマンスカウンター「GPU Engine」が使えない)");
            } else {
                UsageBar("このエディタ", s.gpuProcess);
                UsageBar("PC 全体", s.gpuSystem);
                ImGui::TextDisabled("一番使っているエンジン : %s / 3D エンジン (PC 全体) : %.1f %%",
                    s.gpuTopEngine.empty() ? "-" : s.gpuTopEngine.c_str(), (std::max)(s.gpu3DSystem, 0.0f));
                UsagePlot("##gpu", process, system, nullptr);
                ImGui::TextDisabled("タスクマネージャーと同じ測り方 (エンジンの種類ごとの合計の、一番大きい物)");
            }
        }

        static void DrawBytes(const char* label, unsigned long long bytes) {
            ImGui::Text("%s : %.1f MB", label, static_cast<double>(bytes) / (1024.0 * 1024.0));
        }

        void DrawMemorySection(const Sample& s) {
            ImGui::SeparatorText("メモリ");
            if (!s.valid) return;
            DrawBytes("このエディタ (ワーキングセット)", s.workingSet);
            DrawBytes("このエディタ (専用)", s.privateBytes);
            if (s.vramBudget > 0) {
                char text[96];
                std::snprintf(text, sizeof(text), "GPU のメモリ : %.0f / %.0f MB",
                    static_cast<double>(s.vramUsage) / (1024.0 * 1024.0), static_cast<double>(s.vramBudget) / (1024.0 * 1024.0));
                ImGui::ProgressBar(static_cast<float>(static_cast<double>(s.vramUsage) / static_cast<double>(s.vramBudget)), ImVec2(-FLT_MIN, 0.0f), text);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("このエディタが使っている GPU のメモリ / OS が今使ってよいとしている量 (Budget)");
            }
        }

        void DrawSettingsSection() {
            ImGui::SeparatorText("測る間隔");
            float seconds = EditorPreferences::Get().GetUsageInterval();
            ImGui::SetNextItemWidth(160.0f);
            if (ImGui::SliderFloat("秒ごとに使用率を測る", &seconds, 0.1f, 2.0f, "%.2f")) {
                EditorPreferences::Get().SetUsageInterval(seconds, false);
                usageInterval_.store(EditorPreferences::Get().GetUsageInterval());
            }
            if (ImGui::IsItemDeactivatedAfterEdit()) EditorPreferences::Get().Save();
            ImGui::TextDisabled("CPU・GPU・メモリは、このウィンドウを開いている間だけ、別のスレッドで測ります");
        }

        // ---------------- 測るスレッド ----------------
        void StartSampler() {
            if (thread_.joinable()) return;
            usageInterval_.store(EditorPreferences::Get().GetUsageInterval());
            SYSTEM_INFO info{};
            GetSystemInfo(&info);
            processorCount_ = info.dwNumberOfProcessors ? info.dwNumberOfProcessors : 1;

            // このエディタが使っている GPU (アダプター) : LUID で探す
            adapter_.Reset();
            haveLuid_ = false;
            if (auto device = DirectXCommon::GetInstance()->GetDevice()) {
                luid_ = device->GetAdapterLuid();
                haveLuid_ = true;
                Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
                if (SUCCEEDED(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)))) factory->EnumAdapterByLuid(luid_, IID_PPV_ARGS(&adapter_));
                if (adapter_ && adapterName_.empty()) {
                    DXGI_ADAPTER_DESC2 desc{};
                    if (SUCCEEDED(adapter_->GetDesc2(&desc))) adapterName_ = Narrow(desc.Description);
                }
            }
            {
                std::lock_guard<std::mutex> lock(mutex_);
                latest_ = Sample{};
                history_ = History{};
            }
            stop_.store(false);
            thread_ = std::thread([this]() { Run(); });
        }

        void StopSampler() {
            if (!thread_.joinable()) return;
            stop_.store(true);
            thread_.join();
        }

        static std::string Narrow(const wchar_t* text) {
            const int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
            if (length <= 1) return std::string();
            std::string out(static_cast<size_t>(length), '\0');
            WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), length, nullptr, nullptr);
            out.resize(static_cast<size_t>(length) - 1);
            return out;
        }

        static unsigned long long ToU64(const FILETIME& t) {
            return (static_cast<unsigned long long>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
        }

        static void Push(std::vector<float>& history, float value) {
            history.push_back(value < 0.0f ? 0.0f : value);
            if (history.size() > kUsageHistory) history.erase(history.begin());
        }

        // GPU Engine のカウンターの名前 (例 : pid_1234_luid_0x00000000_0x0000D1F4_phys_0_eng_0_engtype_3D) を読む
        struct EngineName { unsigned long pid = 0; LONG luidHigh = 0; DWORD luidLow = 0; std::wstring type; bool ok = false; };
        static EngineName ParseEngineName(const wchar_t* name) {
            EngineName out;
            const wchar_t* pid = std::wcsstr(name, L"pid_");
            const wchar_t* luid = std::wcsstr(name, L"luid_");
            const wchar_t* type = std::wcsstr(name, L"engtype_");
            if (!pid || !luid || !type) return out;
            out.pid = std::wcstoul(pid + 4, nullptr, 10);
            // luid_0x<上位>_0x<下位> (16 進)。swscanf は MSVC で C4996 になるので wcstoul で読む
            if (std::wcsncmp(luid + 5, L"0x", 2) != 0) return out;
            wchar_t* end = nullptr;
            const unsigned long high = std::wcstoul(luid + 7, &end, 16);
            if (!end || std::wcsncmp(end, L"_0x", 3) != 0) return out;
            const unsigned long low = std::wcstoul(end + 3, nullptr, 16);
            out.luidHigh = static_cast<LONG>(high);
            out.luidLow = static_cast<DWORD>(low);
            out.type = type + 8;
            out.ok = true;
            return out;
        }

        void Run() {
            // GPU : パフォーマンスカウンター (英語の名前で登録するので、Windows の言語に関係なく使える)
            PDH_HQUERY query = nullptr;
            PDH_HCOUNTER counter = nullptr;
            bool gpuAvailable = PdhOpenQueryW(nullptr, 0, &query) == ERROR_SUCCESS;
            if (gpuAvailable) gpuAvailable = PdhAddEnglishCounterW(query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &counter) == ERROR_SUCCESS;
            if (gpuAvailable) PdhCollectQueryData(query);      // 使用率は 2 回の差から出すので、最初に 1 回

            const DWORD myPid = GetCurrentProcessId();
            FILETIME idle{}, kernel{}, user{}, created{}, exited{}, pKernel{}, pUser{}, now{};
            GetSystemTimes(&idle, &kernel, &user);
            GetProcessTimes(GetCurrentProcess(), &created, &exited, &pKernel, &pUser);
            GetSystemTimeAsFileTime(&now);
            unsigned long long lastIdle = ToU64(idle), lastKernel = ToU64(kernel), lastUser = ToU64(user);
            unsigned long long lastProcess = ToU64(pKernel) + ToU64(pUser), lastNow = ToU64(now);
            std::vector<unsigned char> buffer;

            while (!stop_.load()) {
                // 待つ (止めるときにすぐ抜けられるよう、少しずつ)
                const auto until = std::chrono::steady_clock::now() + std::chrono::duration<float>(usageInterval_.load());
                while (!stop_.load() && std::chrono::steady_clock::now() < until) std::this_thread::sleep_for(std::chrono::milliseconds(20));
                if (stop_.load()) break;

                Sample s;
                s.valid = true;

                // ---- CPU ----
                GetSystemTimes(&idle, &kernel, &user);
                GetProcessTimes(GetCurrentProcess(), &created, &exited, &pKernel, &pUser);
                GetSystemTimeAsFileTime(&now);
                const unsigned long long dIdle = ToU64(idle) - lastIdle;
                const unsigned long long dTotal = (ToU64(kernel) - lastKernel) + (ToU64(user) - lastUser);   // kernel は idle を含む
                const unsigned long long process = ToU64(pKernel) + ToU64(pUser);
                const unsigned long long dWall = ToU64(now) - lastNow;
                if (dTotal > 0) s.cpuSystem = 100.0f * (1.0f - static_cast<float>(static_cast<double>(dIdle) / static_cast<double>(dTotal)));
                if (dWall > 0) s.cpuProcess = static_cast<float>(100.0 * static_cast<double>(process - lastProcess) / (static_cast<double>(dWall) * processorCount_));
                s.cpuSystem = (std::clamp)(s.cpuSystem, 0.0f, 100.0f);
                s.cpuProcess = (std::clamp)(s.cpuProcess, 0.0f, 100.0f);
                lastIdle = ToU64(idle); lastKernel = ToU64(kernel); lastUser = ToU64(user);
                lastProcess = process; lastNow = ToU64(now);

                // ---- GPU ----
                if (gpuAvailable && PdhCollectQueryData(query) == ERROR_SUCCESS) {
                    DWORD size = 0, count = 0;
                    PDH_STATUS status = PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, nullptr);
                    if (status == PDH_MORE_DATA && size > 0) {
                        buffer.resize(size);
                        auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
                        status = PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, items);
                        if (status == ERROR_SUCCESS) {
                            std::map<std::wstring, double> systemByType, processByType;
                            for (DWORD i = 0; i < count; ++i) {
                                if (items[i].FmtValue.CStatus != PDH_CSTATUS_VALID_DATA && items[i].FmtValue.CStatus != PDH_CSTATUS_NEW_DATA) continue;
                                const EngineName e = ParseEngineName(items[i].szName);
                                if (!e.ok) continue;
                                if (haveLuid_ && (e.luidHigh != luid_.HighPart || e.luidLow != luid_.LowPart)) continue;
                                const double value = items[i].FmtValue.doubleValue;
                                systemByType[e.type] += value;
                                if (e.pid == myPid) processByType[e.type] += value;
                            }
                            s.gpuSystem = 0.0f;
                            s.gpuProcess = 0.0f;
                            for (const auto& [type, value] : systemByType) {
                                if (static_cast<float>(value) > s.gpuSystem) { s.gpuSystem = static_cast<float>(value); s.gpuTopEngine = Narrow(type.c_str()); }
                            }
                            for (const auto& [type, value] : processByType) s.gpuProcess = (std::max)(s.gpuProcess, static_cast<float>(value));
                            const auto it = systemByType.find(L"3D");
                            s.gpu3DSystem = it != systemByType.end() ? static_cast<float>(it->second) : 0.0f;
                            s.gpuSystem = (std::min)(s.gpuSystem, 100.0f);
                            s.gpuProcess = (std::min)(s.gpuProcess, 100.0f);
                        }
                    }
                }

                // ---- メモリ ----
                PROCESS_MEMORY_COUNTERS_EX memory{};
                if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory))) {
                    s.workingSet = memory.WorkingSetSize;
                    s.privateBytes = memory.PrivateUsage;
                }
                if (adapter_) {
                    DXGI_QUERY_VIDEO_MEMORY_INFO video{};
                    if (SUCCEEDED(adapter_->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &video))) {
                        s.vramUsage = video.CurrentUsage;
                        s.vramBudget = video.Budget;
                    }
                }

                std::lock_guard<std::mutex> lock(mutex_);
                latest_ = s;
                Push(history_.cpuProcess, s.cpuProcess);
                Push(history_.cpuSystem, s.cpuSystem);
                Push(history_.gpuProcess, s.gpuProcess);
                Push(history_.gpuSystem, s.gpuSystem);
            }
            if (query) PdhCloseQuery(query);
        }

        static constexpr const char* kEmblemPath = "EngineResources/Textures/Logo/EGGEngineLogo_Emblem.png";

        bool open_ = false;
        bool preferencesApplied_ = false;
        float frameMs_[kFrameHistory] = {};
        int frameCursor_ = 0;
        int frameCount_ = 0;

        std::thread thread_;
        std::atomic<bool> stop_{ false };
        std::atomic<float> usageInterval_{ 0.5f };
        std::mutex mutex_;
        Sample latest_;
        History history_;
        unsigned int processorCount_ = 1;
        Microsoft::WRL::ComPtr<IDXGIAdapter3> adapter_;
        LUID luid_{};
        bool haveLuid_ = false;
        std::string adapterName_;
    };

} // namespace EGGEngine

#endif // EGG_EDITOR
