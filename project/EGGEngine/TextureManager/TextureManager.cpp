#include "TextureManager.h"
#include "DirectXTex.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/SceneManager/EngineScreens.h"
#include "EGGEngine/Core/ProjectPaths.h"
#include <cassert>

namespace EGGEngine {

	// ============================================================
	// 静的ヘルパー
	// ============================================================
	uint32_t TextureManager::Load(const std::string& filePath) {
		const uint32_t handle = GetInstance()->LoadInternal(ProjectPaths::MapLegacyPath(filePath));     // 前の版のエンジンの物のパスも読める
		EngineScreens::Tick(filePath.c_str());     // 起動画面 / ローディング画面の読み込み中なら、画面を描き直す
		return handle;
	}

	uint32_t TextureManager::LoadLinear(const std::string& filePath) {
		const uint32_t handle = GetInstance()->LoadInternal(ProjectPaths::MapLegacyPath(filePath), false);
		EngineScreens::Tick(filePath.c_str());
		return handle;
	}

	bool TextureManager::Unload(uint32_t handle) {
		return GetInstance()->UnloadInternal(handle);
	}

	bool TextureManager::UnloadFile(const std::string& filePath) {
		if (filePath.empty()) return false;
		TextureManager* self = GetInstance();
		const std::string path = ProjectPaths::MapLegacyPath(filePath);
		bool released = false;
		for (uint32_t i = 0; i < kNumDescriptors; ++i) {
			const Texture& tex = self->textures_[i];
			if (tex.inUse && (tex.filePath == path || tex.filePath == path + "|linear")) released |= self->UnloadInternal(i);
		}
		return released;
	}

	// ============================================================
	// CreateFromImage ― メモリ上の画像から作る(LoadInternal のファイル読み込みが無い版)
	// ============================================================
	uint32_t TextureManager::CreateFromImage(const DirectX::ScratchImage& image, const std::string& name) {
		TextureManager* self = GetInstance();

		uint32_t slot = UINT(kNumDescriptors);
		for (uint32_t i = 0; i < kNumDescriptors; ++i) {
			if (!self->textures_[i].inUse) { slot = i; break; }
		}
		assert(slot < kNumDescriptors && "TextureManager: スロットが満杯です");
		if (slot >= kNumDescriptors) {
			// Release ビルドでは assert が消えるので、満杯のまま書き込んで落ちないように (一番最初のテクスチャで代用する)
			OutputDebugStringA("[TextureManager] texture slots are full\n");
			return 0;
		}

		auto* dx = DirectXCommon::GetInstance();
		const DirectX::TexMetadata& meta = image.GetMetadata();
		Microsoft::WRL::ComPtr<ID3D12Resource> resource = dx->CreateTextureResource(meta);
		auto intermediate = dx->UploadTextureData(resource, image);
		D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle = dx->CreateTextureSRV(resource, meta);
		dx->ExecuteCommandsImmediately();

		Texture& tex = self->textures_[slot];
		tex.resource = resource;
		tex.gpuHandle = gpuHandle;
		tex.filePath = name;
		tex.inUse = true;
		return slot;
	}

	// ============================================================
	// Release ― テクスチャと SRV スロットの両方を返す
	// ============================================================
	bool TextureManager::Release(uint32_t handle) {
		TextureManager* self = GetInstance();
		if (handle >= kNumDescriptors) return false;
		if (!self->textures_[handle].inUse) return false;
		// SRV の番号もリソースも、このフレームの GPU の処理が終わってから返す(記録済みの描画がまだ使っているかもしれない)
		DirectXCommon* dx = DirectXCommon::GetInstance();
		dx->FreeTextureSRV(self->textures_[handle].gpuHandle);
		dx->ReleaseResourceLater(self->textures_[handle].resource);
		self->textures_[handle] = Texture{};
		return true;
	}

	// ============================================================
	// ResetAll
	// ============================================================
	void TextureManager::ResetAll() {
		for (auto& tex : textures_) {
			tex = Texture{};
		}
	}

	// ============================================================
	// GetResourceDesc
	// ============================================================
	D3D12_RESOURCE_DESC TextureManager::GetResourceDesc(uint32_t handle) const {
		assert(handle < kNumDescriptors);
		assert(textures_[handle].inUse);
		return textures_[handle].resource->GetDesc();
	}

	// ============================================================
	// GetGPUSRVHandle
	// ============================================================
	D3D12_GPU_DESCRIPTOR_HANDLE TextureManager::GetGPUSRVHandle(uint32_t handle) const {
		assert(handle < kNumDescriptors);
		assert(textures_[handle].inUse);
		return textures_[handle].gpuHandle;
	}

	// ============================================================
	// LoadInternal
	// ============================================================
	uint32_t TextureManager::LoadInternal(const std::string& filePath, bool srgb) {
		// --- 既に読み込み済みなら再利用 (リニアで読んだものは別扱い) ---
		const std::string key = srgb ? filePath : filePath + "|linear";
		for (uint32_t i = 0; i < kNumDescriptors; ++i) {
			if (textures_[i].inUse && textures_[i].filePath == key) {
				return i;
			}
		}

		// --- 空きスロットを探す ---
		uint32_t slot = UINT(kNumDescriptors);
		for (uint32_t i = 0; i < kNumDescriptors; ++i) {
			if (!textures_[i].inUse) { slot = i; break; }
		}
		assert(slot < kNumDescriptors && "TextureManager: スロットが満杯です");
		if (slot >= kNumDescriptors) {
			// Release ビルドでは assert が消えるので、満杯のまま書き込んで落ちないように (一番最初のテクスチャで代用する)
			OutputDebugStringA("[TextureManager] texture slots are full\n");
			return 0;
		}

		auto* dx = DirectXCommon::GetInstance();

		// テクスチャ読み込み & GPU リソース生成
		DirectX::ScratchImage mipImages = dx->LoadTexture(filePath, srgb);
		const DirectX::TexMetadata& meta = mipImages.GetMetadata();
		Microsoft::WRL::ComPtr<ID3D12Resource> resource = dx->CreateTextureResource(meta);

		// アップロード (中間リソースはスコープ内で生存させ、即時実行後に自動解放)
		auto intermediate = dx->UploadTextureData(resource, mipImages);

		// DirectXCommon の srvDescriptorHeap_ に SRV を登録し GPU ハンドルを受け取る
		// CreateTextureSRV() が内部で srvIndexNext_++ を行うため、
		// DirectXCommon / TextureManager / ImGui でヒープスロットが競合しない
		D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle = dx->CreateTextureSRV(resource, meta);

		// コピーコマンドをGPUに即時送信して完了を待つ
		dx->ExecuteCommandsImmediately();
		// intermediate はここで破棄 (GPU完了済みなので安全)

		// スロットに登録
		Texture& tex = textures_[slot];
		tex.resource = resource;
		tex.gpuHandle = gpuHandle;
		tex.filePath = key;
		tex.inUse = true;

		return slot;
	}

	// ============================================================
	// UnloadInternal
	// ============================================================
	bool TextureManager::UnloadInternal(uint32_t handle) {
		// スロットだけ空けて SRV を返さないと、DirectXCommon の SRV ヒープが減っていくので、Release と同じく両方返す
		return Release(handle);
	}

	// TextureManager.cpp に追加
	ID3D12Resource* TextureManager::GetResource(uint32_t handle) const {
		assert(handle < kNumDescriptors);
		assert(textures_[handle].inUse);
		return textures_[handle].resource.Get();
	}

} // namespace EGGEngine