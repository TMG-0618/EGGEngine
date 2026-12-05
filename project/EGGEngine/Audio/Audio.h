#pragma once
// ============================================================
// Audio : 音の読み込みと再生 (XAudio2)
//
//   ■読み込み : SoundLoad(ファイル, 名前)
//     ・.wav            : 自前で読む (RIFF のチャンクを順に見て、fmt と data 以外 (LIST / JUNK など) は読み飛ばす)
//     ・.mp3 / .m4a / .aac / .wma など : Media Foundation で PCM (16bit) に変換して読む
//     ※ SoundLoadWave は昔の名前。中身は SoundLoad と同じで、mp3 なども読める
//
//   ■再生
//     SoundPlay(名前)          : 効果音。重ねて鳴らせる。鳴り終わったボイスは Update で片付ける
//     SoundPlay(名前, true)    : BGM (ループ)。BGM は 1 本だけで、新しく鳴らすと前の BGM は止まる
//     StopBGM / StopAllSE      : 止める
//     SetBGMVolume / SetSEVolume : 音量 (0 ～ 1)
//
//   ■タグ付きの再生 (サウンドコンポーネント PlaySound / StopSound / SoundVolume と、C# の Audio クラスが使う)
//     Play(ファイル, オプション)  : 鳴らして番号 (ハンドル) を返す。ファイルは初めて使うときに自動で読み込む
//                                  オプション : tag (まとめて止める・音量を変えるための名前)、loop、volume、pitch、fadeIn など
//     Stop(ハンドル) / StopTag(タグ) : 止める (fadeOut 秒かけて小さくしてから止められる)
//     SetVolume / SetTagVolume     : 音量を変える (fade 秒かけて変えられる)。タグの音量は、あとから鳴らした音にも効く
//     SetTagPaused                 : 一時停止 / 再開
//     ゲームのポーズ中・エディタの一時停止中は、ignorePause でない音は止まる (解けると続きから鳴る)
//     StopSceneSounds : keepOnSceneChange でない音を全部止める (シーンを切り替えるとき・Play を止めるとき)
//     実際の音量 = volume × タグの音量 × (ループなら BGM の音量 / それ以外は SE の音量) × マスター音量
//
//   ■音量の設定 (オプション画面)
//     SetMasterVolume / SetBGMVolume / SetSEVolume : マスター / BGM (ループの音) / SE (それ以外) の音量 (0 ～ 1)
//     SaveVolumeSettings / LoadVolumeSettings : 3 つの音量をファイル (SaveData/AudioSettings.json) に保存 / 読み込み
//       Initialize の最後に自動で読み込む。保存はオプション画面のシークバー (UISlider) が値を変えたときに行う
//
//   ■毎フレーム : Update (EGGEngine::Update から呼ぶ)。鳴り終わった効果音のボイスを解放する
//   ■終了       : Finalize (EGGEngine::Finalize から、CoUninitialize より前に呼ぶ)
// ============================================================
#include <Windows.h>
#include <xaudio2.h>
#include <wrl.h>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#pragma comment(lib, "xaudio2.lib")

namespace EGGEngine {

	class Audio {
	public:
		static Audio* GetInstance() {
			static Audio instance;
			return &instance;
		}

		// 読み込んだ音 (PCM)
		struct SoundData {
			std::vector<BYTE> format;   // WAVEFORMATEX (WAVEFORMATEXTENSIBLE のこともあるので、大きさごと持つ)
			std::vector<BYTE> buffer;   // 波形
			const WAVEFORMATEX* Format() const { return reinterpret_cast<const WAVEFORMATEX*>(format.data()); }
			bool IsValid() const { return format.size() >= sizeof(WAVEFORMATEX) && !buffer.empty(); }
		};

		void Initialize();
		void Update();
		void Finalize();

		// 音を読み込んで、名前で覚える (wav / mp3 / m4a / aac / wma など)。失敗したら false
		bool SoundLoad(const char* filename, const std::string& name);
		// 昔の名前 (中身は SoundLoad と同じ)
		bool SoundLoadWave(const char* filename, const std::string& name) { return SoundLoad(filename, name); }

		// 鳴らす。loop = true で BGM (ループ)
		void SoundPlay(const std::string& name, bool loop = false);
		// 昔の名前 (中身は SoundPlay と同じ)
		void SoundPlayWave(const std::string& name, bool loop = false) { SoundPlay(name, loop); }

		void StopBGM();
		void StopAllSE();

		// 名前で解放する (鳴っている最中なら止めてから)
		void SoundUnLoad(const std::string& name);

		void SetBGMVolume(float volume);
		void SetSEVolume(float volume);
		float GetBGMVolume() const { return bgmVolume_; }
		float GetSEVolume() const { return seVolume_; }

		bool IsLoaded(const std::string& name) const { return soundMap_.contains(name); }
		bool IsBGMPlaying() const { return bgmVoice_ != nullptr; }

