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

namespace EGGEngine {

	void ImGuiManager::AllocSrv(ImGui_ImplDX12_InitInfo* info,
		D3D12_CPU_DESCRIPTOR_HANDLE* out_cpu,
		D3D12_GPU_DESCRIPTOR_HANDLE* out_gpu)
	{
#ifdef EGG_EDITOR
		ImGuiManager* mgr = static_cast<ImGuiManager*>(info->UserData);
		assert(!mgr->freeSrvSlots_.empty() && "ImGui SRV heap is full");

		uint32_t slot = mgr->freeSrvSlots_.back();
		mgr->freeSrvSlots_.pop_back();

		out_cpu->ptr = mgr->srvHeap_->GetCPUDescriptorHandleForHeapStart().ptr
			+ (SIZE_T)mgr->srvDescriptorSize_ * slot;
		out_gpu->ptr = mgr->srvHeap_->GetGPUDescriptorHandleForHeapStart().ptr
			+ (UINT64)mgr->srvDescriptorSize_ * slot;
#endif
	}

	void ImGuiManager::FreeSrv(ImGui_ImplDX12_InitInfo* info,
		D3D12_CPU_DESCRIPTOR_HANDLE cpu,
		D3D12_GPU_DESCRIPTOR_HANDLE /*gpu*/)
	{
#ifdef EGG_EDITOR
		ImGuiManager* mgr = static_cast<ImGuiManager*>(info->UserData);
		SIZE_T base = mgr->srvHeap_->GetCPUDescriptorHandleForHeapStart().ptr;
		uint32_t slot = static_cast<uint32_t>((cpu.ptr - base) / mgr->srvDescriptorSize_);
		mgr->freeSrvSlots_.push_back(slot);
#endif
	}

	void ImGuiManager::Initialize()
	{
#ifdef EGG_EDITOR
		auto* dxc = DirectXCommon::GetInstance();
		auto  device = dxc->GetDevice();

		D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
		heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
		heapDesc.NumDescriptors = kMaxSrvCount;
		heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
		HRESULT hr = device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&srvHeap_));
		assert(SUCCEEDED(hr));

		srvDescriptorSize_ = device->GetDescriptorHandleIncrementSize(
			D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

		// スロット0から順に使われるよう逆順で積む
		freeSrvSlots_.reserve(kMaxSrvCount);
		for (int i = (int)kMaxSrvCount - 1; i >= 0; --i) {
			freeSrvSlots_.push_back((uint32_t)i);
		}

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

		io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/msgothic.ttc", 12.0f, nullptr, io.Fonts->GetGlyphRangesJapanese());
		io.ConfigWindowsMoveFromTitleBarOnly = true; 
		// エディタの色 : 各自が選んだテーマ (UserSettings/EditorPreferences.json)。
		// Editor > Editor Settings で切り替えられる。テーマの中身は EGGEngine/Editor/EditorTheme.cpp
		EditorPreferences::Get().Load();
		EditorTheme::Apply(EditorPreferences::Get().GetTheme());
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
		initInfo.SrvDescriptorHeap = srvHeap_.Get();
		initInfo.SrvDescriptorAllocFn = &ImGuiManager::AllocSrv;
		initInfo.SrvDescriptorFreeFn = &ImGuiManager::FreeSrv;
		initInfo.UserData = this;
		ImGui_ImplDX12_Init(&initInfo);

		io.Fonts->Build();

		assert(srvHeap_);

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

	void ImGuiManager::BeginGameView()
	{
#ifdef EGG_EDITOR
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
		ImGui::Begin("Game View");
		ImGui::PopStyleVar();
#endif
	}

	void ImGuiManager::EndGameView(const RenderTexture& renderTexture)
	{
#ifdef EGG_EDITOR
		(void)renderTexture;
		ImGui::End();
#endif
	}

	void ImGuiManager::Render()
	{
		printf("%p\n", this);
		printf("%p\n", srvHeap_.Get());

#ifdef EGG_EDITOR
		ImGui::Render();

		auto* dxc = DirectXCommon::GetInstance();
		auto  cmd = dxc->GetCommandList();

		// ImGui 専用ヒープをセット
		ID3D12DescriptorHeap* heaps[] = { srvHeap_.Get() };
		cmd->SetDescriptorHeaps(1, heaps);

		// ← 削除: cmd->SetGraphicsRootSignature(nullptr); ➜ ImGuiが内部で正しく設定する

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
		srvHeap_.Reset();
		freeSrvSlots_.clear();
#endif
	}

#ifdef EGG_EDITOR
	ImTextureID ImGuiManager::RegisterTexture(
		ID3D12Resource* resource,
		const D3D12_SHADER_RESOURCE_VIEW_DESC& srvDesc)
	{
		assert(resource);

		assert(!freeSrvSlots_.empty());

		uint32_t slot = freeSrvSlots_.back();
		freeSrvSlots_.pop_back();

		D3D12_CPU_DESCRIPTOR_HANDLE cpu =
			srvHeap_->GetCPUDescriptorHandleForHeapStart();

		cpu.ptr += slot * srvDescriptorSize_;

		D3D12_GPU_DESCRIPTOR_HANDLE gpu =
			srvHeap_->GetGPUDescriptorHandleForHeapStart();

		gpu.ptr += slot * srvDescriptorSize_;

		auto device = DirectXCommon::GetInstance()->GetDevice();

		device->CreateShaderResourceView(resource, &srvDesc, cpu);


		ImTextureID id =
			(ImTextureID)gpu.ptr;

		textures_[id] =
		{
			slot,
			cpu,
			gpu
		};

		return id;

		return 0;
	}


	void ImGuiManager::UnregisterTexture(ImTextureID texture)
	{

		auto it = textures_.find(texture);

		if (it == textures_.end())
			return;

		freeSrvSlots_.push_back(it->second.slot);

		textures_.erase(it);
	}
#endif

} // namespace EGGEngine