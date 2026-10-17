#pragma once
// ============================================================
// ImGuiManager : ImGui の初期化・フレーム・描画
//
//   ■SRV の共有
//     ImGui 専用の SRV ヒープは持たない。エンジンのテクスチャ管理と同じ SRV ヒープ
//     (DirectXCommon の SRVManager が空き番号を管理) を ImGui も使う。
//       ・ImGui のフォントの SRV  : ImGui_ImplDX12 から呼ばれる AllocSrv / FreeSrv で、SRVManager から番号をもらう / 返す
//       ・RegisterTexture         : エンジンのテクスチャ (Game View の画面など) を ImGui に出すための SRV も、
//                                   同じ SRVManager から番号をもらう。戻り値の ImTextureID は GPU ハンドル
//       ・描画                    : ヒープを切り替えずに、エンジン共通の SRV ヒープのまま ImGui を描く
// ============================================================
#include <d3d12.h>
#include <wrl.h>
#include <unordered_map>
#ifdef EGG_EDITOR
#include "externals/imgui/imgui.h"
#endif

struct ImGui_ImplDX12_InitInfo;
namespace EGGEngine {

    // RegisterTexture で作った SRV (共通の SRV ヒープの何番か)
    struct RegisteredTexture
    {
        uint32_t index = 0;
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
        void Render();
        void Finalize();

#ifdef EGG_EDITOR
        // エンジンのリソースを ImGui::Image で出せるようにする (SRV は共通の SRV ヒープに作る)
        ImTextureID RegisterTexture(
            ID3D12Resource* resource,
            const D3D12_SHADER_RESOURCE_VIEW_DESC& srvDesc);
        // RegisterTexture で作った SRV を返す (番号は SRVManager に戻り、テクスチャ管理でも再利用される)
        void UnregisterTexture(ImTextureID texture);
#endif


    private:
        // ImGui_ImplDX12 に渡す、SRV の番号をもらう / 返す関数 (中身は SRVManager)
        static void AllocSrv(ImGui_ImplDX12_InitInfo* info,
            D3D12_CPU_DESCRIPTOR_HANDLE* out_cpu,
            D3D12_GPU_DESCRIPTOR_HANDLE* out_gpu);
        static void FreeSrv(ImGui_ImplDX12_InitInfo* info,
            D3D12_CPU_DESCRIPTOR_HANDLE cpu,
            D3D12_GPU_DESCRIPTOR_HANDLE gpu);

#ifdef EGG_EDITOR
        bool dockspaceOpen_ = true;
        std::unordered_map<ImTextureID, RegisteredTexture> textures_;
#endif
    };

} // namespace EGGEngine
