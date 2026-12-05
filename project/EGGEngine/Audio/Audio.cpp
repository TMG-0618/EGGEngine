#include "Audio.h"
#include "EGGEngine/SceneManager/EngineScreens.h"
#include "EGGEngine/Core/GamePause.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

namespace EGGEngine {

	namespace {
		void LogAudio(const std::string& message) {
			OutputDebugStringA(("[Audio] " + message + "\n").c_str());
		}

		std::wstring ToWide(const char* utf8) {
			const int length = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
			if (length <= 0) return {};
			std::wstring result(static_cast<size_t>(length - 1), L'\0');
			MultiByteToWideChar(CP_UTF8, 0, utf8, -1, result.data(), length);
			return result;
		}

		std::wstring LowerExtension(const std::wstring& path) {
			std::wstring ext = std::filesystem::path(path).extension().wstring();
			std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
			return ext;
		}
	}

	// ============================================================
	// 初期化・毎フレーム・終了
	// ============================================================
	void Audio::Initialize() {
		HRESULT hr = XAudio2Create(xAudio2_.GetAddressOf(), 0, XAUDIO2_DEFAULT_PROCESSOR);
		if (FAILED(hr)) { LogAudio("XAudio2Create に失敗"); return; }
		hr = xAudio2_->CreateMasteringVoice(&masterVoice_);
		if (FAILED(hr)) { LogAudio("CreateMasteringVoice に失敗 (音の出力先がない?)"); masterVoice_ = nullptr; }

		// mp3 などを読むための Media Foundation
		mediaFoundationStarted_ = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
		if (!mediaFoundationStarted_) LogAudio("MFStartup に失敗 (wav 以外は読めません)");

		// 前回オプション画面で決めた音量 (ファイルが無ければ初期値 : マスター 100% / BGM 50% / SE 50%)
		LoadVolumeSettings();
	}

	void Audio::Update() {
		UpdateSounds();
		// 鳴り終わった効果音のボイスを解放する (コールバックの中では DestroyVoice できないので、ここで見る)
		for (auto it = seVoices_.begin(); it != seVoices_.end();) {
			XAUDIO2_VOICE_STATE state{};
			it->voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
			if (state.BuffersQueued == 0) {
				it->voice->DestroyVoice();
				it = seVoices_.erase(it);
			} else {
				++it;
			}
		}
	}

	void Audio::Finalize() {
		StopBGM();
		StopAllSE();
		for (Sound& sound : sounds_) DestroySound(sound);
		sounds_.clear();
		soundMap_.clear();
		if (masterVoice_) { masterVoice_->DestroyVoice(); masterVoice_ = nullptr; }
		xAudio2_.Reset();
		if (mediaFoundationStarted_) { MFShutdown(); mediaFoundationStarted_ = false; }
	}

	// ============================================================
	// 読み込み
	// ============================================================
	bool Audio::SoundLoad(const char* filename, const std::string& name) {
		EngineScreens::Tick(filename);     // 起動画面 / ローディング画面の読み込み中なら、画面を描き直す
		const std::wstring path = ToWide(filename);
		SoundData data;
		bool ok = false;
		if (LowerExtension(path) == L".wav") {
			ok = LoadWave(path, data);
			// 自前で読めない wav (圧縮形式など) は Media Foundation に任せる
			if (!ok && mediaFoundationStarted_) ok = LoadMediaFoundation(path, data);
		} else if (mediaFoundationStarted_) {
			ok = LoadMediaFoundation(path, data);
		}
		if (!ok || !data.IsValid()) {
			LogAudio(std::string("読み込みに失敗 : ") + filename);
			return false;
		}

		// 同じ名前で読み直すときは、前の音を使っているボイスを止めてから入れ替える
		if (auto it = soundMap_.find(name); it != soundMap_.end()) DestroyVoicesUsing(it->second);
		soundMap_[name] = std::move(data);
		return true;
	}

