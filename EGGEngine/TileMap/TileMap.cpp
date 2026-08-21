#include "TileMap.h"

#include <cmath>
#include <cassert>
#include <fstream>

#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Light/Light.h"
#include "EGGEngine/WorldTransform/WorldTransform.h"

#include <externals/nlohmann/json.hpp>

using json = nlohmann::json;

namespace EGGEngine {

    TileMap* TileMap::GetInstance()
    {
        static TileMap instance;
        return &instance;
    }

    void TileMap::Initialize(
        int width,
        int height,
        float tileSize)
    {
        width_ = width;
        height_ = height;
        tileSize_ = tileSize;

        tileModel_.reset(Model::Create());

        tiles_.clear();
        tiles_.resize(width_ * height_);

        for (int y = 0; y < height_; ++y)
        {
            for (int x = 0; x < width_; ++x)
            {
                Tile& tile = tiles_[GetIndex(x, y)];

                tile.active = false;
                tile.tileType = -1;
                tile.hasCollision = false;

                tile.position = GetTileWorldPosition(x, y);

                tile.worldTransform =
                    std::make_unique<WorldTransform>();

                tile.worldTransform->Initialize();

                tile.worldTransform->scale_ =
                {
                    tileSize_,
                    tileSize_,
                    tileSize_
                };

                tile.worldTransform->rotate_ =
                {
                    0.0f,
                    0.0f,
                    0.0f
                };

                tile.worldTransform->translate_ =
                    tile.position;

                tile.worldTransform->TransferMatrix();
            }
        }
    }


    void TileMap::Draw(
        const Camera& camera,
        const Light& light)
    {
        if (!tileModel_)
        {
            return;
        }

        for (int y = 0; y < height_; ++y)
        {
            for (int x = 0; x < width_; ++x)
            {
                Tile& tile = tiles_[GetIndex(x, y)];

                if (!tile.active)
                {
                    continue;
                }

                if (tile.tileType < 0)
                {
                    continue;
                }

                if (!tile.worldTransform)
                {
                    continue;
                }

                uint32_t textureHandle =
                    GetTileTextureHandle(tile.tileType);

                if (textureHandle == 0)
                {
                    continue;
                }

                tile.worldTransform->translate_ =
                    tile.position;

                tile.worldTransform->TransferMatrix();

                tileModel_->Draw(
                    *tile.worldTransform,
                    camera,
                    textureHandle,
                    light,
                    tileSize_ * 0.5f);
            }
        }
    }

    void TileMap::Finalize()
    {
        tiles_.clear();

        tileDefinitions_.clear();

        tileModel_.reset();
    }


    void TileMap::SetTile(
        int x,
        int y,
        int tileType)
    {
        if (!IsValidPosition(x, y))
        {
            return;
        }

        if (tileType < 0 ||
            tileType >=
            static_cast<int>(tileDefinitions_.size()))
        {
            return;
        }

        Tile& tile = tiles_[GetIndex(x, y)];

        tile.active = true;
        tile.tileType = tileType;

        tile.position =
            GetTileWorldPosition(x, y);

        dirty_ = true;

        if (tile.worldTransform)
        {
            tile.worldTransform->translate_ =
                tile.position;

            tile.worldTransform->TransferMatrix();
        }
    }

    void TileMap::RemoveTile(
        int x,
        int y)
    {
        if (!IsValidPosition(x, y)) {
            return;
        }

        Tile& tile = tiles_[GetIndex(x, y)];

        tile.active = false;
        tile.tileType = -1;
        tile.hasCollision = false;

        dirty_ = true;
    }


    TileMap::Tile* TileMap::GetTile(
        int x,
        int y)
    {
        if (!IsValidPosition(x, y)) {
            return nullptr;
        }

        return &tiles_[GetIndex(x, y)];
    }


    const TileMap::Tile* TileMap::GetTile(
        int x,
        int y) const
    {
        if (!IsValidPosition(x, y)) {
            return nullptr;
        }

        return &tiles_[GetIndex(x, y)];
    }


    bool TileMap::IsValidPosition(
        int x,
        int y) const
    {
        return
            x >= 0 &&
            x < width_ &&
            y >= 0 &&
            y < height_;
    }


