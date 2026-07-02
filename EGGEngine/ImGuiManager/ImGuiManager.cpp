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
        auto  cmd = dxc->GetCommandList();

        // --- ImGui 専用 SRV ヒープ作成 ---
        D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
        heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        heapDesc.NumDescriptors = 128;
        heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        HRESULT hr = device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&srvHeap_));
        assert(SUCCEEDED(hr));

        srvDescriptorSize_ = device->GetDescriptorHandleIncrementSize(
            D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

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

        // フォントをビルド
        io.Fonts->Build();

        // ImGui のフォント画像をテクスチャとして登録
        hr = ImGui_ImplDX12_CreateDeviceObjects();
        assert(SUCCEEDED(hr));

        renderTextureCpuHandle_ = srvHeap_->GetCPUDescriptorHandleForHeapStart();
        renderTextureCpuHandle_.ptr += srvDescriptorSize_ * 1; // スロット1

        renderTextureGpuHandle_ = srvHeap_->GetGPUDescriptorHandleForHeapStart();
        renderTextureGpuHandle_.ptr += srvDescriptorSize_ * 1; // スロット1
    }

    void ImGuiManager::BeginImGui()
    {
        // ImGui フレーム開始
        // 注意：呼び出し前に、コマンドリストが記録可能な状態である必要があります。
        // - DirectXCommon::PostDraw() がまだ呼ばれていない場合：前フレームの PostDraw で既にリセット済み
        // - または、初フレーム：Initialize から開始
        // 
        // メインループ必須順序：
        // 1. imguiManager_.BeginImGui()
        // 2. ... 描画 ...
        // 3. imguiManager_.EndImGui()
        // 4. DirectXCommon::PostDraw()

        ImGui_ImplDX12_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
    }

    void ImGuiManager::EndImGui()
    {
        ImGui::Render();

        auto* dxc = DirectXCommon::GetInstance();
        auto  cmd = dxc->GetCommandList();

        // ===== RenderTexture のバリア解除後にメイン RTV を設定 =====
        UINT backBufferIndex = dxc->GetSwapChain()->GetCurrentBackBufferIndex();

        // バリア：スワップチェーン Present → RenderTarget（PostDraw で戻される予定だが、)
        // ここで一度 RenderTarget 状態にする
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        barrier.Transition.pResource = dxc->GetSwapChainResource(backBufferIndex).Get();
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        cmd->ResourceBarrier(1, &barrier);

        // RTV と DSV をセット
        D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = dxc->GetRTVHandle(backBufferIndex);
        D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = dxc->GetDSVHandle();
        cmd->OMSetRenderTargets(1, &rtvHandle, false, &dsvHandle);

        // ビューポートをセット
        D3D12_VIEWPORT viewport{};
        viewport.Width = static_cast<float>(dxc->GetBackBufferWidth());
        viewport.Height = static_cast<float>(dxc->GetBackBufferHeight());
        viewport.MaxDepth = 1.0f;
        cmd->RSSetViewports(1, &viewport);

        D3D12_RECT scissorRect{};
        scissorRect.right = dxc->GetBackBufferWidth();
        scissorRect.bottom = dxc->GetBackBufferHeight();
        cmd->RSSetScissorRects(1, &scissorRect);

        // ===== ImGui 描画実行 =====
        // ImGui 専用 SRV ヒープをセット
        ID3D12DescriptorHeap* heaps[] = { srvHeap_.Get() };
        cmd->SetDescriptorHeaps(1, heaps);

        ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), cmd.Get());

        // マルチビューポート対応
        ImGuiIO& io = ImGui::GetIO();
        if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
            ImGui::UpdatePlatformWindows();
            ImGui::RenderPlatformWindowsDefault(nullptr, cmd.Get());
        }

        // 通常の SRV ヒープに戻す
        auto normalSrvHeap = dxc->GetSRVHeap();
        ID3D12DescriptorHeap* normalHeaps[] = { normalSrvHeap.Get() };
        cmd->SetDescriptorHeaps(1, normalHeaps);

        // PostDraw() でバリア処理されるので、ここでは何もしない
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
        // RenderTexture のリソースに対して ImGui専用ヒープ上でSRVを作成
        auto device = DirectXCommon::GetInstance()->GetDevice();
        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
        srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srvDesc.Texture2D.MipLevels = 1;
        device->CreateShaderResourceView(
            renderTexture.GetResource(), &srvDesc, renderTextureCpuHandle_);

        // 以降はrenderTextureGpuHandle_をImGui::Image()に渡す
        ImVec2 available = ImGui::GetContentRegionAvail();
        const float texW = static_cast<float>(renderTexture.GetWidth());
        const float texH = static_cast<float>(renderTexture.GetHeight());
        const float aspect = texW / texH;

        float dispW = available.x;
        float dispH = dispW / aspect;
        if (dispH > available.y) { dispH = available.y; dispW = dispH * aspect; }

        float offsetX = (available.x - dispW) * 0.5f;
        float offsetY = (available.y - dispH) * 0.5f;
        ImGui::SetCursorPos(ImVec2(
            ImGui::GetCursorPosX() + offsetX,
            ImGui::GetCursorPosY() + offsetY));

        ImTextureID texID = static_cast<ImTextureID>(renderTextureGpuHandle_.ptr);
        ImGui::Image(texID, ImVec2(dispW, dispH));

        ImGui::End();
    }

    void ImGuiManager::Render()
    {
        // 後方互換性のため保持（非推奨）
        // 代わりに BeginImGui() と EndImGui() を使用してください
        EndImGui();
    }

    void ImGuiManager::NewFrame()
    {
        // 後方互換性のため保持（非推奨）
        // 代わりに BeginImGui() を使用してください
        BeginImGui();
    }

    void ImGuiManager::Finalize()
    {
        ImGui_ImplDX12_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        srvHeap_.Reset();
    }

} // namespace EGGEngine