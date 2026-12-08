#include "EGGEngine.h"
#include "EGGEngine/UI/UIPlatform.h"
#include "EGGEngine/UI/UINeonLine.h"
#include "EGGEngine/Scripting/ScriptEngine.h"
#include "EGGEngine/LineRenderer/LineRenderer.h"
#include "EGGEngine/SceneManager/SceneTransition.h"
#include "EGGEngine/SceneManager/EngineScreens.h"
#include "EGGEngine/Core/BootSplash.h"
#include "EGGEngine/Renderer/PBR/MaterialGraphLibrary.h"
#include "EGGEngine/Renderer/Post/PostEffectLibrary.h"
#include "EGGEngine/Renderer/Post/ScreenEffects.h"
#include "EGGEngine/Renderer/Post/CameraSilhouette.h"
#include "EGGEngine/Renderer/Weather/RainRenderer.h"
#include "EGGEngine/Renderer/Water/WaterRenderer.h"
#include "EGGEngine/Renderer/Water/WaterSplash.h"
#include "EGGEngine/Core/ProjectPaths.h"
#include "EGGEngine/Core/AppIcon.h"
#include "EGGEngine/Core/ProjectSettings.h"
#ifdef EGG_EDITOR
#include "EGGEngine/Editor/ProjectLauncher.h"
#include "EGGEngine/Editor/LauncherPreview.h"
#include "EGGEngine/Editor/CameraViewWindow.h"
#endif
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
	CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	SetUnhandledExceptionFilter(ExportDump);

	// エンジンのフォルダ (起動したときの作業フォルダ) を覚える。プロジェクトを開くと作業フォルダはプロジェクトになる
	ProjectPaths::CaptureEngineRoot();
	bool useLauncher = false;
#ifdef EGG_EDITOR
	// エディタ : 起動の引数 -project "<フォルダ>" があればそのプロジェクト、無ければランチャーで選ぶ (Unity Hub と同じ)
	{
		const std::filesystem::path project = ProjectLauncher::ProjectFromCommandLine();
		std::string error;
		useLauncher = project.empty() || !ProjectPaths::Open(project, error);
	}
#endif
	std::filesystem::create_directory("logs");

	// 起動画面 (ゲームのウィンドウとは別の小さいウィンドウ)。準備の進み具合をゲージで見せる。
	// ゲームのウィンドウは、最初のシーンを読み終わるまで隠しておく (SceneManager::Initialize の最後で出る)
	// ランチャーを出すときは、プロジェクトを選んだ後に出す
	if (!useLauncher) {
		BootSplash::Begin();
		BootSplash::SetStage(BootSplash::Stage::Startup, "起動中…");
	}

	// ウィンドウ
	WindowApp::GetInstance()->Initialize(title, width, height);
#ifndef EGG_EDITOR
	// ゲーム (exe) : オプションで選んだ画面の大きさ・フルスクリーン (SaveData/DisplaySettings.json)
	WindowApp::GetInstance()->LoadDisplaySettings();
	// ゲーム (exe) : ウィンドウのアイコン (exe に書き込んだアイコン / Project Settings の appIcon)
	AppIcon::ApplyFromSettings(WindowApp::GetInstance()->GetHwnd());
	// ゲーム (exe) : タイトルバー (パッケージ化で決めた windowTitle。空なら title のまま)
	if (const std::string& windowTitle = ProjectSettings::Get().windowTitle; !windowTitle.empty()) {
		const int length = MultiByteToWideChar(CP_UTF8, 0, windowTitle.c_str(), -1, nullptr, 0);
		if (length > 0) {
			std::wstring wide(static_cast<size_t>(length), L'\0');
			MultiByteToWideChar(CP_UTF8, 0, windowTitle.c_str(), -1, wide.data(), length);
			SetWindowTextW(WindowApp::GetInstance()->GetHwnd(), wide.c_str());
		}
	}
#else
	// エディタ : EGGEngine のエンブレム
	AppIcon::ApplyEditorIcon(WindowApp::GetInstance()->GetHwnd());