		// ---- タグ付きの再生 ----
		struct PlayOptions {
			std::string tag;                // まとめて止める・音量を変えるための名前 (空でもよい)
			bool loop = false;
			float volume = 1.0f;            // 0 〜 (1 より大きくすると大きくなる)
			float pitch = 1.0f;             // 再生の速さ (音の高さ)。0.25 〜 4
			float fadeIn = 0.0f;            // 秒。0 = すぐ最大
			bool keepOnSceneChange = false; // シーンを切り替えても鳴らし続ける (BGM 用)
			bool ignorePause = false;       // ゲームのポーズ中も鳴らし続ける (ポーズメニューの音など)
		};
		// clip はファイルのパス (resources/... の .wav / .mp3 など)。戻り値 = ハンドル (0 = 失敗)
		uint32_t Play(const std::string& clip, const PlayOptions& options);
		// 先に読み込んでおく (初めて鳴らすときに引っかからないように)
		bool Preload(const std::string& clip);
		void Stop(uint32_t handle, float fadeOut = 0.0f);
		// tag が空か "*" なら、タグ付きの再生で鳴らした音を全部止める
		void StopTag(const std::string& tag, float fadeOut = 0.0f);
		void StopAllSounds(float fadeOut = 0.0f);
		// keepOnSceneChange でない音を全部止める
		void StopSceneSounds();
		void SetVolume(uint32_t handle, float volume, float fade = 0.0f);
		void SetTagVolume(const std::string& tag, float volume, float fade = 0.0f);
		float GetTagVolume(const std::string& tag) const;
		void SetPitch(uint32_t handle, float pitch);
		void SetTagPitch(const std::string& tag, float pitch);
		void SetPaused(uint32_t handle, bool paused);
		void SetTagPaused(const std::string& tag, bool paused);
		bool IsPlaying(uint32_t handle) const;
		bool IsTagPlaying(const std::string& tag) const;
		void SetMasterVolume(float volume);
		float GetMasterVolume() const { return masterVolume_; }

		// ---- 音量の設定の保存 / 読み込み (マスター・BGM・SE) ----
		static constexpr const char* kVolumeSettingsPath = "SaveData/AudioSettings.json";
		bool LoadVolumeSettings(const std::string& path = kVolumeSettingsPath);
		bool SaveVolumeSettings(const std::string& path = kVolumeSettingsPath) const;
		// 初期値 (保存した設定が無いとき) : マスター 100% / BGM 50% / SE 50%
		static constexpr float kDefaultMasterVolume = 1.0f;
		static constexpr float kDefaultBGMVolume = 0.5f;
		static constexpr float kDefaultSEVolume = 0.5f;
		// 初期値に戻してから、今の作業フォルダ (プロジェクト) の設定を読み直す。
		// ランチャーでプロジェクトを開いたとき用 (Initialize の時点ではエンジンのフォルダの設定を読んでいるので)
		void ReloadVolumeSettings();

	private:
		Audio() = default;
		~Audio() = default;     // 解放は Finalize で行う (CoUninitialize の後に XAudio2 を触らないため)
		Audio(const Audio&) = delete;
		Audio& operator=(const Audio&) = delete;

		static bool LoadWave(const std::wstring& path, SoundData& out);
		static bool LoadMediaFoundation(const std::wstring& path, SoundData& out);

		IXAudio2SourceVoice* CreateVoice(const SoundData& data, bool loop, float volume);
		void DestroyVoicesUsing(const SoundData& data);

		// 値を時間をかけて変える (音量のフェード用)
		struct Fade {
			float value = 1.0f, from = 1.0f, to = 1.0f, time = 0.0f, duration = 0.0f;
			void Start(float target, float seconds);
			void Tick(float dt);
			bool Done() const { return duration <= 0.0f || time >= duration; }
		};
		struct Sound {
			uint32_t handle = 0;
			IXAudio2SourceVoice* voice = nullptr;
			const SoundData* data = nullptr;
			std::string tag;
			bool loop = false;
			Fade volume;                    // 呼んだ人が決めた音量 (SetVolume)
			Fade gain;                      // フェードイン / フェードアウト (0 〜 1)
			bool stopping = false;          // フェードアウトが終わったら止める
			bool keepOnSceneChange = false;
			bool ignorePause = false;
			bool userPaused = false;
			bool running = true;            // 今ボイスが動いているか
		};
		Sound* FindSound(uint32_t handle);
		const Sound* FindSound(uint32_t handle) const;
		static bool TagMatches(const std::string& filter, const std::string& tag) { return filter.empty() || filter == "*" || filter == tag; }
		void DestroySound(Sound& sound);
		void UpdateSounds();

		struct PlayingSE {
			IXAudio2SourceVoice* voice = nullptr;
			const SoundData* data = nullptr;
		};

		Microsoft::WRL::ComPtr<IXAudio2> xAudio2_;
		IXAudio2MasteringVoice* masterVoice_ = nullptr;
		bool mediaFoundationStarted_ = false;

		std::map<std::string, SoundData> soundMap_;

		IXAudio2SourceVoice* bgmVoice_ = nullptr;
		const SoundData* bgmData_ = nullptr;
		std::vector<PlayingSE> seVoices_;

		float bgmVolume_ = kDefaultBGMVolume;
		float seVolume_ = kDefaultSEVolume;

		std::vector<Sound> sounds_;
		std::map<std::string, Fade> tagVolumes_;
		uint32_t nextHandle_ = 1;
		float masterVolume_ = kDefaultMasterVolume;
		int64_t lastTick_ = 0;              // Update の間の時間を測る (QueryPerformanceCounter)
	};

}
