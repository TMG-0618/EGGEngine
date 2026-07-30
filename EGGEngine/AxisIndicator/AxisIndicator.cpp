#include "AxisIndicator.h"

namespace EGGEngine {

    void AxisIndicator::Initialize() {
        dxc_ = DirectXCommon::GetInstance();
        model_.reset(Model::CreateFromOBJ("originalAxis.obj"));
        worldTransform_.Initialize();
        worldTransform_.translate_ = { 0.9f, -0.9f, -0.9f }; // モデルの中心を原点に近づける
        worldTransform_.TransferMatrix();
        camera_.Initialize();
    }

    void AxisIndicator::Update() {
        if (!isVisible_ || !targetCamera_) return;

        // targetCameraのビュー行列から回転成分だけを抜き出す
        Matrix4x4 camWorld = Matrix4x4::Inverse(targetCamera_->viewMatrix);

        camWorld.m[3][0] = 0.0f;
        camWorld.m[3][1] = 0.0f;
        camWorld.m[3][2] = 0.0f;

        Matrix4x4 fixedTranslate = Matrix4x4::MakeTranslateMatrix({ 0.0f, 0.0f, -30.0f });
        Matrix4x4 axisCameraWorld = Matrix4x4::Multiply(fixedTranslate, camWorld);

        camera_.viewMatrix = Matrix4x4::Inverse(axisCameraWorld);
        camera_.projectionMatrix = Matrix4x4::MakePerspectiveFovMatrix(
            camera_.fovY, camera_.aspectRatio, camera_.nearZ, camera_.farZ);
        camera_.TransferMatrix(); // GPU側バッファへ反映

        light_.Initialize();
    }

    void AxisIndicator::Draw() {
        if (!isVisible_ || !model_) return;

        auto* cmd = dxc_->GetCommandList().Get();

        // 深度バッファをクリアして軸を最前面に描画する
        D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = dxc_->GetDSVHandle();
        cmd->ClearDepthStencilView(dsvHandle, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

        const float vpWidth = 128.0f;
        const float vpHeight = 128.0f;
        const float screenW = static_cast<float>(dxc_->GetBackBufferWidth());

        D3D12_VIEWPORT vp{};
        vp.TopLeftX = screenW - vpWidth;
        vp.TopLeftY = 0.0f;
        vp.Width = vpWidth;
        vp.Height = vpHeight;
        vp.MinDepth = 0.0f;
        vp.MaxDepth = 1.0f;
        cmd->RSSetViewports(1, &vp);

        D3D12_RECT scissor{};
        scissor.left = LONG(screenW - vpWidth);
        scissor.top = 0;
        scissor.right = LONG(screenW);
        scissor.bottom = LONG(vpHeight);
        cmd->RSSetScissorRects(1, &scissor);

        model_->Draw(worldTransform_, camera_, light_);

        // フル解像度に戻す
        D3D12_VIEWPORT fullVp{};
        fullVp.Width = screenW;
        fullVp.Height = static_cast<float>(dxc_->GetBackBufferHeight());
        fullVp.MaxDepth = 1.0f;
        cmd->RSSetViewports(1, &fullVp);

        D3D12_RECT fullScissor{};
        fullScissor.right = LONG(screenW);
        fullScissor.bottom = LONG(dxc_->GetBackBufferHeight());
        cmd->RSSetScissorRects(1, &fullScissor);
    }

} // namespace EGGEngine