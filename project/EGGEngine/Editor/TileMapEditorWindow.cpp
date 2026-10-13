#ifdef EGG_EDITOR

#include"EGGEngine/Camera/DebugCamera/DebugCamera.h"
#include "TileMapEditorWindow.h"

#include "EGGEngine/TileMap/TileMap.h"
#include "Windows/GameViewWindow.h"

#include "externals/imgui/imgui.h"

#include "EGGEngine/Input/Input.h"
#include "Editor.h"

#include <algorithm>

namespace EGGEngine {

    // ============================================================
    // Draw
    // ============================================================

    void TileMapEditorWindow::Draw()
    {
        if (!ImGui::Begin(
            GetName(),
            &isOpen_))
        {
            ImGui::End();
            return;
        }

        if (!tileMap_)
        {
            ImGui::Text(
                "TileMap is not assigned.");

            ImGui::End();
            return;
        }

        // --------------------------------------------------------
        // Tool
        // --------------------------------------------------------

        DrawToolPanel();

        ImGui::Separator();

        DrawStageOverview();

        ImGui::Separator();
        // --------------------------------------------------------
        // Palette
        // --------------------------------------------------------

        DrawPalette();

        ImGui::Separator();

        // --------------------------------------------------------
        // Map Info
        // --------------------------------------------------------

        DrawMapInfo();

        ImGui::End();
    }


    // ============================================================
    // Update
    // ============================================================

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

        const float layerCoordinate = currentLayer_ * tileMap_->GetTileSize();
        const bool gotWorldPosition = tileMap_->GetLayerAxis() == TileMap::LayerAxis::Y
            ? gameViewWindow_->GetMouseWorldPositionOnYPlane(layerCoordinate, worldPosition)
            : gameViewWindow_->GetMouseWorldPositionOnZPlane(layerCoordinate, worldPosition);
        if (!gotWorldPosition)
        {
            hoverTileX_ = -1;
            hoverTileY_ = -1;

            return;
        }

        int tileX;
        int tileY;

        if (!tileMap_->WorldToTile(
            worldPosition, currentLayer_,
            tileX,
            tileY))
        {
            hoverTileX_ = -1;
            hoverTileY_ = -1;

            return;
        }

        hoverTileX_ = tileX;
        hoverTileY_ = tileY;

        auto* input =
            Input::GetInstance();


        // ========================================================
        // Paint
        // ========================================================

        if (currentTool_ == Tool::Paint)
        {
            if (input->IsMouseButtonDown(
                Input::MouseButton::Left))
            {
                // ------------------------------------------------
                // 地形を配置
                // ------------------------------------------------

                if (paletteMode_ ==
                    PaletteMode::Tile)
                {
                    tileMap_->SetTile(
                        hoverTileX_,
                        hoverTileY_,
                        currentLayer_,
                        selectedTileIndex_);
                }

                // ------------------------------------------------
                // オブジェクトを配置
                // ------------------------------------------------

                else
                {
                    TileMap::ObjectType objectType =
                        tileMap_->GetObjectTypeFromIndex(
                            selectedObjectIndex_);

                    if (objectType !=
                        TileMap::ObjectType::None)
                    {
                        tileMap_->SetObject(
                            hoverTileX_,
                            hoverTileY_,
                            currentLayer_,
                            objectType);
                    }
                }
            }
        }


        // ========================================================
        // Erase
        // ========================================================

        if (currentTool_ == Tool::Erase)
        {
            if (input->IsMouseButtonDown(
                Input::MouseButton::Left))
            {
                // ------------------------------------------------
                // 地形を削除
                // ------------------------------------------------

                if (paletteMode_ ==
                    PaletteMode::Tile)
                {
                    tileMap_->RemoveTile(
                        hoverTileX_,
                        hoverTileY_,
                        currentLayer_);
                }

                // ------------------------------------------------
                // オブジェクトを削除
                // ------------------------------------------------

                else
                {
                    tileMap_->RemoveObject(
                        hoverTileX_,
                        hoverTileY_,
                        currentLayer_);
                }
            }
        }

