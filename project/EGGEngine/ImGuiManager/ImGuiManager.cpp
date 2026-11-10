#include "ImGuiManager.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#ifdef EGG_EDITOR
#include "externals/imgui/imgui.h"
#include "externals/imgui/imgui_impl_dx12.h"
#include "externals/imgui/imgui_impl_win32.h"
#include"externals/ImGuizmo/ImGuizmo.h"
#include "EGGEngine/Editor/EditorPreferences.h"
#include "EGGEngine/Editor/EditorTheme.h"
#endif
#include <cassert>
#include <filesystem>
#include <string>

namespace EGGEngine {

#ifdef EGG_EDITOR
	namespace {
		// エディタの文字 (Editor Settings の Font)。Windows に入っているフォントを使う。
		//   Sharp   : Bahnschrift (角ばった英数字。ロゴの字に近い) + Meiryo UI (日本語)
		//   Clean   : Segoe UI (Windows の標準) + Meiryo UI
		//   Classic : MS ゴシック (前の見た目)
		// ファイルが無ければ、次の物 (Sharp → Clean → Classic) にする
		bool FontExists(const char* path) {
			std::error_code ec;
			return std::filesystem::exists(path, ec);
		}

		void LoadEditorFont(ImGuiIO& io, const std::string& choice) {
			constexpr const char* kBahnschrift = "C:/Windows/Fonts/bahnschrift.ttf";
			constexpr const char* kSegoe = "C:/Windows/Fonts/segoeui.ttf";
			constexpr const char* kMeiryo = "C:/Windows/Fonts/meiryo.ttc";       // 3 番目 (FontNo 2) が Meiryo UI
			constexpr const char* kGothic = "C:/Windows/Fonts/msgothic.ttc";

			const char* latin = nullptr;
			if (choice == EditorPreferences::kFontSharp && FontExists(kBahnschrift)) latin = kBahnschrift;
			else if (choice != EditorPreferences::kFontClassic && FontExists(kSegoe)) latin = kSegoe;

			if (latin && FontExists(kMeiryo)) {
				ImFontConfig base;
				base.PixelSnapH = true;            // 文字の幅をピクセルにそろえる (にじまない)
				io.Fonts->AddFontFromFileTTF(latin, 14.0f, &base);
				ImFontConfig japanese;
				japanese.MergeMode = true;         // 英数字のフォントに無い字 (日本語) を Meiryo UI から
				japanese.PixelSnapH = true;
				japanese.FontNo = 2;
				io.Fonts->AddFontFromFileTTF(kMeiryo, 13.0f, &japanese, io.Fonts->GetGlyphRangesJapanese());
				return;
			}
			io.Fonts->AddFontFromFileTTF(kGothic, 12.0f, nullptr, io.Fonts->GetGlyphRangesJapanese());
		}
	}
#endif

	// ImGui のフォントなどの SRV : エンジンのテクスチャ管理 (SRVManager) から番号をもらう
	void ImGuiManager::AllocSrv(ImGui_ImplDX12_InitInfo* /*info*/,
		D3D12_CPU_DESCRIPTOR_HANDLE* out_cpu,
		D3D12_GPU_DESCRIPTOR_HANDLE* out_gpu)
	{
		const SRVAllocation allocation = DirectXCommon::GetInstance()->GetSRVManager().Allocate();
		*out_cpu = allocation.cpuHandle;
		*out_gpu = allocation.gpuHandle;
	}

	// 番号を SRVManager に返す (テクスチャ管理でも再利用される)
	void ImGuiManager::FreeSrv(ImGui_ImplDX12_InitInfo* /*info*/,
		D3D12_CPU_DESCRIPTOR_HANDLE cpu,
		D3D12_GPU_DESCRIPTOR_HANDLE /*gpu*/)
	{
		SRVManager& srv = DirectXCommon::GetInstance()->GetSRVManager();
		srv.Free(srv.GetIndex(cpu));
	}

	void ImGuiManager::Initialize()
	{
#ifdef EGG_EDITOR
		auto* dxc = DirectXCommon::GetInstance();
		auto  device = dxc->GetDevice();

		IMGUI_CHECKVERSION();
		ImGui::CreateContext();
		ImGuiIO& io = ImGui::GetIO();
		io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

		// ウィンドウの配置 (imgui.ini) は各自の設定なので UserSettings/ に置く (git に上げない)。
		// 前の場所 (project 直下の imgui.ini) にあれば、最初の 1 回だけ引き継ぐ
		EditorPreferences::EnsureDirectory();
		EditorPreferences::MigrateFile("imgui.ini", "imgui.ini");
		static const std::string iniPath = EditorPreferences::Path("imgui.ini");
		io.IniFilename = iniPath.c_str();
		// io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;

		// 各自の設定 (UserSettings/EditorPreferences.json) : 文字とテーマ。Editor > Editor Settings で変えられる
		EditorPreferences::Get().Load();
		LoadEditorFont(io, EditorPreferences::Get().GetFont());
		io.ConfigWindowsMoveFromTitleBarOnly = true; 
		// エディタの色 : 各自が選んだテーマ。テーマの中身は EGGEngine/Editor/EditorTheme.cpp
		EditorTheme::ApplyPreferences();
		ImGuiStyle& style = ImGui::GetStyle();


		if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
			style.WindowRounding = 0.0f;
			style.Colors[ImGuiCol_WindowBg].w = 1.0f;
		}