	bool Audio::LoadWave(const std::wstring& path, SoundData& out) {
		std::ifstream file(std::filesystem::path(path), std::ios_base::binary);
		if (!file.is_open()) return false;

		struct ChunkHeader { char id[4]; uint32_t size; };
		ChunkHeader riff{};
		char waveType[4]{};
		file.read(reinterpret_cast<char*>(&riff), sizeof(riff));
		file.read(waveType, 4);
		if (!file || std::strncmp(riff.id, "RIFF", 4) != 0 || std::strncmp(waveType, "WAVE", 4) != 0) return false;

		bool hasFormat = false, hasData = false;
		ChunkHeader chunk{};
		while (!(hasFormat && hasData) && file.read(reinterpret_cast<char*>(&chunk), sizeof(chunk))) {
			if (std::strncmp(chunk.id, "fmt ", 4) == 0) {
				// WAVEFORMATEXTENSIBLE など、WAVEFORMATEX より大きい形式もそのまま持つ
				out.format.assign((std::max)(static_cast<size_t>(chunk.size), sizeof(WAVEFORMATEX)), 0);
				file.read(reinterpret_cast<char*>(out.format.data()), chunk.size);
				if (chunk.size < sizeof(WAVEFORMATEX)) reinterpret_cast<WAVEFORMATEX*>(out.format.data())->cbSize = 0;
				hasFormat = true;
			} else if (std::strncmp(chunk.id, "data", 4) == 0) {
				out.buffer.resize(chunk.size);
				file.read(reinterpret_cast<char*>(out.buffer.data()), chunk.size);
				out.buffer.resize(static_cast<size_t>(file.gcount()));   // ファイルが途中で切れていても、読めた所まで使う
				hasData = true;
			} else {
				// LIST / JUNK / bext など、使わないチャンクは読み飛ばす
				file.seekg(chunk.size, std::ios_base::cur);
			}
			if (chunk.size & 1) file.seekg(1, std::ios_base::cur);  // チャンクは 2 バイト単位にそろえてある
		}
		if (!hasFormat || !hasData) return false;

		// XAudio2 がそのまま鳴らせるのは PCM / float / EXTENSIBLE。それ以外 (ADPCM など) は Media Foundation に回す
		const WORD tag = out.Format()->wFormatTag;
		return tag == WAVE_FORMAT_PCM || tag == WAVE_FORMAT_IEEE_FLOAT || tag == WAVE_FORMAT_EXTENSIBLE;
	}

