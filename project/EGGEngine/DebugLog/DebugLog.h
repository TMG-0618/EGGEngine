#pragma once
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <utility>
#include <vector>
#include "EGGEngine/Math/Vector/Vector2/Vector2.h"
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

/// <summary>
/// デバッグ用のログとテキスト表示。
///
/// 【ログ】 エディタの「Console」ウィンドウに残る (C# の Debug.Log と同じ場所)。
///         VS の出力ウィンドウと logs/ フォルダのファイルにも書き出す。
///   DebugLog::Log("ステージ {} を読み込みました", stageNo);
///   DebugLog::Warning("テクスチャが見つかりません: {}", path);
///   DebugLog::Error("HP がマイナスです: {}", hp);
///
/// 【デバッグテキスト】 エディタの「Debug Text」ウィンドウに表示する。
///   ・Print … そのフレームだけ表示 (毎フレーム呼べば、値が変わるのをそのまま見られる)
///       DebugLog::Print("Player pos = {:.2f}", player.GetPosition());
///       DebugLog::Print("FPS = {:.1f}", 1.0f / dt);
///   ・Watch … 名前ごとに最後の値を表示し続ける (たまにしか変わらない値の確認用)
///       DebugLog::Watch("State", "Attack");
///       DebugLog::Watch("Combo", comboCount);
///
/// 書式は std::format と同じ ({} に値が入る。{:.2f} で小数 2 桁)。
/// Vector2 / Vector3 / Vector4 もそのまま渡せる ("(1.00, 2.00, 3.00)" のように表示)。
/// 文字の { } を出したいときは {{ }} と書く。
/// </summary>
namespace EGGEngine {

	enum class LogLevel : int {
		Info = 0,
		Warning = 1,
		Error = 2,
	};

	class DebugLog {
	public:
		struct Entry {
			LogLevel level = LogLevel::Info;
			std::string text;
			std::string time;     // "12:34:56" (書いた時刻)
			uint64_t frame = 0;   // 書いたフレーム番号
		};

		struct WatchEntry {
			std::string label;
			std::string value;
			uint64_t frame = 0;   // 最後に更新したフレーム番号
		};

		/// <summary>Console に残すログの最大件数 (古いものから消える)</summary>
		static constexpr size_t kMaxEntries = 1000;

		// -----------------------------------------------
		// ログ
		// -----------------------------------------------
		template <class... Args>
		static void Log(std::format_string<Args...> format, Args&&... args) {
			Write(LogLevel::Info, std::format(format, std::forward<Args>(args)...));
		}
		template <class... Args>
		static void Warning(std::format_string<Args...> format, Args&&... args) {
			Write(LogLevel::Warning, std::format(format, std::forward<Args>(args)...));
		}
		template <class... Args>
		static void Error(std::format_string<Args...> format, Args&&... args) {
			Write(LogLevel::Error, std::format(format, std::forward<Args>(args)...));
		}

		/// <summary>書式を使わずにそのまま書く (別スレッドから呼んでもよい)</summary>
		static void Write(LogLevel level, const std::string& text);

		static std::vector<Entry> GetEntries();
		static void Clear();
		/// <summary>ログが増えたり消えたりするたびに変わる番号 (ウィンドウの自動スクロール用)</summary>
		static uint64_t GetVersion();

		// -----------------------------------------------
		// デバッグテキスト
		// -----------------------------------------------
		template <class... Args>
		static void Print(std::format_string<Args...> format, Args&&... args) {
			PrintText(std::format(format, std::forward<Args>(args)...));
		}

		template <class T>
		static void Watch(const std::string& label, const T& value) {
			SetWatch(label, std::format("{}", value));
		}
		static void Watch(const std::string& label, const char* value) { SetWatch(label, value ? value : ""); }

		static void PrintText(const std::string& text);
		static void SetWatch(const std::string& label, const std::string& value);
		static void ClearWatches();

		/// <summary>このフレームに Print されたテキスト</summary>
		static std::vector<std::string> GetFrameTexts();
		static std::vector<WatchEntry> GetWatches();

		/// <summary>今のフレーム番号</summary>
		static uint64_t GetFrame();

		/// <summary>
		/// フレームの始まり (EGGEngine::Update が呼ぶ)。前のフレームの Print を表示用に確定させてから消す。
		/// (Print はシーンの Update 中に呼ばれ、ImGui の描画はその後なので、表示するのは「直前に確定したフレーム」の分)
		/// </summary>
		static void BeginFrame();
	};

} // namespace EGGEngine

// ---- Vector を std::format に渡せるようにする ({:.2f} などの指定は各成分に効く) ----
template <>
struct std::formatter<Vector2, char> : std::formatter<float, char> {
	auto format(const Vector2& v, std::format_context& ctx) const {
		auto out = std::format_to(ctx.out(), "(");
		ctx.advance_to(out); out = std::formatter<float, char>::format(v.x, ctx);
		out = std::format_to(out, ", ");
		ctx.advance_to(out); out = std::formatter<float, char>::format(v.y, ctx);
		return std::format_to(out, ")");
	}
};

template <>
struct std::formatter<Vector3, char> : std::formatter<float, char> {
	auto format(const Vector3& v, std::format_context& ctx) const {
		auto out = std::format_to(ctx.out(), "(");
		ctx.advance_to(out); out = std::formatter<float, char>::format(v.x, ctx);
		out = std::format_to(out, ", ");
		ctx.advance_to(out); out = std::formatter<float, char>::format(v.y, ctx);
		out = std::format_to(out, ", ");
		ctx.advance_to(out); out = std::formatter<float, char>::format(v.z, ctx);
		return std::format_to(out, ")");
	}
};

template <>
struct std::formatter<Vector4, char> : std::formatter<float, char> {
	auto format(const Vector4& v, std::format_context& ctx) const {
		auto out = std::format_to(ctx.out(), "(");
		ctx.advance_to(out); out = std::formatter<float, char>::format(v.x, ctx);
		out = std::format_to(out, ", ");
		ctx.advance_to(out); out = std::formatter<float, char>::format(v.y, ctx);
		out = std::format_to(out, ", ");
		ctx.advance_to(out); out = std::formatter<float, char>::format(v.z, ctx);
		out = std::format_to(out, ", ");
		ctx.advance_to(out); out = std::formatter<float, char>::format(v.w, ctx);
		return std::format_to(out, ")");
	}
};
