#pragma once
#include <wrl.h>
#include <d3d12.h>
#include <cstdint>

class DirectXCommon;

/// <summary>
/// ポストエフェクト管理クラス。
///
/// 使い方:
///   // 初期化
///   postEffect_.Initialize();
///
///   // 毎フレーム
///   postEffect_.BeginScene();   // オフスクリーンRTへ描画開始
///   /* ... シーン描画 ... */
///   postEffect_.EndScene();     // バリア切り替え
///   postEffect_.DrawBlur(sigma); // バックバッファへブラー掛けて転写
/// </summary>
class PostEffect
{
public:
    /// <summary>オフスクリーンリソース・PSO を初期化する</summary>
    void Initialize();

    /// <summary>
    /// 描画先をオフスクリーン RT に切り替える。
    /// DirectXCommon::BeginFrame() の直後に呼ぶ。
    /// </summary>
    void BeginScene();

    /// <summary>
    /// オフスクリーン RT のバリアを SRV 用に切り替える。
    /// シーン描画終了後、DrawBlur() の直前に呼ぶ。
    /// </summary>
    void EndScene();

    /// <summary>
    /// バックバッファへ Gaussian Blur を掛けながら転写する。
    /// EndScene() の後、DirectXCommon::EndFrame() の前に呼ぶ。
    /// </summary>
    /// <param name="sigma">ぼかし強度。0 = ぼかしなし。</param>
    void DrawBlur(float sigma);

    void DrawNoBlur();

    /// <summary>
    /// DSV ハンドルを取得する（PostEffect で深度バッファを共用するため）
    /// </summary>
    D3D12_CPU_DESCRIPTOR_HANDLE GetDSVHandle() const;

private:
    void CreateOffscreenResource();
    void CreateBlurPipeline();

    // オフスクリーン テクスチャ
    Microsoft::WRL::ComPtr<ID3D12Resource>      offscreenResource_;
    D3D12_CPU_DESCRIPTOR_HANDLE                 offscreenRtvHandle_ = {};
    D3D12_GPU_DESCRIPTOR_HANDLE                 offscreenSrvHandle_ = {};

    // Blur 用 PSO・ルートシグネチャ
    Microsoft::WRL::ComPtr<ID3D12RootSignature> blurRootSignature_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> blurPipelineState_;

    Microsoft::WRL::ComPtr<ID3D12RootSignature> noBlurRootSignature_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> noBlurPipelineState_;

    // Blur パラメータ定数バッファ
    struct BlurParam
    {
        float  sigma;
        float  texelW;
        float  texelH;
        float  padding;
    };
    Microsoft::WRL::ComPtr<ID3D12Resource> blurParamResource_;
    BlurParam* blurParamData_ = nullptr;

    // noBlur用定数バッファ（sigma固定0）
    Microsoft::WRL::ComPtr<ID3D12Resource> noBlurParamResource_;
    BlurParam* noBlurParamData_ = nullptr;

    int32_t width_ = 0;
    int32_t height_ = 0;

};

