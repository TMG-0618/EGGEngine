#include "DebugLog.h"
#include <Windows.h>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>

namespace EGGEngine {

	namespace {
		// ログはスクリプトのビルド用スレッドからも書かれるので、全部この mutex で守る
		std::mutex gMutex;

		std::deque<DebugLog::Entry> gEntries;
		uint64_t gVersion = 0;

		std::vector<std::string> gFrameTexts;      // このフレームに Print されたもの (書き込み中)
		std::vector<std::string> gShownTexts;      // 前のフレームで確定したもの (表示用)
		std::vector<DebugLog::WatchEntry> gWatches;
		uint64_t gFrame = 0;

		std::ofstream gFile;
		bool gFileOpened = false;

		std::tm LocalTime() {
			const std::time_t now = std::time(nullptr);
			std::tm local{};
			localtime_s(&local, &now);
			return local;
		}

		std::wstring Widen(const std::string& text) {
			if (text.empty()) return std::wstring();
			const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
			std::wstring result(static_cast<size_t>(size), L'\0');
			MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size);
			return result;
		}

		// logs/年月日_時分秒.log を最初の書き込みで開く (mutex を持った状態で呼ぶこと)
		void OpenFileIfNeeded() {
			if (gFileOpened) return;
			gFileOpened = true;
			std::error_code ec;
			std::filesystem::create_directories("logs", ec);
			char name[64];
			const std::tm t = LocalTime();
			std::snprintf(name, sizeof(name), "logs/%04d%02d%02d_%02d%02d%02d.log",
				t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
			gFile.open(name, std::ios::out | std::ios::trunc);
		}

		const char* LevelTag(LogLevel level) {
			switch (level) {
			case LogLevel::Warning: return "[Warning] ";
			case LogLevel::Error:   return "[Error] ";
			default:                return "";
			}
		}
	}

	// ============================================================
	// ログ
	// ============================================================
	void DebugLog::Write(LogLevel level, const std::string& text) {
		char time[16];
		const std::tm t = LocalTime();
		std::snprintf(time, sizeof(time), "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);

		const std::string line = std::string(time) + " " + LevelTag(level) + text + "\n";
		OutputDebugStringW(Widen(line).c_str());   // VS の出力ウィンドウ (日本語が化けないようワイド文字で)

		std::lock_guard<std::mutex> lock(gMutex);
		OpenFileIfNeeded();
		if (gFile) {
			gFile << line;
			gFile.flush();   // 落ちたときにも最後まで残るように
		}
		gEntries.push_back({ level, text, time, gFrame });
		while (gEntries.size() > kMaxEntries) gEntries.pop_front();
		++gVersion;
	}

	std::vector<DebugLog::Entry> DebugLog::GetEntries() {
		std::lock_guard<std::mutex> lock(gMutex);
		return std::vector<Entry>(gEntries.begin(), gEntries.end());
	}

	void DebugLog::Clear() {
		std::lock_guard<std::mutex> lock(gMutex);
		gEntries.clear();
		++gVersion;
	}

	uint64_t DebugLog::GetVersion() {
		std::lock_guard<std::mutex> lock(gMutex);
		return gVersion;
	}

	// ============================================================
	// デバッグテキスト
	// ============================================================
	void DebugLog::PrintText(const std::string& text) {
		std::lock_guard<std::mutex> lock(gMutex);
		gFrameTexts.push_back(text);
	}

	void DebugLog::SetWatch(const std::string& label, const std::string& value) {
		std::lock_guard<std::mutex> lock(gMutex);
		for (WatchEntry& w : gWatches) {
			if (w.label == label) {
				w.value = value;
				w.frame = gFrame;
				return;
			}
		}
		gWatches.push_back({ label, value, gFrame });
	}

	void DebugLog::ClearWatches() {
		std::lock_guard<std::mutex> lock(gMutex);
		gWatches.clear();
	}

	std::vector<std::string> DebugLog::GetFrameTexts() {
		std::lock_guard<std::mutex> lock(gMutex);
		// このフレームの Update で Print されたものがあればそれを、無ければ前のフレームの分を見せる
		return gFrameTexts.empty() ? gShownTexts : gFrameTexts;
	}

	std::vector<DebugLog::WatchEntry> DebugLog::GetWatches() {
		std::lock_guard<std::mutex> lock(gMutex);
		return gWatches;
	}

	uint64_t DebugLog::GetFrame() {
		std::lock_guard<std::mutex> lock(gMutex);
		return gFrame;
	}

	void DebugLog::BeginFrame() {
		std::lock_guard<std::mutex> lock(gMutex);
		gShownTexts = std::move(gFrameTexts);
		gFrameTexts.clear();
		++gFrame;
	}

} // namespace EGGEngine
