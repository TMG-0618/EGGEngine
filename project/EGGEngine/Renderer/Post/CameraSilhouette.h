#pragma once
// ============================================================
// CameraSilhouette : カメラの追う相手が物に隠れている所を、決めた色のシルエットで描く (CameraRig の silhouette)
//
//   1 回目 : 相手の見えている所に、ステンシルの印 (1) を付ける (色は書かない)
//   2 回目 : 相手の、シーンの奥行きより奥 (= 隠れている) で、印の無い所だけを色で描く
//            (相手自身の腕が体の後ろにある、のような所はシルエットにしない)
//   シーンを描き終わった後 (半透明の物の後・ポストエフェクトの前) に、シーンの描画先と奥行きのまま呼ぶ
// ============================================================
#include <functional>
#include <wrl.h>
#include <d3d12.h>

#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    class Camera;

    class CameraSilhouette {
    public:
        static CameraSilhouette& Get();

        // drawTarget(pipeline, rootSignature, viewProjection, pixelConstants) : 相手のモデルを Model::DrawSilhouette で描く
        using DrawTarget = std::function<void(ID3D12PipelineState*, ID3D12RootSignature*, D3D12_GPU_VIRTUAL_ADDRESS, D3D12_GPU_VIRTUAL_ADDRESS)>;
        void Render(const Camera& camera, const Vector4& color, const DrawTarget& drawTarget);

        // エンジンの終了時 (DirectXCommon::Finalize の前) に呼ぶ
        void Finalize();

    private:
        CameraSilhouette() = default;
        bool Create();

        Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> markPipeline_;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> drawPipeline_;
        Microsoft::WRL::ComPtr<ID3D12Resource> colorBuffer_;
        Vector4* colorMapped_ = nullptr;
        bool failed_ = false;
    };

} // namespace EGGEngine
