#include "EGGEngine.h"
#include <Windows.h>
#include <filesystem>
#include <chrono>
#include <format>
#include <dbghelp.h>
#include <strsafe.h>
#pragma comment(lib, "Dbghelp.lib")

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

static bool editorVisible_ = true; 

void EGGEngine::ToggleEditorVisible()
{
	editorVisible_ = !editorVisible_;
}

bool EGGEngine::IsEditorVisible()
{
	return editorVisible_;
}

// ============================================================
void EGGEngine::Initialize(const wchar_t* title, int32_t width, int32_t height) {
	CoInitializeEx(0, COINIT_MULTITHREADED);
	SetUnhandledExceptionFilter(ExportDump);
	std::filesystem::create_directory("logs");

	// ウィンドウ
	WindowApp::GetInstance()->Initialize(title, width, height);

	// DirectX
	DirectXCommon::GetInstance()->Initialize(WindowApp::GetInstance());

	// Input
	Input::GetInstance()->Initialize(WindowApp::GetInstance()->GetHInstance(), WindowApp::GetInstance()->GetHwnd());

	// Audio
	Audio::GetInstance()->Initialize();

	// AxisIndicator
	AxisIndicator::GetInstance()->Initialize();

	// ImGui（DirectXCommon の後）
	ImGuiManager::GetInstance()->Initialize();

	// Renderer
	Renderer::GetInstance()->Initialize(
		DirectXCommon::GetInstance()->GetBackBufferWidth(),
		DirectXCommon::GetInstance()->GetBackBufferHeight()
#ifdef _DEBUG
		,Editor::GetInstance(),
		ImGuiManager::GetInstance()
#endif
	);

	TileMap::GetInstance()->Initialize(256, 256, 1.0f);

	uint32_t cyberTexture = TextureManager::GetInstance()->Load("resources/tileCyber.png");

	TileMap::GetInstance()->RegisterTileType(0, cyberTexture);

	auto goalModel =
		std::unique_ptr<Model>(
			Model::CreateFromOBJ("goalFlag.obj"));

	TileMap::GetInstance()->RegisterObjectType(
		TileMap::ObjectType::Goal,
		"Goal",
		std::move(goalModel));

	auto dashRecover = std::unique_ptr<Model>(
		Model::CreateFromOBJ("dashRecover.obj"));

	TileMap::GetInstance()->RegisterObjectType(
		TileMap::ObjectType::DashRecovery,
		"DashRecovery",
		std::move(dashRecover));

	auto checkpointModel = std::unique_ptr<Model>(
		Model::CreateFromOBJ("AL3Exam2CheckPoint.obj"));

	TileMap::GetInstance()->RegisterObjectType(
		TileMap::ObjectType::Checkpoint,
		"Checkpoint",
		std::move(checkpointModel));

	auto spikeModel = std::unique_ptr<Model>(
		Model::CreateFromOBJ("AL3Exam2Spike.obj"));

	TileMap::GetInstance()->RegisterObjectType(
		TileMap::ObjectType::Spike,
		"Spike",
		std::move(spikeModel));

	TileMap::GetInstance()->Load(
		"resources/TileMap.json");

	// Editor
	Editor::GetInstance()->Initialize(
		ImGuiManager::GetInstance(),
		Renderer::GetInstance()->GetSceneTexture(),
		TileMap::GetInstance()
	);
}

bool EGGEngine::Update()
{
	if (WindowApp::GetInstance()->ProcessMessage())
	{
		return true;
	}

	Input::GetInstance()->Update();
	AxisIndicator::GetInstance()->Update();

#ifdef _DEBUG
	Editor::GetInstance()->Update();
#endif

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

#ifdef _DEBUG
	if (Input::GetInstance()->IsKeyTriggered(DIK_F12))
	{
		ToggleEditorVisible();
	}
#endif

	return false;
}

void EGGEngine::Run()
{
	SceneManager::GetInstance()->Update();

	Renderer::GetInstance()->BeginFrame();

	SceneManager::GetInstance()->Draw();

	Renderer::GetInstance()->EndFrame();

#ifdef _DEBUG

	if (editorVisible_) // ← 追加：フラグがtrueの時だけEditor経由で描画
	{
		Editor::GetInstance()->Begin();
		SceneManager::GetInstance()->DrawImGui();
		Editor::GetInstance()->End();
	} else
	{
		// Editorを介さず、Releaseと同じ経路でフルスクリーン描画する
		Renderer::GetInstance()->Composite();
	}

#else

	Renderer::GetInstance()->Composite();

#endif

	Renderer::GetInstance()->Present();
}

void EGGEngine::Finalize() {
	AxisIndicator::GetInstance()->Finalize();
#ifdef _DEBUG
	Editor::GetInstance()->Finalize(); //ImGuiManagerより前に呼んでおく
#endif
	ImGuiManager::GetInstance()->Finalize();  // DirectXCommon::Finalize() より前
	Renderer::GetInstance()->Finalize();
	TileMap::GetInstance()->Finalize();
	Model::StaticFinalize();
	DirectXCommon::GetInstance()->Finalize();
	WindowApp::GetInstance()->Finalize();
	CoUninitialize();
}

void EGGEngine::RequestQuit()
{
	WindowApp::GetInstance()->RequestQuit();
}

EGGEngine::ImGuiManager& EGGEngine::GetImGuiManager() { return *ImGuiManager::GetInstance(); }
EGGEngine::RenderTexture& EGGEngine::GetRenderTexture() { return Renderer::GetInstance()->GetSceneTexture(); }
EGGEngine::Editor& EGGEngine::GetEditor(){return *Editor::GetInstance();}