#endif

	// DirectX (ここでシェーダーをコンパイルする)
	BootSplash::SetStage(BootSplash::Stage::Graphics, "シェーダーをコンパイル中…");
	DirectXCommon::GetInstance()->Initialize(WindowApp::GetInstance());
	
	//Time
	Time::GetInstance()->Initialize();

	// Input
	Input::GetInstance()->Initialize(WindowApp::GetInstance()->GetHInstance(), WindowApp::GetInstance()->GetHwnd());

	// Audio
	Audio::GetInstance()->Initialize();

	// AxisIndicator
	AxisIndicator::GetInstance()->Initialize();

	// ImGui（DirectXCommon の後）
#ifdef EGG_EDITOR
	BootSplash::SetStage(BootSplash::Stage::Editor, "エディタを準備中…");
#else
	BootSplash::SetStage(BootSplash::Stage::Editor, "準備中…");
#endif
	ImGuiManager::GetInstance()->Initialize();

	// Renderer
	Renderer::GetInstance()->Initialize(
		DirectXCommon::GetInstance()->GetBackBufferWidth(),
		DirectXCommon::GetInstance()->GetBackBufferHeight()
#ifdef EGG_EDITOR
		, Editor::GetInstance(),
		ImGuiManager::GetInstance()
#endif
	);

#ifdef EGG_EDITOR
	// ランチャー : プロジェクトを選ぶ / 作る。閉じられたら、そのまま終わる
	if (useLauncher) {
		if (!ProjectLauncher::Run()) ExitProcess(0);
		ProjectLauncher::OnProjectOpened();
		// Audio::Initialize はランチャーの前 (エンジンのフォルダ) で音量の設定を読んでいるので、開いたプロジェクトの設定を読み直す
		Audio::GetInstance()->ReloadVolumeSettings();
		std::filesystem::create_directory("logs");
		// ここから先の準備 (エディタ・スクリプト・最初のシーン) は起動画面を出して待つ
		BootSplash::Begin();
		if (BootSplash::IsActive()) ShowWindow(WindowApp::GetInstance()->GetHwnd(), SW_HIDE);
		BootSplash::SetStage(BootSplash::Stage::Editor, "エディタを準備中…");
	} else {
		ProjectLauncher::OnProjectOpened();
	}
#endif

	// 3D の線 (当たり判定の表示など)。DirectXCommon / TextureManager の後
	LineRenderer::GetInstance()->Initialize();

	// Editor
	Editor::GetInstance()->Initialize(
		ImGuiManager::GetInstance(),
		Renderer::GetInstance()->GetSceneTexture()
	);

	// C# スクリプト(ビルド済みがあれば読み込み、エディタでは変更を監視して自動コンパイル)
	BootSplash::SetStage(BootSplash::Stage::Scripts, "スクリプトをコンパイル中…");
	EGGEngine::ScriptEngine::GetInstance()->Initialize();
}

bool EGGEngine::Update()
{
	if (WindowApp::GetInstance()->ProcessMessage())
	{
		return true;
	}
	DebugLog::BeginFrame();   // 前のフレームの DebugLog::Print を消す
	Time::GetInstance()->Update();
	Input::GetInstance()->Update();
	Audio::GetInstance()->Update();     // 鳴り終わった効果音のボイスを片付ける
	AxisIndicator::GetInstance()->Update();
	EGGEngine::ScriptEngine::GetInstance()->Update();

#ifdef EGG_EDITOR
	Editor::GetInstance()->Update();
	// ランチャーのプレビュー : Start Scene を Play したときの最初の画面を撮る (前のフレームの描画が終わった後のここで)
	LauncherPreview::Tick();
#endif

	auto* window = WindowApp::GetInstance();

	if (window->IsResized())
	{
		const int32_t width = window->GetWidth();
		const int32_t height = window->GetHeight();
		// 最小化すると WM_SIZE が 0×0 を知らせてくる。描画用のリソースは前の大きさのまま残し、
		// 元に戻したときに届く 0 でない大きさで作り直す
		if (width > 0 && height > 0)
		{
			DirectXCommon::GetInstance()->Resize(
				static_cast<uint32_t>(width),
				static_cast<uint32_t>(height));

			GetRenderTexture().Resize(
				static_cast<uint32_t>(width),
				static_cast<uint32_t>(height));

			Editor::GetInstance()->OnRenderTextureResized();
		}

		window->ResetResized();
	}

#ifdef EGG_EDITOR
	if (Input::GetInstance()->IsKeyTriggered(DIK_F12))
	{
		ToggleEditorVisible();
	}
#endif

	return false;
}

