#include "EGGEngine/Core/EGGEngine.h"
#include "SceneManager.h"
#include "SceneID.h"

using namespace EGGEngine;

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    DirectXCommon::LeakChecker check;

    EGGEngine::Initialize(L"LE2A_14_タナカ_ミヅキ_CG2", 1280, 720);
    DirectXCommon* dxCommon = DirectXCommon::GetInstance();

    SceneManager::GetInstance()->Initialize(SceneID::TR);

    while (true) {
        if (EGGEngine::Update()) { break; }

        SceneManager::GetInstance()->Update();

        dxCommon->PreDraw();

        auto& imgui = EGGEngine::GetImGuiManager();
        auto& rt = EGGEngine::GetRenderTexture();
        auto& editor = EGGEngine::GetEditor();

        imgui.BeginDockspace();


        rt.BeginRender();

        SceneManager::GetInstance()->Draw();
        AxisIndicator::GetInstance()->Draw();

        rt.EndRender();

        editor.Draw();


        SceneManager::GetInstance()->DrawImGui();

        imgui.EndDockspace();
        imgui.Render();

        dxCommon->PostDraw();
    }

    SceneManager::GetInstance()->Finalize();
    TextureManager::GetInstance()->ResetAll();

    EGGEngine::Finalize(); // Model::StaticFinalize()とAxisIndicator::Finalize()も内部で呼ぶ

    return 0;
}