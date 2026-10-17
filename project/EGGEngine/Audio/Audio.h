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

	private:
		Audio() = default;
		~Audio() = default;     // 解放は Finalize で行う (CoUninitialize の後に XAudio2 を触らないため)
		Audio(const Audio&) = delete;
		Audio& operator=(const Audio&) = delete;

		static bool LoadWave(const std::wstring& path, SoundData& out);
		static bool LoadMediaFoundation(const std::wstring& path, SoundData& out);

		IXAudio2SourceVoice* CreateVoice(const SoundData& data, bool loop, float volume);
		void DestroyVoicesUsing(const SoundData& data);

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

		float bgmVolume_ = 1.0f;
		float seVolume_ = 1.0f;
	};

}
