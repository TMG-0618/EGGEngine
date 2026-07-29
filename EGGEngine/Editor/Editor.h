#pragma once

#include <memory>
#include <vector>
#include <unordered_map>
#include <string>
#include "EGGEngine/ImGuiManager/ImGuiManager.h"
#include "EGGEngine/RenderTexture/RenderTexture.h"
#include "SceneID.h"

namespace EGGEngine
{
class EditorWindow;
class GameViewWindow;


	class Editor
	{
	public:

		~Editor();

		static Editor* GetInstance();

		Editor(const Editor&) = delete;
		Editor& operator=(const Editor&) = delete;

		void Initialize(
			ImGuiManager* imgui,
			RenderTexture& renderTexture);

		void Begin();
		void End();
		void Draw();
		bool IsGameViewActive() const;
		void OnRenderTextureResized();

		void OnSceneChanged(SceneID newScene);

		void Finalize();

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
		GameViewWindow* gameViewWindow_ = nullptr;
		
		ImGuiManager* imgui_ = nullptr;
		RenderTexture* renderTexture_ = nullptr;
		ImTextureID gameTextureID_ = 0;


		std::unordered_map<SceneID, std::unordered_map<std::string, bool>> sceneWindowStates_;

		SceneID currentScene_ = SceneID::None; // 直前に記録したシーン
		bool hasCurrentScene_ = false;

		static constexpr const char* kSaveFilePath = "resources/EditorWindowStates.json";
	};
}