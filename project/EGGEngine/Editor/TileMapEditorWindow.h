#pragma once

#ifdef EGG_EDITOR

#include "EGGEngine/Editor/EditorWindow.h"

namespace EGGEngine {

    class TileMap;
    class GameViewWindow;
    class DebugCamera;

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

        void SetDebugCamera(DebugCamera* debugCamera);

        void SetMapFilePath(const std::string& path) { mapFilePath_ = path; }

    private:

        enum class Tool
        {
            Select,
            Paint,
            Erase,
        };

        // パレットで何を選択しているか
        enum class PaletteMode
        {
            Tile,
            Object,
        };

    private:

        void DrawToolPanel();

        void DrawPalette();

        void DrawTilePalette();

        void DrawObjectPalette();

        void DrawMapInfo();

        // ステージ全体表示
        void DrawStageOverview();



    private:

        TileMap* tileMap_ = nullptr;

        GameViewWindow* gameViewWindow_ = nullptr;

        DebugCamera* debugCamera_ = nullptr;

        // 現在のツール
        Tool currentTool_ = Tool::Select;

        // 現在表示しているパレット
        PaletteMode paletteMode_ = PaletteMode::Tile;

        // 選択中の通常タイル
        int selectedTileIndex_ = 0;

        // 選択中の特殊オブジェクト
        int selectedObjectIndex_ = 0;

        bool showGrid_ = true;

        float brushSize_ = 1.0f;

        int hoverTileX_ = -1;
        int hoverTileY_ = -1;
        int currentLayer_ = 0;
        int pendingMapWidth_ = 0;
        int pendingMapHeight_ = 0;
        bool mapResizeRejected_ = false;
        bool layerResizeRejected_ = false;

        bool showStageOverview_ = true;

        bool isDraggingCamera_ = false;

        std::string mapFilePath_;

    };

}

#endif
