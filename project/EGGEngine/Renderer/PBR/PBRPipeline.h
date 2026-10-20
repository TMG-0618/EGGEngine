#pragma once
// ============================================================
// PBRPipeline : PBR とスカイボックスのルートシグネチャ / PSO
//   PBR のモデルの PSO (ブレンドモード別) は Model が、ここのルートシグネチャで作る
//   (ブレンドの設定を Model の既存の PSO と共通にするため)
// ============================================================
#include <d3d12.h>

namespace EGGEngine::PBRPipeline {

    /// <summary>PBR のモデル用 (並びは PBR::RootParameter)。初回に作る</summary>
    ID3D12RootSignature* GetRootSignature();

    /// <summary>スカイボックス用</summary>
    ID3D12RootSignature* GetSkyboxRootSignature();
    /// <summary>hdr = true : ポストプロセスの HDR の描画先に描くとき</summary>
    ID3D12PipelineState* GetSkyboxPipelineState(bool hdr = false);

    /// <summary>エンジンの終了時に呼ぶ</summary>
    void Finalize();

} // namespace EGGEngine::PBRPipeline
