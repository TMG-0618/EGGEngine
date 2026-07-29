#pragma once

#include <memory>
#include <vector>
#include"EGGEngine/ImGuiManager/ImGuiManager.h"
#include"EGGEngine/RenderTexture/RenderTexture.h"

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

		void Draw();

		void OnRenderTextureResized();

		void Begin();
		void End();

		bool IsGameViewActive() const;

	private:
		void RegisterGameTexture();
		void ReleaseGameTexture();

	private:

		Editor() = default;
		ImGuiManager* imgui_ = nullptr;
		RenderTexture* renderTexture_ = nullptr;

		GameViewWindow* gameViewWindow_ = nullptr;

		ImTextureID gameTextureID_ = 0;

		std::vector<std::unique_ptr<EditorWindow>> windows_;
	};
}