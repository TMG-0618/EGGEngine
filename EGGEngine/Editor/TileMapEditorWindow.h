#pragma once

#ifdef _DEBUG

#include "EGGEngine/Editor/EditorWindow.h"

namespace EGGEngine {

    class TileMap;

	class GameViewWindow;

    class TileMapEditorWindow : public EditorWindow
    {
    public:

        void Draw() override;

        void Update() override;

        const char* GetName() const override {
            return "Tile Map";
        }

        void SetTileMap(TileMap* tileMap) {
            tileMap_ = tileMap;
        }

        void SetGameViewWindow(
            GameViewWindow* gameView)
        {
            gameViewWindow_ = gameView;
        }


    private:

        enum class Tool
        {
            Select,
            Paint,
            Erase,
        };

    private:

        void DrawToolPanel();

        void DrawTilePalette();

        void DrawMapInfo();

    private:

        TileMap* tileMap_ = nullptr;

        GameViewWindow* gameViewWindow_ = nullptr;

        Tool currentTool_ = Tool::Select;

        int selectedTileIndex_ = 0;

        bool showGrid_ = true;

        float brushSize_ = 1.0f;

        int hoverTileX_ = -1;
        int hoverTileY_ = -1;
    };

}

#endif