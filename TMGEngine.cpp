#include "TMGEngine.h"

void TMGEngine::Initialize() {
    winApp_ = new WinApp();
    winApp_->Initialize();

    dxCommon_ = new DirectXCommon();
    dxCommon_->Initialize(winApp_);

    pipeline_ = new GraphicsPipeline();
    pipeline_->Initialize(dxCommon_->GetDevice());

    Logger::Log("Engine Ready.\n");
}

void TMGEngine::Finalize() {
    delete pipeline_;
    delete dxCommon_;
    delete winApp_;
}

bool TMGEngine::ProcessMessage() {
    return winApp_->ProcessMessage();
}

void TMGEngine::BeginFrame() {
    dxCommon_->PreDraw();
}

void TMGEngine::EndFrame() {
    dxCommon_->PostDraw();
}