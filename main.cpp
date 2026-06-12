#include "EGGEngine/Core/EGGEngine.h"
#include "SceneManager.h"
#include "SceneID.h"

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    DirectXCommon::LeakChecker* check = new DirectXCommon::LeakChecker;

    EGGEngine::Initialize(L"LE2A_14_タナカ_ミヅキ_CG2", 1280, 720);
    DirectXCommon* dxCommon = DirectXCommon::GetInstance();

    // 最初に起動するシーンを指定
    SceneManager::GetInstance()->Initialize(SceneID::CG3);

    while (true) {
        if (EGGEngine::ProcessMessage()) {
            break;
        }

        // Update冒頭でシーン切り替えチェックが走る
        SceneManager::GetInstance()->Update();

        dxCommon->PreDraw();

        SceneManager::GetInstance()->Draw();

        dxCommon->PostDraw();
    }

    SceneManager::GetInstance()->Finalize();

    EGGEngine::Finalize();

    delete check;

    return 0;
}