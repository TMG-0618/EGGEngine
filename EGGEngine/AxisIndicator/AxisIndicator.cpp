#include "AxisIndicator.h"

namespace EGGEngine {

    void AxisIndicator::Initialize() {
        dxc_ = DirectXCommon::GetInstance();
        model_.reset(Model::CreateFromOBJ("axis.obj"));
        worldTransform_.Initialize();
        camera_.Initialize();
    }

    void AxisIndicator::Update() {
        if (!isVisible_ || !targetCamera_) return;

        // targetCameraの回転だけコピー（位置は固定、カメラから一定距離）
        camera_.rotate = targetCamera_->rotate;
        camera_.translate = { 0.0f, 0.0f, -2.0f };
        camera_.UpdateMatrix();

        worldTransform_.TransferMatrix();
    }

    void AxisIndicator::Draw() {
        if (!isVisible_ || !model_) return;

        auto* cmd = dxc_->GetCommandList().Get();

        // 画面左下に小さいビューポートを設定
        D3D12_VIEWPORT vp{};
        vp.TopLeftX = 0.0f;
        vp.TopLeftY = 720.0f - 128.0f;   // 画面下から128px
        vp.Width = 128.0f;
        vp.Height = 128.0f;
        vp.MinDepth = 0.0f;
        vp.MaxDepth = 1.0f;
        cmd->RSSetViewports(1, &vp);

        D3D12_RECT scissor{};
        scissor.left = 0;
        scissor.top = LONG(720 - 128);
        scissor.right = 128;
        scissor.bottom = 720;
        cmd->RSSetScissorRects(1, &scissor);

        model_->Draw(worldTransform_, camera_);

        // ビューポートをフル解像度に戻す
        D3D12_VIEWPORT fullVp{};
        fullVp.Width = static_cast<float>(dxc_->GetBackBufferWidth());
        fullVp.Height = static_cast<float>(dxc_->GetBackBufferHeight());
        fullVp.MaxDepth = 1.0f;
        cmd->RSSetViewports(1, &fullVp);

        D3D12_RECT fullScissor{};
        fullScissor.right = dxc_->GetBackBufferWidth();
        fullScissor.bottom = dxc_->GetBackBufferHeight();
        cmd->RSSetScissorRects(1, &fullScissor);
    }

} // namespace EGGEngine