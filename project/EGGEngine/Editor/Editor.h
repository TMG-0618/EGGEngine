#pragma once

#include <memory>
#include <vector>
#include <unordered_map>
#include <string>
#ifdef EGG_EDITOR
#include"externals/imgui/imgui.h"
#endif

#include "SceneID.h"

namespace EGGEngine
{
	class EditorWindow;
#ifdef EGG_EDITOR
	class GameViewWindow;
#endif
	class ImGuiManager;
	class RenderTexture;
	class TileMap;
	class Camera;
	class DebugCamera;

	class Editor
	{
	public:

		~Editor();

		static Editor* GetInstance();

		Editor(const Editor&) = delete;
		Editor& operator=(const Editor&) = delete;

		void Initialize(ImGuiManager* imgui, RenderTexture& renderTexture);

		void Begin();
		void End();
		void Draw();
		void Update();
#ifdef EGG_EDITOR
		bool IsGameViewActive() const;

		void SetGameViewCamera(Camera* camera);

		void SetDebugCamera(DebugCamera* debugCamera);
		DebugCamera* GetDebugCamera() const { return debugCamera_; }

		void AddWindow(std::unique_ptr<EditorWindow> window);
		void RemoveWindow(const std::string& name);
		GameViewWindow* GetGameViewWindow() const { return gameViewWindow_; }
#endif

		void OnRenderTextureResized();

		void OnSceneChanged(SceneID newScene);

		void Finalize();

		ImGuiManager* GetImGuiManager() const { return imgui_; }

#ifdef EGG_EDITOR
		void SetCameraControlEnabled(bool enabled);
		bool IsCameraControlEnabled() const;
#endif

	private:
		Editor() = default;

		void DrawMenuBar();
		void RegisterGameTexture();
		void ReleaseGameTexture();

		void SaveCurrentSceneWindowStates();
		void ApplySceneWindowStates(SceneID scene);

		void SaveWindowStatesToFile();
		void LoadWindowStatesFromFile();

	private:

		std::vector<std::unique_ptr<EditorWindow>> windows_;
#ifdef EGG_EDITOR
		GameViewWindow* gameViewWindow_ = nullptr;
		DebugCamera* debugCamera_ = nullptr;
#endif
		ImGuiManager* imgui_ = nullptr;
		RenderTexture* renderTexture_ = nullptr;
#ifdef EGG_EDITOR
		ImTextureID gameTextureID_ = 0;
#endif

		TileMap* tileMap_ = nullptr;

		std::unordered_map<SceneID, std::unordered_map<std::string, bool>> sceneWindowStates_;

		SceneID currentScene_ = SceneID::None; // 直前に記録したシーン
		bool hasCurrentScene_ = false;

		// シーンごとの開いているウィンドウは各自の設定なので UserSettings/EditorWindowStates.json に保存する (git に上げない)
		static constexpr const char* kSaveFileName = "EditorWindowStates.json";
		static constexpr const char* kLegacySaveFilePath = "resources/EditorWindowStates.json";   // 前の保存先 (引き継ぎ用)

#ifdef EGG_EDITOR
		bool cameraControlEnabled_ = true;
#endif
	};
}