#include "EGGEngine/Core/EGGEngine.h"
#include "SceneManager.h"
#include "SceneID.h"

using namespace EGGEngine;

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    // スタック変数にすることで、関数を抜ける際に必ず最後に破棄される
    DirectXCommon::LeakChecker check;

    EGGEngine::Initialize(L"LE2A_14_タナカ_ミヅキ_AL3", 1280, 720);
    DirectXCommon* dxCommon = DirectXCommon::GetInstance();

    // 最初に起動するシーンを指定
    SceneManager::GetInstance()->Initialize(SceneID::Game);

    while (true) {
        if (EGGEngine::Update()) {
            break;
        }

        // Update冒頭でシーン切り替えチェックが走る
        SceneManager::GetInstance()->Update();

        dxCommon->PreDraw();

        SceneManager::GetInstance()->Draw();

        AxisIndicator::GetInstance()->Draw();

        dxCommon->PostDraw();
    }

    SceneManager::GetInstance()->Finalize();

    EGGEngine::Model::StaticFinalize();
    EGGEngine::TextureManager::GetInstance()->ResetAll();
    AxisIndicator::GetInstance()->Finalize();

    EGGEngine::Finalize();

    return 0;
}