	bool Audio::LoadMediaFoundation(const std::wstring& path, SoundData& out) {
		using Microsoft::WRL::ComPtr;
		out = {};

		ComPtr<IMFSourceReader> reader;
		if (FAILED(MFCreateSourceReaderFromURL(path.c_str(), nullptr, &reader))) return false;

		const DWORD stream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
		reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
		reader->SetStreamSelection(stream, TRUE);

		// 出力を 16bit PCM にしてもらう
		ComPtr<IMFMediaType> pcmType;
		if (FAILED(MFCreateMediaType(&pcmType))) return false;
		pcmType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
		pcmType->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
		pcmType->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
		if (FAILED(reader->SetCurrentMediaType(stream, nullptr, pcmType.Get()))) return false;

		ComPtr<IMFMediaType> outType;
		if (FAILED(reader->GetCurrentMediaType(stream, &outType))) return false;
		WAVEFORMATEX* wfx = nullptr;
		UINT32 wfxSize = 0;
		if (FAILED(MFCreateWaveFormatExFromMFMediaType(outType.Get(), &wfx, &wfxSize))) return false;
		out.format.assign(reinterpret_cast<BYTE*>(wfx), reinterpret_cast<BYTE*>(wfx) + wfxSize);
		CoTaskMemFree(wfx);

		// 最後まで読んで、PCM をつなげる
		for (;;) {
			DWORD flags = 0;
			ComPtr<IMFSample> sample;
			if (FAILED(reader->ReadSample(stream, 0, nullptr, &flags, nullptr, &sample))) return false;
			if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
			if (!sample) continue;

			ComPtr<IMFMediaBuffer> buffer;
			if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) return false;
			BYTE* bytes = nullptr;
			DWORD length = 0;
			if (FAILED(buffer->Lock(&bytes, nullptr, &length))) return false;
			out.buffer.insert(out.buffer.end(), bytes, bytes + length);
			buffer->Unlock();
		}
		return out.IsValid();
	}

	// ============================================================
	// 再生
	// ============================================================
	IXAudio2SourceVoice* Audio::CreateVoice(const SoundData& data, bool loop, float volume) {
		if (!xAudio2_ || !masterVoice_ || !data.IsValid()) return nullptr;

		IXAudio2SourceVoice* voice = nullptr;
		if (FAILED(xAudio2_->CreateSourceVoice(&voice, data.Format(), 0, 4.0f))) {   // 4.0 = pitch を 4 倍まで上げられる
			LogAudio("CreateSourceVoice に失敗");
			return nullptr;
		}

		XAUDIO2_BUFFER buffer{};
		buffer.pAudioData = data.buffer.data();
		buffer.AudioBytes = static_cast<UINT32>(data.buffer.size());
		buffer.Flags = XAUDIO2_END_OF_STREAM;
		buffer.LoopCount = loop ? XAUDIO2_LOOP_INFINITE : 0;

		if (FAILED(voice->SubmitSourceBuffer(&buffer))) {
			LogAudio("SubmitSourceBuffer に失敗");
			voice->DestroyVoice();
			return nullptr;
		}
		voice->SetVolume(volume);
		voice->Start();
		return voice;
	}

	void Audio::SoundPlay(const std::string& name, bool loop) {
		auto it = soundMap_.find(name);
		if (it == soundMap_.end()) {
			LogAudio("読み込まれていない音 : " + name);
			return;
		}
		const SoundData& data = it->second;

		if (loop) {
			StopBGM();
			bgmVoice_ = CreateVoice(data, true, bgmVolume_);
			bgmData_ = bgmVoice_ ? &data : nullptr;
		} else {
			Update();   // 鳴り終わったボイスを先に片付ける
			if (IXAudio2SourceVoice* voice = CreateVoice(data, false, seVolume_)) seVoices_.push_back({ voice, &data });
		}
	}

	void Audio::StopBGM() {
		if (!bgmVoice_) return;
		bgmVoice_->Stop();
		bgmVoice_->FlushSourceBuffers();
		bgmVoice_->DestroyVoice();
		bgmVoice_ = nullptr;
		bgmData_ = nullptr;
	}

	void Audio::StopAllSE() {
		for (PlayingSE& se : seVoices_) {
			se.voice->Stop();
			se.voice->FlushSourceBuffers();
			se.voice->DestroyVoice();
		}
		seVoices_.clear();
	}

	void Audio::DestroyVoicesUsing(const SoundData& data) {
		if (bgmData_ == &data) StopBGM();
		for (auto it = sounds_.begin(); it != sounds_.end();) {
			if (it->data == &data) { DestroySound(*it); it = sounds_.erase(it); }
			else ++it;
		}
		for (auto it = seVoices_.begin(); it != seVoices_.end();) {
			if (it->data == &data) {
				it->voice->Stop();
				it->voice->FlushSourceBuffers();
				it->voice->DestroyVoice();
				it = seVoices_.erase(it);
			} else {
				++it;
			}
		}
	}

	void Audio::SoundUnLoad(const std::string& name) {
		auto it = soundMap_.find(name);
		if (it == soundMap_.end()) return;
		// 波形を消す前に、その音を鳴らしているボイスを止める (消した後に読みに行かないように)
		DestroyVoicesUsing(it->second);
		soundMap_.erase(it);
	}

	// ============================================================
	// 音量
	// ============================================================
	void Audio::SetBGMVolume(float volume) {
		bgmVolume_ = (std::clamp)(volume, 0.0f, 1.0f);
		if (bgmVoice_) bgmVoice_->SetVolume(bgmVolume_);
	}

	void Audio::SetSEVolume(float volume) {
		seVolume_ = (std::clamp)(volume, 0.0f, 1.0f);
		for (PlayingSE& se : seVoices_) se.voice->SetVolume(seVolume_);
	}

	// ============================================================
	// タグ付きの再生
	// ============================================================
	void Audio::Fade::Start(float target, float seconds) {
		from = value;
		to = target;
		time = 0.0f;
		duration = (std::max)(0.0f, seconds);
		if (duration <= 0.0f) value = to;
	}

	void Audio::Fade::Tick(float dt) {
		if (duration <= 0.0f || time >= duration) { value = to; return; }
		time += dt;
		const float t = (std::min)(time / duration, 1.0f);
		value = from + (to - from) * t;
	}

	bool Audio::Preload(const std::string& clip) {
		if (clip.empty()) return false;
		if (IsLoaded(clip)) return true;
		std::error_code ec;
		if (!std::filesystem::is_regular_file(std::filesystem::path(reinterpret_cast<const char8_t*>(clip.c_str())), ec)) {
			LogAudio("ファイルが見つからない : " + clip);
			return false;
		}
		return SoundLoad(clip.c_str(), clip);
	}

	uint32_t Audio::Play(const std::string& clip, const PlayOptions& options) {
		if (!Preload(clip)) return 0;
		const SoundData& data = soundMap_.at(clip);
		IXAudio2SourceVoice* voice = CreateVoice(data, options.loop, 0.0f);   // 音量は下の UpdateSounds で入れる
		if (!voice) return 0;

		Sound sound;
		sound.handle = nextHandle_++;
		if (nextHandle_ == 0) nextHandle_ = 1;
		sound.voice = voice;
		sound.data = &data;
		sound.tag = options.tag;
		sound.loop = options.loop;
		sound.volume.Start((std::max)(0.0f, options.volume), 0.0f);
		sound.gain.value = options.fadeIn > 0.0f ? 0.0f : 1.0f;
		sound.gain.Start(1.0f, options.fadeIn);
		sound.keepOnSceneChange = options.keepOnSceneChange;
		sound.ignorePause = options.ignorePause;
		voice->SetFrequencyRatio((std::clamp)(options.pitch, 0.25f, 4.0f));
		const uint32_t handle = sound.handle;
		sounds_.push_back(std::move(sound));
		UpdateSounds();     // 音量を今すぐ入れる (1 フレーム大きな音が出ないように)
		return handle;
	}

	Audio::Sound* Audio::FindSound(uint32_t handle) {
		for (Sound& sound : sounds_) if (sound.handle == handle) return &sound;
		return nullptr;
	}

	const Audio::Sound* Audio::FindSound(uint32_t handle) const {
		for (const Sound& sound : sounds_) if (sound.handle == handle) return &sound;
		return nullptr;
	}

	void Audio::DestroySound(Sound& sound) {
		if (!sound.voice) return;
		sound.voice->Stop();
		sound.voice->FlushSourceBuffers();
		sound.voice->DestroyVoice();
		sound.voice = nullptr;
	}

	void Audio::Stop(uint32_t handle, float fadeOut) {
		Sound* sound = FindSound(handle);
		if (!sound) return;
		sound->stopping = true;
		sound->gain.Start(0.0f, fadeOut);
		if (fadeOut <= 0.0f) UpdateSounds();
	}

	void Audio::StopTag(const std::string& tag, float fadeOut) {
		for (Sound& sound : sounds_) {
			if (!TagMatches(tag, sound.tag) || (sound.stopping && fadeOut > 0.0f)) continue;
			sound.stopping = true;
			sound.gain.Start(0.0f, fadeOut);
		}
		if (fadeOut <= 0.0f) UpdateSounds();
	}

	void Audio::StopAllSounds(float fadeOut) {
		StopTag(std::string(), fadeOut);
	}

	void Audio::StopSceneSounds() {
		for (auto it = sounds_.begin(); it != sounds_.end();) {
			if (!it->keepOnSceneChange) { DestroySound(*it); it = sounds_.erase(it); }
			else ++it;
		}
	}

	void Audio::SetVolume(uint32_t handle, float volume, float fade) {
		if (Sound* sound = FindSound(handle)) sound->volume.Start((std::max)(0.0f, volume), fade);
		if (fade <= 0.0f) UpdateSounds();
	}

	void Audio::SetTagVolume(const std::string& tag, float volume, float fade) {
		if (tag.empty() || tag == "*") {
			// 全部のタグ (今あるタグと、タグなし) に同じ音量を入れる
			for (auto& [name, value] : tagVolumes_) value.Start((std::max)(0.0f, volume), fade);
			tagVolumes_[std::string()].Start((std::max)(0.0f, volume), fade);
		} else {
			tagVolumes_[tag].Start((std::max)(0.0f, volume), fade);
		}
		if (fade <= 0.0f) UpdateSounds();
	}

	float Audio::GetTagVolume(const std::string& tag) const {
		auto it = tagVolumes_.find(tag);
		return it != tagVolumes_.end() ? it->second.to : 1.0f;
	}

	void Audio::SetPitch(uint32_t handle, float pitch) {
		if (Sound* sound = FindSound(handle); sound && sound->voice) sound->voice->SetFrequencyRatio((std::clamp)(pitch, 0.25f, 4.0f));
	}

	void Audio::SetTagPitch(const std::string& tag, float pitch) {
		for (Sound& sound : sounds_) {
			if (TagMatches(tag, sound.tag) && sound.voice) sound.voice->SetFrequencyRatio((std::clamp)(pitch, 0.25f, 4.0f));
		}
	}

	void Audio::SetPaused(uint32_t handle, bool paused) {
		if (Sound* sound = FindSound(handle)) sound->userPaused = paused;
		UpdateSounds();
	}

	void Audio::SetTagPaused(const std::string& tag, bool paused) {
		for (Sound& sound : sounds_) if (TagMatches(tag, sound.tag)) sound.userPaused = paused;
		UpdateSounds();
	}

	bool Audio::IsPlaying(uint32_t handle) const {
		const Sound* sound = FindSound(handle);
		return sound && !sound->stopping;
	}

	bool Audio::IsTagPlaying(const std::string& tag) const {
		for (const Sound& sound : sounds_) if (TagMatches(tag, sound.tag) && !sound.stopping) return true;
		return false;
	}

	// ============================================================
	// 音量の設定の保存 / 読み込み
	//   { "master": 1.0, "bgm": 1.0, "se": 1.0 } だけの小さなファイル
	// ============================================================
	bool Audio::LoadVolumeSettings(const std::string& path) {
		std::ifstream file(std::filesystem::path(path), std::ios::binary);
		if (!file) return false;
		const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		// "名前": 数値 を探す (見つからなければ今の値のまま)
		auto read = [&text](const char* key, float current) {
			const std::string quoted = std::string("\"") + key + "\"";
			size_t at = text.find(quoted);
			if (at == std::string::npos) return current;
			at = text.find(':', at + quoted.size());
			if (at == std::string::npos) return current;
			char* end = nullptr;
			const float value = std::strtof(text.c_str() + at + 1, &end);
			if (end == text.c_str() + at + 1 || !std::isfinite(value)) return current;
			return (std::clamp)(value, 0.0f, 1.0f);
		};
		SetMasterVolume(read("master", masterVolume_));
		SetBGMVolume(read("bgm", bgmVolume_));
		SetSEVolume(read("se", seVolume_));
		return true;
	}

	void Audio::ReloadVolumeSettings() {
		SetMasterVolume(kDefaultMasterVolume);
		SetBGMVolume(kDefaultBGMVolume);
		SetSEVolume(kDefaultSEVolume);
		LoadVolumeSettings();
	}

	bool Audio::SaveVolumeSettings(const std::string& path) const {
		const std::filesystem::path file(path);   // パスは英数字だけの想定 (SaveData/AudioSettings.json)
		std::error_code ec;
		if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), ec);
		std::ofstream out(file, std::ios::binary | std::ios::trunc);
		if (!out) { LogAudio("音量の設定を保存できませんでした"); return false; }
		char text[160];
		std::snprintf(text, sizeof(text), "{\n    \"master\": %.3f,\n    \"bgm\": %.3f,\n    \"se\": %.3f\n}\n",
			masterVolume_, bgmVolume_, seVolume_);
		out << text;
		return static_cast<bool>(out);
	}

	void Audio::SetMasterVolume(float volume) {
		masterVolume_ = (std::max)(0.0f, volume);
		if (masterVoice_) masterVoice_->SetVolume(masterVolume_);
	}

	// フェードを進め、音量を入れ、鳴り終わった音・止め終わった音を片付ける
	void Audio::UpdateSounds() {
		LARGE_INTEGER now{}, frequency{};
		QueryPerformanceCounter(&now);
		QueryPerformanceFrequency(&frequency);
		float dt = 0.0f;
		if (lastTick_ != 0 && frequency.QuadPart > 0) {
			dt = static_cast<float>(static_cast<double>(now.QuadPart - lastTick_) / static_cast<double>(frequency.QuadPart));
			dt = (std::clamp)(dt, 0.0f, 0.25f);     // 止まっていた後に、フェードが一気に進まないように
		}
		lastTick_ = now.QuadPart;

		for (auto& [name, value] : tagVolumes_) value.Tick(dt);
		const bool gamePaused = IsGamePaused() || IsEditorPaused();

		for (auto it = sounds_.begin(); it != sounds_.end();) {
			Sound& sound = *it;
			if (!sound.voice) { it = sounds_.erase(it); continue; }

			// 止まっている間 (一時停止・ゲームのポーズ) はフェードも進めない
			const bool paused = sound.userPaused || (gamePaused && !sound.ignorePause);
			if (paused && sound.running) { sound.voice->Stop(); sound.running = false; }
			if (!paused && !sound.running) { sound.voice->Start(); sound.running = true; }
			if (!paused) { sound.volume.Tick(dt); sound.gain.Tick(dt); }

			// 鳴り終わった (ループでない音) / フェードアウトし終わった
			XAUDIO2_VOICE_STATE state{};
			sound.voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
			const bool finished = state.BuffersQueued == 0;
			const bool faded = sound.stopping && (sound.gain.Done() || sound.gain.value <= 0.0f);
			if (finished || faded) {
				DestroySound(sound);
				it = sounds_.erase(it);
				continue;
			}

			auto tagIt = tagVolumes_.find(sound.tag);
			const float tagVolume = tagIt != tagVolumes_.end() ? tagIt->second.value : 1.0f;
			const float category = sound.loop ? bgmVolume_ : seVolume_;
			sound.voice->SetVolume(sound.volume.value * sound.gain.value * tagVolume * category);
			++it;
		}
	}

}
