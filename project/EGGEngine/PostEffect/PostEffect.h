#pragma once
#include <wrl.h>
#include <d3d12.h>
#include <cstdint>

namespace EGGEngine {

	/// <summary>
	/// ポストエフェクト管理クラス。
	/// シーンをオフスクリーンに描画し、2パス(横→縦)のガウシアンブラーを
	/// かけながらバックバッファへ転写する。画面全体へのブラーON/OFFと
	/// 強度(sigma)だけを管理する。
	///
	/// 使い方:
	///   postEffect_.Initialize();
	///
	///   // 毎フレーム
	///   postEffect_.BeginScene();
	///   /* ... シーン描画 ... */
	///   postEffect_.EndScene();
	///
	///   if (blurOn) postEffect_.DrawBlur2Pass(sigma); // ブラーあり
	///   else        postEffect_.DrawNoBlur();          // ブラーなし
	/// </summary>
	class PostEffect
	{
	public:
		/// <summary>オフスクリーンリソース・PSO を初期化する</summary>
		void Initialize();

		/// <summary>描画先をオフスクリーン RT に切り替える</summary>
		void BeginScene();

		/// <summary>オフスクリーン RT のバリアを SRV 用に切り替える</summary>
		void EndScene();

		/// <summary>
		/// 2パス(横→縦)ガウシアンブラーをかけて targetRtv へ転写する。
		/// sigma が大きいほど強くぼける。
		/// </summary>
		/// <param name="sigma">ブラー強度</param>
		/// <param name="targetRtv">
		/// 最終的な描画先のRTV。Debugビルドでは生のバックバッファではなく、
		/// Renderer::GetSceneTexture().GetRTVHandle() を渡すこと
		/// (バックバッファに書いてもImGuiのGame Viewには映らないため)。
		/// </param>
		void DrawBlur2Pass(float sigma, D3D12_CPU_DESCRIPTOR_HANDLE targetRtv);

		/// <summary>ブラーなしで targetRtv へ転写する (DrawBlur2Pass(0.0f, targetRtv) と同じ)</summary>
		void DrawNoBlur(D3D12_CPU_DESCRIPTOR_HANDLE targetRtv);

		D3D12_CPU_DESCRIPTOR_HANDLE GetDSVHandle() const;

	private:
		void CreateOffscreenResource();
		void CreateBlur2PassPipeline();
		void CreatePingPongResource();

		// オフスクリーン テクスチャ (シーンの描画先)
		Microsoft::WRL::ComPtr<ID3D12Resource>      offscreenResource_;
		D3D12_CPU_DESCRIPTOR_HANDLE                 offscreenRtvHandle_ = {};
		D3D12_GPU_DESCRIPTOR_HANDLE                 offscreenSrvHandle_ = {};

		// 2pass Blur 用 PSO (横ブラー: offscreen→pingPong, 縦ブラー: pingPong→バックバッファ)
		Microsoft::WRL::ComPtr<ID3D12RootSignature> hBlurRootSignature_;
		Microsoft::WRL::ComPtr<ID3D12PipelineState> hBlurPipelineState_;
		Microsoft::WRL::ComPtr<ID3D12RootSignature> vBlurRootSignature_;
		Microsoft::WRL::ComPtr<ID3D12PipelineState> vBlurPipelineState_;

		// pingPong テクスチャ (横ブラーの出力先)
		Microsoft::WRL::ComPtr<ID3D12Resource>      pingPongResource_;
		D3D12_CPU_DESCRIPTOR_HANDLE                 pingPongRtvHandle_ = {};
		D3D12_GPU_DESCRIPTOR_HANDLE                 pingPongSrvHandle_ = {};

		// Blur パラメータ定数バッファ (HBlur.PS.hlsl / VBlur.PS.hlsl の cbuffer と対応)
		struct BlurParam
		{
			float  sigma;
			float  texelW;
			float  texelH;
			float  padding;
		};

		Microsoft::WRL::ComPtr<ID3D12Resource> hBlurParamResource_;
		BlurParam* hBlurParamData_ = nullptr;
		Microsoft::WRL::ComPtr<ID3D12Resource> vBlurParamResource_;
		BlurParam* vBlurParamData_ = nullptr;

		int32_t width_ = 0;
		int32_t height_ = 0;
	};

}