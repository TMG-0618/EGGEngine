#pragma once
#include <wrl.h>
#include <d3d12.h>
#include <cstdint>

namespace EGGEngine {

	/// <summary>
	/// ImGui の Image() に渡すオフスクリーンレンダーターゲット。
	///
	/// 使い方:
	///   // 初期化
	///   renderTexture_.Initialize(1280, 720);
	///
	///   // 毎フレーム
	///   renderTexture_.BeginRender();   // 描画先をこのテクスチャに切り替え
	///   /* ... シーン描画 ... */
	///   renderTexture_.EndRender();     // バリアをSRV用に戻す
	///
	///   // ImGui ウィンドウ内で
	///   ImGui::Image(renderTexture_.GetSRVHandle(), size);
	/// </summary>
	class RenderTexture {
	public:
		RenderTexture() = default;
		~RenderTexture();

		/// <summary>オフスクリーンリソースを初期化する</summary>
		/// <param name="width">テクスチャ幅（ピクセル）</param>
		/// <param name="height">テクスチャ高さ（ピクセル）</param>
		void Initialize(uint32_t width, uint32_t height);

		/// <summary>
		/// 描画先をこのテクスチャに切り替える。
		/// DirectXCommon::PreDraw() の直後に呼ぶ。
		/// </summary>
		void BeginRender();

		/// <summary>
		/// バリアを SRV 用に戻す。
		/// シーン描画終了後、ImGui描画の前に呼ぶ。
		/// </summary>
		void EndRender();

		/// <summary>
		/// 描画先をこのテクスチャに戻す (クリアやバリアはしない)。
		/// 途中で別の描画先 (影のシャドウマップなど) に描いた後、元に戻すのに使う
		/// </summary>
		void BindAsRenderTarget();

		void Present();

		/// <summary>ImGui::Image() に渡す GPU ハンドルを返す</summary>
		D3D12_GPU_DESCRIPTOR_HANDLE GetSRVHandle() const { return srvHandle_; }

		/// <summary>
		/// このテクスチャの RTV (CPU ハンドル) を返す。
		/// PostEffect 等、このテクスチャに直接描き込みたい処理から使う。
		/// BeginRender()～EndRender() の間 (RENDER_TARGET 状態の間) に使うこと。
		/// </summary>
		D3D12_CPU_DESCRIPTOR_HANDLE GetRTVHandle() const { return rtvHandle_; }

		uint32_t GetWidth()  const { return width_; }
		uint32_t GetHeight() const { return height_; }
		ID3D12Resource* GetResource() const { return resource_.Get(); }

		const D3D12_SHADER_RESOURCE_VIEW_DESC& GetSRVDesc() const;

		void Finalize();

		void Resize(uint32_t width, uint32_t height);
	private:
		void CreateResources();

		Microsoft::WRL::ComPtr<ID3D12Resource> resource_;

		D3D12_CPU_DESCRIPTOR_HANDLE            rtvHandle_ = {};
		D3D12_GPU_DESCRIPTOR_HANDLE            srvHandle_ = {};
		D3D12_SHADER_RESOURCE_VIEW_DESC        srvDesc_{};

		uint32_t width_ = 0;
		uint32_t height_ = 0;

		static constexpr DXGI_FORMAT kFormat = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		static constexpr float kClearColor[4] = { 0.1f, 0.25f, 0.5f, 1.0f };

		bool rtvAllocated_ = false;
	};

} // namespace EGGEngine