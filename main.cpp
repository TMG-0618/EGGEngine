#include "EGGEngine/Core/EGGEngine.h"
#include "SceneID.h"

using namespace EGGEngine;

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int)
{
    DirectXCommon::LeakChecker check;

    EGGEngine::Initialize(
        L"LE2A_14_タナカ_ミヅキ_マスタ版だけど大丈夫？",
        1280,
        720);

    SceneManager::GetInstance()->Initialize(SceneID::CG2Exam);

    while (!EGGEngine::Update())
    {
        EGGEngine::Run();
    }

    SceneManager::GetInstance()->Finalize();
    TextureManager::GetInstance()->ResetAll();

    EGGEngine::Finalize();

    return 0;
}