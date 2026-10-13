#pragma once
#include "EGGEngine/RenderTexture/RenderTexture.h"
#include <d3d12.h>
#include <wrl.h>
#include <vector>
#include <unordered_map>
#ifdef EGG_EDITOR
#include "externals/imgui/imgui.h"
#endif

struct ImGui_ImplDX12_InitInfo;
namespace EGGEngine {

    struct RegisteredTexture
    {
        uint32_t slot;

        D3D12_CPU_DESCRIPTOR_HANDLE cpu{};

        D3D12_GPU_DESCRIPTOR_HANDLE gpu{};
    };

    class ImGuiManager {
    public:

        static ImGuiManager* GetInstance() {
            static ImGuiManager instance;
            return &instance;
        }

        ImGuiManager() = default;
        ~ImGuiManager() = default;

        void Initialize();
        void NewFrame();
        void BeginDockspace();
        void EndDockspace();
        void BeginGameView();
        void EndGameView(const RenderTexture& renderTexture);
        void Render();
        void Finalize();

#ifdef EGG_EDITOR
        ImTextureID RegisterTexture(
            ID3D12Resource* resource,
            const D3D12_SHADER_RESOURCE_VIEW_DESC& srvDesc);
        void UnregisterTexture(ImTextureID texture);
#endif


    private:
        // SRV ヒープ（ImGui専用）
        Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> srvHeap_;
        uint32_t srvDescriptorSize_ = 0;
        static const uint32_t kMaxSrvCount = 64;

        // 空きスロット管理
        std::vector<uint32_t> freeSrvSlots_;

        // コールバック（ImGui_ImplDX12_InitInfo に渡す静的関数）
        static void AllocSrv(ImGui_ImplDX12_InitInfo* info,
            D3D12_CPU_DESCRIPTOR_HANDLE* out_cpu,
            D3D12_GPU_DESCRIPTOR_HANDLE* out_gpu);
        static void FreeSrv(ImGui_ImplDX12_InitInfo* info,
            D3D12_CPU_DESCRIPTOR_HANDLE cpu,
            D3D12_GPU_DESCRIPTOR_HANDLE gpu);

        bool dockspaceOpen_ = true;

#ifdef EGG_EDITOR
        std::unordered_map<ImTextureID, RegisteredTexture> textures_;
#endif
    };

} // namespace EGGEngine