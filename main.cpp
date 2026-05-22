#include "EGGEngine/Core/EGGEngine.h"
#include "GameScene.h"  // 実際は分離したヘッダをインクルード

GameScene* scene = nullptr;

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
	DirectXCommon::LeakChecker* check = new DirectXCommon::LeakChecker;

	EGGEngine::Initialize(L"LE2A_14_タナカ_ミヅキ_CG2", 1280, 720);
	DirectXCommon* dxCommon = DirectXCommon::GetInstance();

	scene = new GameScene();

	while (true) {

		if (EGGEngine::ProcessMessage()) {
			break;
		};
		dxCommon->BeginFrame();

		scene->Update();

		scene->Draw();

		dxCommon->EndFrame();

	}
	delete scene;
	scene = nullptr;

	EGGEngine::Finalize();

	delete check;

	return 0;
}