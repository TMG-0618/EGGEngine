#pragma once
#include"EGGEngine/Core/EGGEngine.h"
#include "EGGEngine/SceneData/SceneData.h"
#include "EGGEngine/SceneData/SceneObjectManager.h"
class AL3ActionXY2D : public IScene{

public:

	AL3ActionXY2D() = default;
	~AL3ActionXY2D() override;

    void Initialize() override;
    void Update(float time)     override;
    void Draw()       override;
    void DrawImGui() override;
    void Finalize()   override;

private:

    std::unique_ptr<EGGEngine::Camera> camera_ = nullptr;

    std::unique_ptr<EGGEngine::DebugCamera> debugCamera_ = nullptr;

    //light
    std::unique_ptr<EGGEngine::Light> light_ = nullptr;

    EGGEngine::SceneData sceneData_;
    EGGEngine::SceneObjectManager sceneObjects_;
    bool debugCameraActive_ = false;

    static constexpr const char* kSceneFile = "resources/scenes/AL3ActionXY2D.json";
    static constexpr const char* kTileMapFile = "resources/maps/AL3ActionXY2D_TileMap.json";

};