        if (tileMap_ &&
            tileMap_->IsDirty())
        {
            tileMap_->Save(
                mapFilePath_);

            tileMap_->ClearDirty();
        }
    }


    // ============================================================
    // Tool Panel
    // ============================================================

    void TileMapEditorWindow::DrawToolPanel()
    {
        ImGui::Text("Tool");

        // --------------------------------------------------------
        // Select
        // --------------------------------------------------------

        if (ImGui::RadioButton(
            "Select",
            currentTool_ == Tool::Select))
        {
            currentTool_ = Tool::Select;

            Editor::GetInstance()
                ->SetCameraControlEnabled(true);
        }

        ImGui::SameLine();

        // --------------------------------------------------------
        // Paint
        // --------------------------------------------------------

        if (ImGui::RadioButton(
            "Paint",
            currentTool_ == Tool::Paint))
        {
            currentTool_ = Tool::Paint;

            Editor::GetInstance()
                ->SetCameraControlEnabled(false);
        }

        ImGui::SameLine();

        // --------------------------------------------------------
        // Erase
        // --------------------------------------------------------

        if (ImGui::RadioButton(
            "Erase",
            currentTool_ == Tool::Erase))
        {
            currentTool_ = Tool::Erase;

            Editor::GetInstance()
                ->SetCameraControlEnabled(false);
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


    // ============================================================
    // Palette
    // ============================================================

    void TileMapEditorWindow::DrawPalette()
    {
        ImGui::Text("Palette");

        // --------------------------------------------------------
        // Tile / Object 切り替え
        // --------------------------------------------------------

        if (ImGui::RadioButton(
            "Tile",
            paletteMode_ == PaletteMode::Tile))
        {
            paletteMode_ =
                PaletteMode::Tile;
        }

        ImGui::SameLine();

        if (ImGui::RadioButton(
            "Object",
            paletteMode_ == PaletteMode::Object))
        {
            paletteMode_ =
                PaletteMode::Object;
        }

        ImGui::Separator();

        // --------------------------------------------------------
        // パレット本体
        // --------------------------------------------------------

        if (paletteMode_ ==
            PaletteMode::Tile)
        {
            DrawTilePalette();
        } else
        {
            DrawObjectPalette();
        }
    }


    // ============================================================
    // Tile Palette
    // ============================================================

    void TileMapEditorWindow::DrawTilePalette()
    {
        ImGui::Text("Tile Palette");

        const int tileCount =
            tileMap_->GetTileTypeCount();

        for (int i = 0;
            i < tileCount;
            ++i)
        {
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

            if (i % 4 != 3)
            {
                ImGui::SameLine();
            }
        }
    }


    // ============================================================
    // Object Palette
    // ============================================================

    void TileMapEditorWindow::DrawObjectPalette()
    {
        ImGui::Text("Object Palette");

        const int objectCount =
            tileMap_->GetObjectTypeCount();

        if (ImGui::BeginTable(
            "ObjectPaletteTable",
            4))
        {
            for (int i = 0;
                i < objectCount;
                ++i)
            {
                const char* name =
                    tileMap_->GetObjectTypeName(i);

                if (!name)
                {
                    continue;
                }

                ImGui::TableNextColumn();

                ImGui::PushID(i);

                if (ImGui::Selectable(
                    name,
                    selectedObjectIndex_ == i))
                {
                    selectedObjectIndex_ = i;
                }

                ImGui::PopID();
            }

            ImGui::EndTable();
        }
    }


    // ============================================================
    // Map Info
    // ============================================================

    void TileMapEditorWindow::DrawMapInfo()
    {
        ImGui::Text(
            "Map Size : %d x %d",
            tileMap_->GetWidth(),
            tileMap_->GetHeight());

        if (pendingMapWidth_ <= 0) pendingMapWidth_ = tileMap_->GetWidth();
        if (pendingMapHeight_ <= 0) pendingMapHeight_ = tileMap_->GetHeight();
        ImGui::InputInt("Map Width", &pendingMapWidth_);
        ImGui::InputInt("Map Height", &pendingMapHeight_);
        if (ImGui::Button("Apply Map Size")) {
            pendingMapWidth_ = (std::clamp)(pendingMapWidth_, 1, 4096);
            pendingMapHeight_ = (std::clamp)(pendingMapHeight_, 1, 4096);
            const bool unchanged = pendingMapWidth_ == tileMap_->GetWidth()
                && pendingMapHeight_ == tileMap_->GetHeight();
            mapResizeRejected_ = !unchanged
                && !tileMap_->SetMapSize(pendingMapWidth_, pendingMapHeight_);
        }
        if (mapResizeRejected_) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.25f, 1.0f),
                "Map is too large to allocate. Reduce width or height.");
        }

        const char* axisNames[] = { "Z axis (XY board)", "Y axis (XZ board)" };
        int axis = tileMap_->GetLayerAxis() == TileMap::LayerAxis::Y ? 1 : 0;
        if (ImGui::Combo("Layer Axis", &axis, axisNames, 2)) {
            tileMap_->SetLayerAxis(axis == 1 ? TileMap::LayerAxis::Y : TileMap::LayerAxis::Z);
        }
        int layerCount = tileMap_->GetLayerCount();
        if (ImGui::InputInt("Layer Count", &layerCount)) {
            layerCount = (std::clamp)(layerCount, 1, 256);
            const bool unchanged = layerCount == tileMap_->GetLayerCount();
            layerResizeRejected_ = !unchanged && !tileMap_->SetLayerCount(layerCount);
            currentLayer_ = (std::min)(currentLayer_, layerCount - 1);
        }
        if (layerResizeRejected_) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.25f, 1.0f),
                "Layer count exceeds the map allocation limit.");
        }
        ImGui::SliderInt("Editing Layer", &currentLayer_, 0, tileMap_->GetLayerCount() - 1);
        if (tileMap_->IsDirty()) {
            tileMap_->Save(mapFilePath_);
            tileMap_->ClearDirty();
        }

        ImGui::Text(
            "Tile Size : %.2f",
            tileMap_->GetTileSize());

        // --------------------------------------------------------
        // 選択中の情報
        // --------------------------------------------------------

        if (paletteMode_ ==
            PaletteMode::Tile)
        {
            ImGui::Text(
                "Selected Tile : %d",
                selectedTileIndex_);
        } else
        {
            const char* name =
                tileMap_->GetObjectTypeName(
                    selectedObjectIndex_);

            if (name)
            {
                ImGui::Text(
                    "Selected Object : %s",
                    name);
            }
        }

        // --------------------------------------------------------
        // Hover
        // --------------------------------------------------------

        if (hoverTileX_ >= 0 &&
            hoverTileY_ >= 0)
        {
            ImGui::Text(
                "Hover : (%d, %d)",
                hoverTileX_,
                hoverTileY_);
        }
    }

    void TileMapEditorWindow::DrawStageOverview()
    {
        ImGui::Text("Stage Overview");

        // --------------------------------------------------------
        // 固定サイズ
        // --------------------------------------------------------

        constexpr float overviewWidth = 300.0f;
        constexpr float overviewHeight = 180.0f;

        ImVec2 origin = ImGui::GetCursorScreenPos();

        ImGui::InvisibleButton(
            "StageOverview",
            ImVec2(overviewWidth, overviewHeight));

        ImDrawList* drawList = ImGui::GetWindowDrawList();

        ImVec2 min = origin;
        ImVec2 max =
        {
            origin.x + overviewWidth,
            origin.y + overviewHeight
        };

        // 背景
        drawList->AddRectFilled(
            min,
            max,
            IM_COL32(30, 30, 30, 255));

        // --------------------------------------------------------
        // TileMap全体を収める
        // --------------------------------------------------------

        const int mapWidth =
            tileMap_->GetWidth();

        const int mapHeight =
            tileMap_->GetHeight();

        const float tileSize =
            tileMap_->GetTileSize();

        const float mapWorldWidth =
            mapWidth * tileSize;

        const float mapWorldHeight =
            mapHeight * tileSize;

        // --------------------------------------------------------
        // ミニマップ内での縮尺
        // --------------------------------------------------------

        const float scaleX =
            overviewWidth / mapWorldWidth;

        const float scaleY =
            overviewHeight / mapWorldHeight;

        const float scale =
            (std::min)(scaleX, scaleY);

        // マップを中央に配置
        const float drawnWidth =
            mapWorldWidth * scale;

        const float drawnHeight =
            mapWorldHeight * scale;

        const float offsetX =
            (overviewWidth - drawnWidth) * 0.5f;

        const float offsetY =
            (overviewHeight - drawnHeight) * 0.5f;

        // --------------------------------------------------------
        // ワールド座標 → ミニマップ座標
        // --------------------------------------------------------

        auto WorldToMiniMap =
            [&](float x, float y)
            {
                return ImVec2(
                    origin.x +
                    offsetX +
                    x * scale,

                    origin.y +
                    offsetY +
                    (mapWorldHeight - y) * scale
                );
            };

        // --------------------------------------------------------
        // TileMap描画
        // --------------------------------------------------------

        for (int y = 0; y < mapHeight; ++y)
        {
            for (int x = 0; x < mapWidth; ++x)
            {
                const TileMap::Tile* tile =
                    tileMap_->GetTile(x, y, currentLayer_);

                if (!tile || !tile->active)
                {
                    continue;
                }

                const float worldMinX =
                    x * tileSize;

                const float worldMinY =
                    y * tileSize;

                const float worldMaxX =
                    worldMinX + tileSize;

                const float worldMaxY =
                    worldMinY + tileSize;

                ImVec2 p0 =
                    WorldToMiniMap(
                        worldMinX,
                        worldMaxY);

                ImVec2 p1 =
                    WorldToMiniMap(
                        worldMaxX,
                        worldMinY);

                drawList->AddRectFilled(
                    p0,
                    p1,
                    IM_COL32(100, 150, 100, 255));
            }
        }

        // --------------------------------------------------------
        // マップ外枠
        // --------------------------------------------------------

        drawList->AddRect(
            ImVec2(
                origin.x + offsetX,
                origin.y + offsetY),

            ImVec2(
                origin.x + offsetX + drawnWidth,
                origin.y + offsetY + drawnHeight),

            IM_COL32(180, 180, 180, 255));

        // --------------------------------------------------------
        // カメラ範囲
        // -------------------------------------------------------
        Vector2 cameraMin;
        Vector2 cameraMax;

        if (gameViewWindow_->GetVisibleWorldRect(
            cameraMin,
            cameraMax))
        {
            ImVec2 cameraP0 =
                WorldToMiniMap(
                    cameraMin.x,
                    cameraMax.y);

            ImVec2 cameraP1 =
                WorldToMiniMap(
                    cameraMax.x,
                    cameraMin.y);

            // ==========================================
            // 赤枠描画
            // ==========================================

            drawList->AddRect(
                cameraP0,
                cameraP1,
                IM_COL32(255, 0, 0, 255),
                0.0f,
                0,
                2.0f);
        }
    }


    void TileMapEditorWindow::SetDebugCamera(DebugCamera* debugCamera)
    {
        debugCamera_ = debugCamera;
    }
}

#endif
