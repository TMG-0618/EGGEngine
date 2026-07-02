#include "ImGuiManager.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "externals/imgui/imgui.h"
#include "externals/imgui/imgui_impl_dx12.h"
#include "externals/imgui/imgui_impl_win32.h"
#include <cassert>

namespace EGGEngine {

    void ImGuiManager::Initialize()
    {
        auto* dxc = DirectXCommon::GetInstance();
        auto  device = dxc->GetDevice();

        // --- ImGui 専用 SRV ヒープ作成 ---
        D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
        heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        heapDesc.NumDescriptors = 128;
        heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        HRESULT hr = device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&srvHeap_));
        assert(SUCCEEDED(hr));

        // --- ImGui 本体の初期化 ---
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();

        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;

        ImGui::StyleColorsDark();

        ImGuiStyle& style = ImGui::GetStyle();
        if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
            style.WindowRounding = 0.0f;
            style.Colors[ImGuiCol_WindowBg].w = 1.0f;
        }

        // Win32 バックエンド（HWNDをDirectXCommon経由で取得）
        ImGui_ImplWin32_Init(dxc->GetHwnd());

        // DX12 バックエンド
        ImGui_ImplDX12_InitInfo initInfo{};
        initInfo.Device = device.Get();
        initInfo.CommandQueue = dxc->GetCommandQueue().Get();
        initInfo.NumFramesInFlight = 2;
        initInfo.RTVFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
        initInfo.DSVFormat = DXGI_FORMAT_UNKNOWN;
        initInfo.SrvDescriptorHeap = srvHeap_.Get();
        initInfo.LegacySingleSrvCpuDescriptor =
            srvHeap_->GetCPUDescriptorHandleForHeapStart();
        initInfo.LegacySingleSrvGpuDescriptor =
            srvHeap_->GetGPUDescriptorHandleForHeapStart();
        ImGui_ImplDX12_Init(&initInfo);

        io.Fonts->Build();

        // スロット0はフォント用（ImGui内部が使用）
        // スロット1をRenderTexture用として確保
        srvDescriptorSize_ = device->GetDescriptorHandleIncrementSize(
            D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        renderTextureCpuHandle_ = srvHeap_->GetCPUDescriptorHandleForHeapStart();
        renderTextureCpuHandle_.ptr += srvDescriptorSize_ * 1;
        renderTextureGpuHandle_ = srvHeap_->GetGPUDescriptorHandleForHeapStart();
        renderTextureGpuHandle_.ptr += srvDescriptorSize_ * 1;
    }

    void ImGuiManager::NewFrame()
    {
        ImGui_ImplDX12_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
    }

    void ImGuiManager::BeginDockspace()
    {
        // フルスクリーンの透明ウィンドウを作り、その上に DockSpace を展開する
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::SetNextWindowViewport(viewport->ID);

        ImGuiWindowFlags hostFlags =
            ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoBringToFrontOnFocus |
            ImGuiWindowFlags_NoNavFocus |
            ImGuiWindowFlags_NoBackground;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("##DockspaceHost", &dockspaceOpen_, hostFlags);
        ImGui::PopStyleVar(3);

        ImGuiID dockspaceID = ImGui::GetID("MainDockspace");
        ImGui::DockSpace(dockspaceID, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_PassthruCentralNode);
    }

    void ImGuiManager::EndDockspace()
    {
        ImGui::End();
    }

    void ImGuiManager::BeginGameView()
    {
        // パディングなしでゲーム画面をぴったり表示する
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("Game View");
        ImGui::PopStyleVar();
    }

    void ImGuiManager::EndGameView(const RenderTexture& renderTexture)
    {
        // ウィンドウ内の利用可能サイズを取得してアスペクト比を保ちながら表示
        ImVec2 available = ImGui::GetContentRegionAvail();

        const float texW = static_cast<float>(renderTexture.GetWidth());
        const float texH = static_cast<float>(renderTexture.GetHeight());
        const float aspect = texW / texH;

        float dispW = available.x;
        float dispH = dispW / aspect;
        if (dispH > available.y) {
            dispH = available.y;
            dispW = dispH * aspect;
        }

        // 中央寄せ
        float offsetX = (available.x - dispW) * 0.5f;
        float offsetY = (available.y - dispH) * 0.5f;
        ImGui::SetCursorPos(ImVec2(
            ImGui::GetCursorPosX() + offsetX,
            ImGui::GetCursorPosY() + offsetY));

        // RenderTexture の SRV GPU ハンドルを ImTextureID として渡す
        ImTextureID texID = static_cast<ImTextureID>(
            renderTexture.GetSRVHandle().ptr);
        ImGui::Image(texID, ImVec2(dispW, dispH));

        ImGui::End();
    }

    void ImGuiManager::Render()
    {
        ImGui::Render();

        auto* dxc = DirectXCommon::GetInstance();
        auto  cmd = dxc->GetCommandList();

        // ImGui 専用 SRV ヒープをセット（通常の SRV ヒープとは別）
        ID3D12DescriptorHeap* heaps[] = { srvHeap_.Get() };
        cmd->SetDescriptorHeaps(1, heaps);

        ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), cmd.Get());

        // マルチビューポート対応
        ImGuiIO& io = ImGui::GetIO();
        if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
            ImGui::UpdatePlatformWindows();
            ImGui::RenderPlatformWindowsDefault(nullptr, cmd.Get());
        }

        // 通常の SRV ヒープに戻す（以降の描画コマンドのため）
        ID3D12DescriptorHeap* normalHeaps[] = { dxc->GetSRVHeap().Get()};
        cmd->SetDescriptorHeaps(1, normalHeaps);
    }

    void ImGuiManager::Finalize()
    {
        ImGui_ImplDX12_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        srvHeap_.Reset();
    }

} // namespace EGGEngine