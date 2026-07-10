#include "EGGEngine.h"
#include <Windows.h>
#include <filesystem>
#include <chrono>
#include <format>
#include <dbghelp.h>
#include <strsafe.h>
#pragma comment(lib, "Dbghelp.lib")

WindowApp              window_;
EGGEngine::ImGuiManager  imguiManager_;
EGGEngine::Renderer renderer_;

// ============================================================
// クラッシュダンプ出力 (エンジン内部に隠蔽)
// ============================================================
static LONG WINAPI ExportDump(EXCEPTION_POINTERS* exception) {
	SYSTEMTIME time;
	GetLocalTime(&time);
	wchar_t filePath[MAX_PATH] = {};
	CreateDirectory(L"./Dumps", nullptr);
	StringCchPrintfW(filePath, MAX_PATH,
		L"./DUMPS/%04d-%02d%02d-%02d%02d.dmp",
		time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute);
	HANDLE h = CreateFile(filePath, GENERIC_READ | GENERIC_WRITE,
		FILE_SHARE_WRITE | FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
	MINIDUMP_EXCEPTION_INFORMATION info{};
	info.ThreadId = GetCurrentThreadId();
	info.ExceptionPointers = exception;
	info.ClientPointers = TRUE;
	MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), h, MiniDumpNormal, &info, nullptr, nullptr);
	return EXCEPTION_EXECUTE_HANDLER;
}

// ============================================================
void EGGEngine::Initialize(const wchar_t* title, int32_t width, int32_t height) {
	CoInitializeEx(0, COINIT_MULTITHREADED);
	SetUnhandledExceptionFilter(ExportDump);
	std::filesystem::create_directory("logs");

	// ウィンドウ
	window_.Initialize(title, width, height);

	// DirectX
	DirectXCommon::GetInstance()->Initialize(&window_);

	// Input
	Input::GetInstance()->Initialize(window_.GetHInstance(), window_.GetHwnd());

	// Audio
	Audio::GetInstance()->Initialize();

	// AxisIndicator
	AxisIndicator::GetInstance()->Initialize();

	// ImGui（DirectXCommon の後）
	imguiManager_.Initialize();

	// Renderer
	renderer_.Initialize(
		DirectXCommon::GetInstance()->GetBackBufferWidth(),
		DirectXCommon::GetInstance()->GetBackBufferHeight(),
		Editor::GetInstance(),
		&imguiManager_);

	// Editor
	Editor::GetInstance()->Initialize(
		imguiManager_,
		renderer_.GetSceneTexture());
}

bool EGGEngine::Update()
{
	if (window_.ProcessMessage())
	{
		return true;
	}

	Input::GetInstance()->Update();
	AxisIndicator::GetInstance()->Update();

	auto* window = WindowApp::GetInstance();

	if (window->IsResized())
	{
		DirectXCommon::GetInstance()->Resize(
			window->GetWidth(),
			window->GetHeight());

		GetRenderTexture().Resize(
			window->GetWidth(),
			window->GetHeight());

		Editor::GetInstance()->OnRenderTextureResized();

		window->ResetResized();
	}

	return false;
}

void EGGEngine::Run()
{
	SceneManager::GetInstance()->Update();

	renderer_.BeginFrame();

	SceneManager::GetInstance()->Draw();

	renderer_.EndFrame();

#ifdef _DEBUG

	Editor::GetInstance()->Begin();

	SceneManager::GetInstance()->DrawImGui();

	Editor::GetInstance()->End();

#else

	renderer_.Composite();

#endif

	renderer_.Present();
}

void EGGEngine::Finalize() {
	AxisIndicator::GetInstance()->Finalize();
	imguiManager_.Finalize();  // DirectXCommon::Finalize() より前
	renderer_.Finalize();
	Model::StaticFinalize();
	DirectXCommon::GetInstance()->Finalize();
	window_.Finalize();
	CoUninitialize();
}

EGGEngine::ImGuiManager& EGGEngine::GetImGuiManager() { return imguiManager_; }
EGGEngine::RenderTexture& EGGEngine::GetRenderTexture() { return renderer_.GetSceneTexture(); }
EGGEngine::Editor& EGGEngine::GetEditor(){return *Editor::GetInstance();}