void EGGEngine::Run()
{
	// シーン遷移(画面を隠し終わった瞬間に、シーンの切り替えを予約する)。実際の経過時間で進む
	SceneTransition::Get()->Update(Time::GetInstance()->GetDeltaTime());
	// 起動画面 / ローディング画面 (読み終わった後に消えていく所)。実際の経過時間で進む
	EngineScreens::Get()->Update(Time::GetInstance()->GetDeltaTime());

	SceneManager::GetInstance()->Update(Time::GetInstance()->GetGameDeltaTime());

	Renderer::GetInstance()->BeginFrame();

	SceneManager::GetInstance()->Draw();

	// シーンが積んだ 3D の線 (当たり判定の表示など) を、シーンの上・UI の下に描く
	LineRenderer::GetInstance()->Flush();

	// シーンが描き終わった後に、UI(SceneObjectManager が予約したスプライト)を一番手前へ描く
	UIPlatform::FlushDrawQueue();

	// シーン遷移の幕は、UI よりもさらに手前
	SceneTransition::Get()->Draw();

	// 起動画面 / ローディング画面は、シーン遷移の幕よりもさらに手前
	EngineScreens::Get()->Draw();

	Renderer::GetInstance()->EndFrame();

#ifdef EGG_EDITOR
	// Camera View ウィンドウ : 選んだカメラで、シーンをもう一度描く (モデルだけ。ImGui より前)
	if (editorVisible_) CameraViews::RenderAll();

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
	SceneTransition::Get()->Finalize();
	EngineScreens::Get()->Finalize();
	BootSplash::Shutdown();
	EGGEngine::ScriptEngine::GetInstance()->Finalize();
	AxisIndicator::GetInstance()->Finalize();
#ifdef EGG_EDITOR
	Editor::GetInstance()->Finalize(); //ImGuiManagerより前に呼んでおく
#endif
	ImGuiManager::GetInstance()->Finalize();  // DirectXCommon::Finalize() より前
	Renderer::GetInstance()->Finalize();
	UINeonLine::Finalize();                 // 光る線のシェーダー・定数 (DirectXCommon::Finalize() より前)
	TileMap::GetInstance()->Finalize();
	LineRenderer::GetInstance()->Finalize();
	ModelManager::GetInstance()->Finalize();  // 全モデルを解放 (DirectXCommon::Finalize() より前)
	MaterialGraphLibrary::Get().Finalize();    // マテリアルグラフの PSO・定数バッファ (コンパイル中なら終わるのを待つ)
	PostEffectLibrary::Get().Finalize();      // ポストエフェクトグラフの PSO (コンパイル中なら終わるのを待つ)
	ScreenEffects::Get().Finalize();          // ポストエフェクトの画像・定数・深度の SRV
	CameraSilhouette::Get().Finalize();       // カメラの追う相手のシルエット (CameraRig) の PSO・定数
	RainRenderer::Get().Finalize();           // 雨粒 (Rain) の PSO・定数
	WaterRenderer::Get().Finalize();          // 水面 (WaterVolume) の PSO・定数・奥行きの SRV
	WaterSplash::FinalizeRenderer();          // 水しぶき (WaterVolume) の PSO・定数
	Model::StaticFinalize();
	DirectXCommon::GetInstance()->Finalize();
	WindowApp::GetInstance()->Finalize();
	Audio::GetInstance()->Finalize();   // XAudio2 / Media Foundation の解放は CoUninitialize より前
	CoUninitialize();
}

void EGGEngine::RequestQuit()
{
	WindowApp::GetInstance()->RequestQuit();
}

EGGEngine::ImGuiManager& EGGEngine::GetImGuiManager() { return *ImGuiManager::GetInstance(); }
EGGEngine::RenderTexture& EGGEngine::GetRenderTexture() { return Renderer::GetInstance()->GetSceneTexture(); }
EGGEngine::Editor& EGGEngine::GetEditor() { return *Editor::GetInstance(); }