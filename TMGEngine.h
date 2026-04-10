#pragma once
#include "WinApp.h"
#include "DirectXCommon.h"
#include "GraphicsPipeline.h"
#include "Logger.h"

class TMGEngine
{
public:
    // 全システムの初期化
    void Initialize();

    // 全システムの終了処理
    void Finalize();

    // --- メインループを助ける関数 ---

    // メッセージ処理（継続ならtrue）
    bool ProcessMessage();

    // 描画開始処理
    void BeginFrame();

    // 描画終了処理
    void EndFrame();

    // ゲッター（Modelの初期化などに必要）
    ID3D12Device* GetDevice() const { return dxCommon_->GetDevice(); }
    ID3D12GraphicsCommandList* GetCommandList() const { return dxCommon_->GetCommandList(); }

    GraphicsPipeline* GetPipeline() const { return pipeline_; }

    D3D12_VIEWPORT GetViewPort() { return viewport; }
    D3D12_RECT GetScissorRect() { return scissorRect; }
private:
    WinApp* winApp_ = nullptr;
    DirectXCommon* dxCommon_ = nullptr;
    GraphicsPipeline* pipeline_ = nullptr;

    D3D12_VIEWPORT viewport{ 0.0f, 0.0f, (float)WinApp::kClientWidth, (float)WinApp::kClientHeight, 0.0f, 1.0f };
    D3D12_RECT scissorRect{ 0, 0, WinApp::kClientWidth, WinApp::kClientHeight };

};

