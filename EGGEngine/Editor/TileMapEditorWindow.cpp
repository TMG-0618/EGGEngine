#ifdef _DEBUG

#include "TileMapEditorWindow.h"
#include "EGGEngine/TileMap/TileMap.h"
#include"Windows/GameViewWindow.h"
#include "externals/imgui/imgui.h"
#include"EGGEngine/Input/Input.h"
#include"Editor.h"

namespace EGGEngine {

	void TileMapEditorWindow::Draw()
	{
		if (!ImGui::Begin(GetName(), &isOpen_))
		{
			ImGui::End();
			return;
		}

		if (!tileMap_)
		{
			ImGui::Text("TileMap is not assigned.");
			ImGui::End();
			return;
		}

		DrawToolPanel();

		ImGui::Separator();

		DrawTilePalette();

		ImGui::Separator();

		DrawMapInfo();

		ImGui::End();
	}

	void TileMapEditorWindow::Update()
	{
		if (!tileMap_)
		{
			return;
		}

		if (!gameViewWindow_)
		{
			return;
		}

		Vector3 worldPosition;

		if (!gameViewWindow_->GetMouseWorldPositionOnZPlane(
			0.0f,
			worldPosition))
		{
			return;
		}

		int tileX;
		int tileY;

		if (!tileMap_->WorldToTile(
			worldPosition,
			tileX,
			tileY))
		{
			return;
		}

		hoverTileX_ = tileX;
		hoverTileY_ = tileY;

		if (currentTool_ == Tool::Paint)
		{
			//if (Input::GetInstance()->IsMouseButtonTriggered(Input::MouseButton::Left))
			//{
			//	tileMap_->SetTile(
			//		hoverTileX_,
			//		hoverTileY_,
			//		selectedTileIndex_);
			//}

			if (Input::GetInstance()->IsMouseButtonDown(Input::MouseButton::Left))
			{
				tileMap_->SetTile(
					hoverTileX_,
					hoverTileY_,
					selectedTileIndex_);
			}
		}

		if (currentTool_ == Tool::Erase)
		{
			if (Input::GetInstance()->IsMouseButtonDown(
				Input::MouseButton::Left))
			{
				tileMap_->RemoveTile(
					hoverTileX_,
					hoverTileY_);
			}
		}
	}

	void TileMapEditorWindow::DrawToolPanel()
	{
		ImGui::Text("Tool");

		if (ImGui::RadioButton(
			"Select",
			currentTool_ == Tool::Select))
		{
			currentTool_ = Tool::Select;
			Editor::GetInstance()->SetCameraControlEnabled(true);
		}

		ImGui::SameLine();

		if (ImGui::RadioButton(
			"Paint",
			currentTool_ == Tool::Paint))
		{
			currentTool_ = Tool::Paint;
			Editor::GetInstance()->SetCameraControlEnabled(false);
		}

		ImGui::SameLine();

		if (ImGui::RadioButton(
			"Erase",
			currentTool_ == Tool::Erase))
		{
			currentTool_ = Tool::Erase;
			Editor::GetInstance()->SetCameraControlEnabled(false);
		}

		ImGui::Checkbox(
			"Show Grid",
			&showGrid_);

		ImGui::DragFloat(
			"Brush Size",
			&brushSize_,
			0.1f,
			1.0f,
			10.0f);
	}


	void TileMapEditorWindow::DrawTilePalette()
	{
		ImGui::Text("Tile Palette");

		const int tileCount =
			tileMap_->GetTileTypeCount();

		for (int i = 0; i < tileCount; ++i) {

			char label[32];
			sprintf_s(
				label,
				"Tile %d",
				i);

			if (ImGui::Selectable(
				label,
				selectedTileIndex_ == i))
			{
				selectedTileIndex_ = i;
			}

			if (i % 4 != 3) {
				ImGui::SameLine();
			}
		}
	}


	void TileMapEditorWindow::DrawMapInfo()
	{
		ImGui::Text(
			"Map Size : %d x %d",
			tileMap_->GetWidth(),
			tileMap_->GetHeight());

		ImGui::Text(
			"Tile Size : %.2f",
			tileMap_->GetTileSize());

		ImGui::Text(
			"Selected Tile : %d",
			selectedTileIndex_);


	}

}

#endif