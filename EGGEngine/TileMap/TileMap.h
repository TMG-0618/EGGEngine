#pragma once

#include <vector>
#include <cstdint>
#include <memory>
#include <string>

#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Model/Model.h"
#include "EGGEngine/WorldTransform/WorldTransform.h"


namespace EGGEngine
{

    class Camera;
    class Light;

    class TileMap
    {
    public:

        static TileMap* GetInstance();

        struct Tile
        {
            bool active = false;

            int tileType = -1;

            bool hasCollision = false;

            Vector3 position{};

            std::unique_ptr<WorldTransform> worldTransform;
        };

        struct TileDefinition
        {
            uint32_t textureHandle = 0;
        };

        void Initialize(
            int width,
            int height,
            float tileSize);

        void Draw(
            const Camera& camera,
            const Light& light);

        void Finalize();

        void SetTile(
            int x,
            int y,
            int tileType);

        void RemoveTile(
            int x,
            int y);

        Tile* GetTile(
            int x,
            int y);

        const Tile* GetTile(
            int x,
            int y) const;

        bool IsValidPosition(
            int x,
            int y) const;

        Vector3 GetTileWorldPosition(
            int x,
            int y) const;

        bool WorldToTile(
            const Vector3& worldPosition,
            int& outX,
            int& outY) const;

        int GetIndex(
            int x,
            int y) const;

        int GetWidth() const {
            return width_;
        }

        int GetHeight() const {
            return height_;
        }

        float GetTileSize() const {
            return tileSize_;
        }

        void RegisterTileType(
            int tileType,
            uint32_t textureHandle);

        int GetTileTypeCount() const {
            return static_cast<int>(tileDefinitions_.size());
        }

        uint32_t GetTileTextureHandle(
            int tileType) const;
        TileMap() = default;
        ~TileMap() = default;

        void Save(const std::string& filePath) const;
        bool Load(const std::string& filePath);

        bool IsDirty() const;
        void ClearDirty();

    private:


        TileMap(const TileMap&) = delete;
        TileMap& operator=(const TileMap&) = delete;

    private:

        int width_ = 0;
        int height_ = 0;

        float tileSize_ = 1.0f;

        std::vector<Tile> tiles_;

        // タイル描画用のCubeモデル
        std::unique_ptr<Model> tileModel_;

        std::vector<TileDefinition> tileDefinitions_;

        bool dirty_ = false;
    };

}