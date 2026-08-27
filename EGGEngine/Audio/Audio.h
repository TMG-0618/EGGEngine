#pragma once
#include <Windows.h>
#include <xAudio2.h>
#include <fstream>
#include <wrl.h>
#include <map>
#include <string>

#pragma comment(lib,"xAudio2.lib")

namespace EGGEngine {

	class Audio {

	public:

		static Audio* GetInstance() {
			static Audio instance;
			return &instance;
		}

		struct SoundData {

			WAVEFORMATEX wfex;
			BYTE* pBuffer;
			unsigned int bufferSize;

		};

		void Initialize();

		// 名前付きで内部に保存するバージョン
		void SoundLoadWave(
			const char* filename,
			const std::string& name);

		// 通常の効果音
		void SoundPlayWave(
			const std::string& name,
			bool loop = false);

		// BGM停止
		void StopBGM();

		// 名前でアンロード
		void SoundUnLoad(
			const std::string& name);

		SoundData SoundLoadWave(
			const char* filename);

		void SoundUnLoad(
			SoundData* soundData);

		void SoundPlayWave(
			const SoundData& soundData);

		// BGM音量
		void SetBGMVolume(float volume);

		// 効果音音量
		void SetSEVolume(float volume);

		~Audio();

	private:

		struct ChunkHeader
		{
			char id[4];
			uint32_t size;
		};

		struct RiffHeader
		{
			ChunkHeader chunk;
			char type[4];
		};

		struct FormatChunk
		{
			ChunkHeader chunk;
			WAVEFORMATEX fmt;
		};

		Microsoft::WRL::ComPtr<IXAudio2> xAudio2_;

		IXAudio2MasteringVoice* masterVoice_ = nullptr;

		std::map<std::string, SoundData> soundMap_;

		// ==========================================
		// BGM
		// ==========================================

		IXAudio2SourceVoice* bgmSourceVoice_ = nullptr;

		float bgmVolume_ = 1.0f;
		float seVolume_ = 1.0f;

	};

}