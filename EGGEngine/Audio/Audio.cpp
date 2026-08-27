#include "Audio.h"
#include<assert.h>
#include<algorithm>

namespace EGGEngine {

	Audio::~Audio()
	{
		// BGM停止
		StopBGM();

		for (auto& [name, data] : soundMap_)
		{
			SoundUnLoad(&data);
		}

		if (masterVoice_)
		{
			masterVoice_->DestroyVoice();
			masterVoice_ = nullptr;
		}
	}

	void Audio::Initialize() {
		HRESULT result;
		result = XAudio2Create(xAudio2_.GetAddressOf(), 0, XAUDIO2_DEFAULT_PROCESSOR);
		assert(SUCCEEDED(result));
		result = xAudio2_->CreateMasteringVoice(&masterVoice_);
		assert(SUCCEEDED(result));
	}

	Audio::SoundData Audio::SoundLoadWave(const char* filename) {

		//HRESULT result;

		std::ifstream file;

		file.open(filename, std::ios_base::binary);

		assert(file.is_open());

		RiffHeader riff;
		file.read((char*)&riff, sizeof(riff));

		if (strncmp(riff.chunk.id, "RIFF", 4) != 0) {
			assert(0);
		}

		if (strncmp(riff.type, "WAVE", 4) != 0) {
			assert(0);
		}

		FormatChunk format = {};

		file.read((char*)&format, sizeof(ChunkHeader));

		if (strncmp(format.chunk.id, "fmt ", 4) != 0) {
			assert(0);
		}

		assert(format.chunk.size <= sizeof(format.fmt));
		file.read((char*)&format.fmt, format.chunk.size);

		ChunkHeader data;

		file.read((char*)&data, sizeof(data));

		if (strncmp(data.id, "JUNK", 4) == 0) {
			file.seekg(data.size, std::ios_base::cur);
			file.read((char*)&data, sizeof(data));
		}

		if (strncmp(data.id, "data", 4) != 0) {
			assert(0);
		}

		char* pBuffer = new char[data.size];
		file.read(pBuffer, data.size);

		file.close();

		SoundData soundData = {};

		soundData.wfex = format.fmt;
		soundData.pBuffer = reinterpret_cast<BYTE*>(pBuffer);
		soundData.bufferSize = data.size;

		return soundData;
	}

	void Audio::SoundUnLoad(SoundData* soundData) {
		delete[]soundData->pBuffer;

		soundData->pBuffer = 0;
		soundData->bufferSize = 0;
		soundData->wfex = {};
	}

	void Audio::SoundPlayWave(const SoundData& soundData) {

		HRESULT result;

		IXAudio2SourceVoice* pSourceVoice = nullptr;
		result = xAudio2_->CreateSourceVoice(&pSourceVoice, &soundData.wfex);
		assert(SUCCEEDED(result));

		XAUDIO2_BUFFER buf{};
		buf.pAudioData = soundData.pBuffer;
		buf.AudioBytes = soundData.bufferSize;
		buf.Flags = XAUDIO2_END_OF_STREAM;

		result = pSourceVoice->SubmitSourceBuffer(&buf);
		result = pSourceVoice->Start();

	}

	// 名前付きで保存するバージョン
	void Audio::SoundLoadWave(const char* filename, const std::string& name) {
		soundMap_[name] = SoundLoadWave(filename); // 従来版を呼んで保存
	}

	void Audio::SoundPlayWave(
		const std::string& name,
		bool loop)
	{
		assert(soundMap_.contains(name));

		const SoundData& soundData =
			soundMap_.at(name);

		if (loop)
		{
			// ==========================================
			// すでにBGMがあれば停止
			// ==========================================

			StopBGM();

			// ==========================================
			// SourceVoiceを一旦ローカルで作る
			// ==========================================

			IXAudio2SourceVoice* sourceVoice = nullptr;

			HRESULT result =
				xAudio2_->CreateSourceVoice(
					&sourceVoice,
					&soundData.wfex);

			assert(SUCCEEDED(result));
			assert(sourceVoice != nullptr);

			OutputDebugStringA(
				"CreateSourceVoice 完了\n");

			// ==========================================
			// バッファ作成
			// ==========================================

			XAUDIO2_BUFFER buf{};

			buf.pAudioData =
				soundData.pBuffer;

			buf.AudioBytes =
				soundData.bufferSize;

			buf.LoopCount =
				XAUDIO2_LOOP_INFINITE;

			assert(soundData.pBuffer != nullptr);
			assert(soundData.bufferSize > 0);

			OutputDebugStringA(
				"Before SubmitSourceBuffer\n");

			// ==========================================
			// バッファを登録
			// ==========================================

			result =
				sourceVoice->SubmitSourceBuffer(&buf);

			assert(SUCCEEDED(result));

			OutputDebugStringA(
				"SubmitSourceBuffer 完了\n");

			// ==========================================
			// 再生開始
			// ==========================================

			result =
				sourceVoice->SetVolume(bgmVolume_);

			assert(SUCCEEDED(result));

			result =
				sourceVoice->Start();

			assert(SUCCEEDED(result));

			OutputDebugStringA(
				"BGM Start 完了\n");

			// ==========================================
			// 最後にメンバへ保存
			// ==========================================

			bgmSourceVoice_ =
				sourceVoice;
		} else
		{
			// ==========================================
			// 効果音
			// ==========================================

			IXAudio2SourceVoice* sourceVoice = nullptr;

			HRESULT result =
				xAudio2_->CreateSourceVoice(
					&sourceVoice,
					&soundData.wfex);

			assert(SUCCEEDED(result));
			assert(sourceVoice != nullptr);

			XAUDIO2_BUFFER buf{};

			buf.pAudioData =
				soundData.pBuffer;

			buf.AudioBytes =
				soundData.bufferSize;

			buf.Flags =
				XAUDIO2_END_OF_STREAM;

			result =
				sourceVoice->SubmitSourceBuffer(&buf);

			assert(SUCCEEDED(result));

			// SE音量
			result =
				sourceVoice->SetVolume(seVolume_);

			assert(SUCCEEDED(result));

			result =
				sourceVoice->Start();

			assert(SUCCEEDED(result));
		}
	}


	// 名前でアンロード
	void Audio::SoundUnLoad(const std::string& name) {
		assert(soundMap_.contains(name));
		SoundUnLoad(&soundMap_[name]);
		soundMap_.erase(name);
	}

	void Audio::StopBGM()
	{
		if (!bgmSourceVoice_)
		{
			return;
		}

		// 再生停止
		bgmSourceVoice_->Stop();

		// バッファを解除
		bgmSourceVoice_->FlushSourceBuffers();

		// SourceVoice破棄
		bgmSourceVoice_->DestroyVoice();

		bgmSourceVoice_ = nullptr;
	}

	void Audio::SetBGMVolume(float volume)
	{
		// 0.0 ～ 1.0 に制限
		volume = (std::clamp)(volume, 0.0f, 1.0f);

		bgmVolume_ = volume;

		if (bgmSourceVoice_)
		{
			bgmSourceVoice_->SetVolume(bgmVolume_);
		}
	}

	void Audio::SetSEVolume(float volume)
	{
		volume = (std::clamp)(volume, 0.0f, 1.0f);

		seVolume_ = volume;
	}
}