		ImGui_ImplWin32_Init(dxc->GetHwnd());

		ImGui_ImplDX12_InitInfo initInfo{};
		initInfo.Device = device.Get();
		initInfo.CommandQueue = dxc->GetCommandQueue().Get();
		initInfo.NumFramesInFlight = 2;
		initInfo.RTVFormat = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		initInfo.DSVFormat = DXGI_FORMAT_UNKNOWN;
		// SRV はエンジンと共通のヒープを使う (専用ヒープは作らない)。番号の管理は SRVManager
		initInfo.SrvDescriptorHeap = dxc->GetSRVHeap();
		initInfo.SrvDescriptorAllocFn = &ImGuiManager::AllocSrv;
		initInfo.SrvDescriptorFreeFn = &ImGuiManager::FreeSrv;
		initInfo.UserData = this;
		ImGui_ImplDX12_Init(&initInfo);

		io.Fonts->Build();

#endif
	}

	void ImGuiManager::NewFrame()
	{
#ifdef EGG_EDITOR
		ImGui_ImplDX12_NewFrame();
		ImGui_ImplWin32_NewFrame();
		ImGui::NewFrame();
		ImGuizmo::BeginFrame();
#endif
	}

	void ImGuiManager::BeginDockspace()
	{
#ifdef EGG_EDITOR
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

		ImGuiID id = ImGui::GetID("MainDockspace");
		ImGui::DockSpace(id, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_PassthruCentralNode);
#endif
	}

	void ImGuiManager::EndDockspace()
	{
#ifdef EGG_EDITOR
		ImGui::End();
#endif
	}

	void ImGuiManager::Render()
	{
#ifdef EGG_EDITOR
		ImGui::Render();

		auto* dxc = DirectXCommon::GetInstance();
		auto  cmd = dxc->GetCommandList();

		// エンジンと共通の SRV ヒープ (ゲームの描画でセット済みだが、念のため同じ物をセットする)
		ID3D12DescriptorHeap* heaps[] = { dxc->GetSRVHeap() };
		cmd->SetDescriptorHeaps(1, heaps);

		ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), cmd.Get());

		ImGuiIO& io = ImGui::GetIO();
		if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
			ImGui::UpdatePlatformWindows();
			ImGui::RenderPlatformWindowsDefault(nullptr, cmd.Get());
		}
#endif
	}

	void ImGuiManager::Finalize()
	{
#ifdef EGG_EDITOR
		ImGui_ImplDX12_Shutdown();
		ImGui_ImplWin32_Shutdown();
		ImGui::DestroyContext();
		// ImGui_ImplDX12_Shutdown がフォントの SRV を FreeSrv で返す。残っている RegisterTexture の分も返す
		SRVManager& srv = DirectXCommon::GetInstance()->GetSRVManager();
		for (const auto& [id, texture] : textures_) srv.Free(texture.index);
		textures_.clear();
#endif
	}

#ifdef EGG_EDITOR
	ImTextureID ImGuiManager::RegisterTexture(
		ID3D12Resource* resource,
		const D3D12_SHADER_RESOURCE_VIEW_DESC& srvDesc)
	{
		assert(resource);
		auto* dxc = DirectXCommon::GetInstance();
		// テクスチャ管理と同じ SRVManager から番号をもらい、共通の SRV ヒープに SRV を作る
		const SRVAllocation allocation = dxc->GetSRVManager().Allocate();
		dxc->GetDevice()->CreateShaderResourceView(resource, &srvDesc, allocation.cpuHandle);

		const ImTextureID id = static_cast<ImTextureID>(allocation.gpuHandle.ptr);
		textures_[id] = { allocation.index, allocation.cpuHandle, allocation.gpuHandle };
		return id;
	}

	void ImGuiManager::UnregisterTexture(ImTextureID texture)
	{
		auto it = textures_.find(texture);
		if (it == textures_.end()) return;
		DirectXCommon::GetInstance()->GetSRVManager().Free(it->second.index);
		textures_.erase(it);
	}
#endif

} // namespace EGGEngine