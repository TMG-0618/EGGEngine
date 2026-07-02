#pragma once
#include "EGGEngine/RenderTexture/RenderTexture.h"
#include <d3d12.h>
#include <wrl.h>

struct ImVec2;

namespace EGGEngine {

    /// <summary>
    /// ImGui の初期化・フレーム管理・DockSpace・ゲームビューウィンドウを担うクラス。
    ///
    /// 使い方:
    ///   // 初期化 (DirectXCommon::Initialize() の後に呼ぶ)
    ///   imguiManager_.Initialize();
    ///
    ///   // 毎フレーム
    ///   imguiManager_.NewFrame();
    ///   imguiManager_.BeginDockspace();
    ///   imguiManager_.BeginGameView();
    ///   /* renderTexture.BeginRender() → シーン描画 → renderTexture.EndRender() */
    ///   imguiManager_.EndGameView(renderTexture);
    ///   /* 他の ImGui ウィンドウ */
    ///   imguiManager_.EndDockspace();
    ///   imguiManager_.Render();
    ///
    ///   // 終了 (DirectXCommon::Finalize() の前に呼ぶ)
    ///   imguiManager_.Finalize();
    /// </summary>
    class ImGuiManager {
    public:
        ImGuiManager() = default;
        ~ImGuiManager() = default;

        /// <summary>ImGui を初期化する。DirectXCommon::Initialize() の後に呼ぶ。</summary>
        void Initialize();

        /// <summary>ImGui の新フレームを開始する。毎フレーム最初に呼ぶ。</summary>
        void NewFrame();

        /// <summary>全体の DockSpace を開始する。NewFrame() の後に呼ぶ。</summary>
        void BeginDockspace();

        /// <summary>DockSpace を終了する。全ウィンドウの後に呼ぶ。</summary>
        void EndDockspace();

        /// <summary>
        /// ゲームビューウィンドウを開始する。
        /// この関数の直後に renderTexture.BeginRender() → シーン描画 → renderTexture.EndRender() を呼ぶ。
        /// </summary>
        void BeginGameView();

        /// <summary>
        /// ゲームビューウィンドウにテクスチャを表示して終了する。
        /// RenderTexture::EndRender() の直後に呼ぶ。
        /// </summary>
        void EndGameView(const RenderTexture& renderTexture);

        /// <summary>ImGui の描画コマンドをコマンドリストに積む。毎フレーム最後に呼ぶ。</summary>
        void Render();

        /// <summary>ImGui を終了する。DirectXCommon::Finalize() の前に呼ぶ。</summary>
        void Finalize();

    private:
        Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> srvHeap_;
        bool dockspaceOpen_ = true;

        // RenderTexture 用 SRV（ImGui専用ヒープのスロット1に固定）
        D3D12_CPU_DESCRIPTOR_HANDLE renderTextureCpuHandle_ = {};
        D3D12_GPU_DESCRIPTOR_HANDLE renderTextureGpuHandle_ = {};
        uint32_t srvDescriptorSize_ = 0;
    };

} // namespace EGGEngine