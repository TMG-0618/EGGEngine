#include "EGGEngine/Core/EGGEngine.h"
#include "SceneID.h"

using namespace EGGEngine;

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int)
{
    DirectXCommon::LeakChecker check;

    EGGEngine::Initialize(
        L"EGGEngine",
        1280,
        720);

    // 最初のシーン : Project Settings の Start Scene (無ければ resources のシーンデータの最初の物)
    SceneManager::GetInstance()->InitializeWithProjectSettings(SceneID::Data);

    while (!EGGEngine::Update())
    {
        EGGEngine::Run();
    }

    SceneManager::GetInstance()->Finalize();
    TextureManager::GetInstance()->ResetAll();
    Model::StaticFinalize();
    EGGEngine::Finalize();

    return 0;
}