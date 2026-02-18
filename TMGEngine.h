#pragma once
#include "WinApp.h"
#include "DirectXCommon.h"
#include "GraphicsPipeline.h"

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

private:
    WinApp* winApp_ = nullptr;
    DirectXCommon* dxCommon_ = nullptr;
    GraphicsPipeline* pipeline_ = nullptr;

};

