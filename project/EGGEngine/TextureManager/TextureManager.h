#pragma once
#include <array>
#include <string>
#include <wrl.h>
#include <d3d12.h>

namespace DirectX {
	class ScratchImage;   // DirectXTex.h(大きい)は TextureManager.cpp でインクルードする
}

namespace EGGEngine {

	/// <summary>
	/// テクスチャマネージャ
	/// テクスチャの読み込み・管理・SRV生成を担当するシングルトンクラス。
	/// DirectXCommon の srvDescriptorHeap_ を共用するため、
	/// Initialize() の呼び出しは不要。Load() を呼ぶだけで使える。
	///
	/// 使い方:
	///   uint32_t handle = TextureManager::Load("resources/myTex.png");
	///
	///   // 描画時 (Model::Draw の uint32_t オーバーロードにそのまま渡せる)
	///   model.Draw(worldTransform, camera, handle);
	///
	///   // 不要になったら解放
	///   TextureManager::Unload(handle);
	/// </summary>
	class TextureManager {
	public:
		// 管理できるテクスチャの最大数
		// (SRV ヒープ自体は DescriptorManager::kSRVCount = 1024。PBR のマテリアルはマップを何枚も使うので多めに)
		static const size_t kNumDescriptors = 512;

		// -----------------------------------------------
		// シングルトン
		// -----------------------------------------------
		static TextureManager* GetInstance() {
			static TextureManager instance;
			return &instance;
		}
		TextureManager(const TextureManager&) = delete;
		TextureManager& operator=(const TextureManager&) = delete;

		// -----------------------------------------------
		// 静的ヘルパー (内部で GetInstance() を呼ぶ)
		// -----------------------------------------------

		/// <summary>
		/// テクスチャを読み込みハンドルを返す。
		/// 同じパスは再利用される。DirectXCommon::Initialize() の後ならいつでも呼べる。
		/// </summary>
		static uint32_t Load(const std::string& filePath);

		/// <summary>
		/// 色ではないデータの画像 (ノーマルマップ・メタリック / ラフネス・オクルージョン) を読む。
		/// sRGB として扱わない (値をそのまま使う)。同じファイルを Load と LoadLinear の両方で読んだら、別のテクスチャになる
		/// </summary>
		static uint32_t LoadLinear(const std::string& filePath);

		/// <summary>ハンドルで指定したテクスチャを解放する (SRV スロットも返す)。</summary>
		static bool Unload(uint32_t handle);

		/// <summary>
		/// Load / LoadLinear で読んだファイルのテクスチャを解放する (両方で読んでいれば両方)。
		/// 作り直すたびに名前が変わる画像 (ボクセルの色の画像など) を、使わなくなったときに返す用。解放したら true
		/// </summary>
		static bool UnloadFile(const std::string& filePath);

		/// <summary>
		/// メモリ上の画像からテクスチャを作ってハンドルを返す(UI の文字など、実行時に作る画像用)。
		/// name は識別用の名前。ファイルパスと被らないものにすること(Load の再利用判定に使われるため)。
		/// Load と同じく、描画コマンドを積む前(Update 中)に呼ぶこと。
		/// </summary>
		static uint32_t CreateFromImage(const DirectX::ScratchImage& image, const std::string& name);

		/// <summary>
		/// テクスチャを解放し、SRV スロットも返却する。CreateFromImage で作ったテクスチャ用。
		/// (そのテクスチャを使った描画が GPU 上で終わってから呼ぶこと)
		/// </summary>
		static bool Release(uint32_t handle);

		// -----------------------------------------------
		// インスタンスメソッド
		// -----------------------------------------------

		/// <summary>全テクスチャを解放する。</summary>
		void ResetAll();

		/// <summary>指定ハンドルのリソースデスクリプタを返す。</summary>
		D3D12_RESOURCE_DESC GetResourceDesc(uint32_t handle) const;

		/// <summary>指定ハンドルの GPU SRV ハンドルを返す。</summary>
		D3D12_GPU_DESCRIPTOR_HANDLE GetGPUSRVHandle(uint32_t handle) const;
		ID3D12Resource* GetResource(uint32_t handle) const;

	private:
		TextureManager() = default;
		~TextureManager() = default;

		// -----------------------------------------------
		// 内部構造体
		// -----------------------------------------------
		struct Texture {
			Microsoft::WRL::ComPtr<ID3D12Resource> resource;
			D3D12_GPU_DESCRIPTOR_HANDLE            gpuHandle = {};
			std::string                            filePath;  // 重複ロード防止用
			bool                                   inUse = false;
		};

		// -----------------------------------------------
		// 内部実装
		// -----------------------------------------------
		uint32_t LoadInternal(const std::string& filePath, bool srgb = true);
		bool     UnloadInternal(uint32_t handle);

		// -----------------------------------------------
		// メンバ変数
		// -----------------------------------------------

		// テクスチャスロット配列 (インデックス = ハンドル)
		std::array<Texture, kNumDescriptors> textures_{};
	};

} // namespace EGGEngine