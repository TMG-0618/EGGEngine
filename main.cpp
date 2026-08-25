#include "EGGEngine/Core/EGGEngine.h"
#include "SceneID.h"

using namespace EGGEngine;

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int)
{
    DirectXCommon::LeakChecker check;

    EGGEngine::Initialize(
        L"LE2A_14_タナカ_ミヅキ_EGGEngine",
        1280,
        720);

    SceneManager::GetInstance()->Initialize(SceneID::AL3Exam2Title);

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