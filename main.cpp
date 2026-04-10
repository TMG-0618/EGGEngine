#include "TMGEngine.h"
#include "Model.h"
#include "Logger.h"
#include"Transform.h"

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    // --- 1. エンジンの初期化 ---
    TMGEngine* engine = new TMGEngine();
    engine->Initialize();

    // --- 2. モデルの作成 (エンジンからデバイスをもらう) ---
    Model* model = new Model();
    model->Initialize(engine->GetDevice());

    // 描画設定（これらもいずれエンジンかカメラクラスへ）
    D3D12_VIEWPORT viewport{ 0.0f, 0.0f, (float)WinApp::kClientWidth, (float)WinApp::kClientHeight, 0.0f, 1.0f };
    D3D12_RECT scissorRect{ 0, 0, WinApp::kClientWidth, WinApp::kClientHeight };

    Logger::Log("Engine Ready.\n");

    // --- 3. メインループ ---
    while (engine->ProcessMessage()) {
        // 描画開始
        engine->BeginFrame();

        ID3D12GraphicsCommandList* commandList = engine->GetCommandList();
        GraphicsPipeline* pipeline = engine->GetPipeline();

        // 共通の設定
        commandList->RSSetViewports(1, &viewport);
        commandList->RSSetScissorRects(1, &scissorRect);
        commandList->SetGraphicsRootSignature(pipeline->GetRootSignature());
        commandList->SetPipelineState(pipeline->GetPipelineState());
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        commandList->SetGraphicsRootConstantBufferView(0, model->GetMaterialResource()->GetGPUVirtualAddress());
        commandList->SetGraphicsRootConstantBufferView(1, model->GetWvpResource()->GetGPUVirtualAddress());

        model->RotationY(0.03f);

        // モデルの描画
        model->Draw(commandList);

        // 描画終了（画面入れ替え）
        engine->EndFrame();
    }

    // --- 4. 終了処理 ---
    delete model;
    engine->Finalize();
    delete engine;

    return 0;
}