    Vector3 TileMap::GetTileWorldPosition(
        int x,
        int y) const
    {
        return {
            (static_cast<float>(x) + 0.5f) * tileSize_,
            (static_cast<float>(y) + 0.5f) * tileSize_,
            0.0f
        };
    }


    bool TileMap::WorldToTile(
        const Vector3& worldPosition,
        int& outX,
        int& outY) const
    {
        outX = static_cast<int>(
            std::floor(worldPosition.x / tileSize_));

        outY = static_cast<int>(
            std::floor(worldPosition.y / tileSize_));

        return IsValidPosition(outX, outY);
    }


    int TileMap::GetIndex(
        int x,
        int y) const
    {
        assert(IsValidPosition(x, y));

        return y * width_ + x;
    }

    void TileMap::RegisterTileType(
        int tileType,
        uint32_t textureHandle)
    {
        if (tileType < 0)
        {
            return;
        }

        if (tileType >=
            static_cast<int>(tileDefinitions_.size()))
        {
            tileDefinitions_.resize(
                tileType + 1);
        }

        tileDefinitions_[tileType].textureHandle =
            textureHandle;
    }

    uint32_t TileMap::GetTileTextureHandle(
        int tileType) const
    {
        if (tileType < 0 ||
            tileType >=
            static_cast<int>(tileDefinitions_.size()))
        {
            return 0;
        }

        return tileDefinitions_[tileType].textureHandle;
    }

    void TileMap::Save(
        const std::string& filePath) const
    {
        json root;

        // マップ基本情報
        root["width"] = width_;
        root["height"] = height_;
        root["tileSize"] = tileSize_;

        // タイル
        root["tiles"] = json::array();

        for (int y = 0; y < height_; ++y)
        {
            for (int x = 0; x < width_; ++x)
            {
                const Tile& tile =
                    tiles_[GetIndex(x, y)];

                // 空のタイルは保存しない
                if (!tile.active)
                {
                    continue;
                }

                json tileData;

                tileData["x"] = x;
                tileData["y"] = y;
                tileData["tileType"] = tile.tileType;

                root["tiles"].push_back(tileData);
            }
        }

        std::ofstream file(filePath);

        if (!file.is_open())
        {
            return;
        }

        file << root.dump(4);
    }


    bool TileMap::Load(
        const std::string& filePath)
    {
        std::ifstream file(filePath);

        if (!file.is_open())
        {
            return false;
        }

        json root;

        try
        {
            file >> root;
        }
        catch (const json::parse_error&)
        {
            return false;
        }

        // ========================================
        // 保存データのマップ情報を確認
        // ========================================

        int width =
            root.value("width", 0);

        int height =
            root.value("height", 0);

        float tileSize =
            root.value("tileSize", 1.0f);

        if (width <= 0 ||
            height <= 0 ||
            tileSize <= 0.0f)
        {
            return false;
        }

        // 現在のTileMapとサイズが違うなら読み込まない
        if (width != width_ ||
            height != height_ ||
            tileSize != tileSize_)
        {
            return false;
        }

        // ========================================
        // 現在のタイルを全部消す
        // ========================================

        for (Tile& tile : tiles_)
        {
            tile.active = false;
            tile.tileType = -1;
            tile.hasCollision = false;
        }

        // ========================================
        // 保存されているタイルを復元
        // ========================================

        if (root.contains("tiles") &&
            root["tiles"].is_array())
        {
            for (const auto& tileData :
                root["tiles"])
            {
                int x =
                    tileData.value("x", -1);

                int y =
                    tileData.value("y", -1);

                int tileType =
                    tileData.value("tileType", -1);

                if (!IsValidPosition(x, y))
                {
                    continue;
                }

                // 登録されていないタイルタイプは無視
                if (tileType < 0 ||
                    tileType >=
                    static_cast<int>(
                        tileDefinitions_.size()))
                {
                    continue;
                }

                // SetTileを使う
                SetTile(x, y, tileType);
            }
        }

        dirty_ = false;

        return true;
  
    }

    bool TileMap::IsDirty() const
    {
        return dirty_;
    }

    void TileMap::ClearDirty()
    {
        dirty_ = false;
    }
}

