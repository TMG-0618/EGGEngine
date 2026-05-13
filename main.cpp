#include "MyEngine.h"
#include "GameScene.h"  // 実際は分離したヘッダをインクルード

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {

	DirectXCommon::LeakChecker check;

	MyEngine engine;
	engine.Initialize(L"My Game");

	GameScene scene;
	scene.Initialize(&engine);

	while (!engine.ProcessMessage()) {
		engine.BeginFrame();

		scene.Update();
		scene.Draw();

		engine.EndFrame();
	}

	scene.Finalize();
	engine.Finalize();

	return 0;
}