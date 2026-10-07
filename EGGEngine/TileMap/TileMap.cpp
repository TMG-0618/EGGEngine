#include "TileMap.h"

#include <cmath>
#include <algorithm>
#include <cassert>
#include <fstream>

#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Light/Light.h"
#include "EGGEngine/WorldTransform/WorldTransform.h"

#include <externals/nlohmann/json.hpp>

using json = nlohmann::json;

namespace EGGEngine
{

    // ============================================================
    // Singleton
    // ============================================================

    TileMap* TileMap::GetInstance()
    {
        static TileMap instance;
        return &instance;
    }


    // ============================================================
    // Initialize
    // ============================================================

    void TileMap::Initialize(
        int width,
        int height,
        float tileSize)
    {
        Initialize(width, height, 1, tileSize, LayerAxis::Z);
    }

    void TileMap::Initialize(int width, int height, int layerCount, float tileSize, LayerAxis layerAxis)
    {
        constexpr uint64_t kMaxTileCount = 262144;
        if (width <= 0 || height <= 0 || layerCount <= 0 || tileSize <= 0.0f
            || static_cast<uint64_t>(width) * height * layerCount > kMaxTileCount) return;
        width_ = width;
        height_ = height;
        layerCount_ = layerCount;
        layerAxis_ = layerAxis;
        tileSize_ = tileSize;

        // --------------------------------------------------------
        // 地形描画用モデル
        // --------------------------------------------------------

        tileModel_ = Model::Create();

        // --------------------------------------------------------
        // タイル生成
        // --------------------------------------------------------

        tiles_.clear();
        dashRecoveryPositions_.clear();
        tiles_.resize(static_cast<size_t>(width_) * height_ * layerCount_);

        for (int layer = 0; layer < layerCount_; ++layer)
        {
          for (int y = 0; y < height_; ++y)
          {
            for (int x = 0; x < width_; ++x)
            {
                Tile& tile =
                    tiles_[GetIndex(x, y, layer)];

                // ------------------------------------------------
                // 初期状態
                // ------------------------------------------------

                tile.active = false;
                tile.tileType = -1;
                tile.hasCollision = false;

                tile.objectType =
                    ObjectType::None;

                tile.position =
                    GetTileWorldPosition(x, y, layer);

                // ------------------------------------------------
                // 地形用Transform
                // ------------------------------------------------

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

                // ------------------------------------------------
                // オブジェクト用Transform
                // ------------------------------------------------

                tile.objectWorldTransform =
                    std::make_unique<WorldTransform>();

                tile.objectWorldTransform->Initialize();

                // オブジェクトは1x1x1
                tile.objectWorldTransform->scale_ =
                {
                    tileSize_,
                    tileSize_,
                    tileSize_
                };

                tile.objectWorldTransform->rotate_ =
                {
                    0.0f,
                    0.0f,
                    0.0f
                };

                tile.objectWorldTransform->translate_ =
                    tile.position;

                tile.objectWorldTransform->TransferMatrix();
            }
          }
        }

        dirty_ = false;
    }

    bool TileMap::SetLayerAxis(LayerAxis layerAxis)
    {
        if (layerAxis_ == layerAxis) return false;
        layerAxis_ = layerAxis;
        for (int layer = 0; layer < layerCount_; ++layer) {
            for (int y = 0; y < height_; ++y) {
                for (int x = 0; x < width_; ++x) {
                    Tile& tile = tiles_[GetIndex(x, y, layer)];
                    tile.position = GetTileWorldPosition(x, y, layer);
                    if (tile.worldTransform) {
                        tile.worldTransform->translate_ = tile.position;
                        tile.worldTransform->TransferMatrix();
                    }
                    if (tile.objectWorldTransform) {
                        tile.objectWorldTransform->translate_ = tile.position;
                        tile.objectWorldTransform->TransferMatrix();
                    }
                }
            }
        }
        dirty_ = true;
        return true;
    }

    bool TileMap::SetLayerCount(int layerCount)
    {
        constexpr uint64_t kMaxTileCount = 262144;
        if (layerCount <= 0 || layerCount == layerCount_) return false;
        if (static_cast<uint64_t>(width_) * height_ * layerCount > kMaxTileCount) return false;
        const int oldLayerCount = layerCount_;
        layerCount_ = layerCount;
        tiles_.resize(static_cast<size_t>(width_) * height_ * layerCount_);
        for (int layer = 0; layer < layerCount_; ++layer) {
            for (int y = 0; y < height_; ++y) {
                for (int x = 0; x < width_; ++x) {
                    Tile& tile = tiles_[GetIndex(x, y, layer)];
                    if (layer >= oldLayerCount) {
                        tile.worldTransform = std::make_unique<WorldTransform>();
                        tile.worldTransform->Initialize();
                        tile.worldTransform->scale_ = { tileSize_, tileSize_, tileSize_ };
                        tile.objectWorldTransform = std::make_unique<WorldTransform>();
                        tile.objectWorldTransform->Initialize();
                        tile.objectWorldTransform->scale_ = { tileSize_, tileSize_, tileSize_ };
                    }
                    tile.position = GetTileWorldPosition(x, y, layer);
                    if (tile.worldTransform) {
                        tile.worldTransform->translate_ = tile.position;
                        tile.worldTransform->TransferMatrix();
                    }
                    if (tile.objectWorldTransform) {
                        tile.objectWorldTransform->translate_ = tile.position;
                        tile.objectWorldTransform->TransferMatrix();
                    }
                }
            }
        }
        dashRecoveryPositions_.erase(std::remove_if(dashRecoveryPositions_.begin(), dashRecoveryPositions_.end(),
            [layerCount](const DashRecoveryPosition& p) { return p.layer >= layerCount; }), dashRecoveryPositions_.end());
        dirty_ = true;
        return true;
    }

    bool TileMap::SetMapSize(int width, int height)
    {
        constexpr uint64_t kMaxTileCount = 262144;
        if (width <= 0 || height <= 0 || (width == width_ && height == height_)) return false;
        const uint64_t newTileCount = static_cast<uint64_t>(width) * height * layerCount_;
        if (newTileCount > kMaxTileCount) return false;

        const int oldWidth = width_;
        const int oldHeight = height_;
        std::vector<Tile> resized(static_cast<size_t>(newTileCount));
        width_ = width;
        height_ = height;

        for (int layer = 0; layer < layerCount_; ++layer) {
            for (int y = 0; y < height_; ++y) {
                for (int x = 0; x < width_; ++x) {
                    Tile& tile = resized[GetIndex(x, y, layer)];
                    if (x < oldWidth && y < oldHeight) {
                        tile = std::move(tiles_[layer * oldWidth * oldHeight + y * oldWidth + x]);
                    } else {
                        tile.worldTransform = std::make_unique<WorldTransform>();
                        tile.worldTransform->Initialize();
                        tile.worldTransform->scale_ = { tileSize_, tileSize_, tileSize_ };
                        tile.objectWorldTransform = std::make_unique<WorldTransform>();
                        tile.objectWorldTransform->Initialize();
                        tile.objectWorldTransform->scale_ = { tileSize_, tileSize_, tileSize_ };
                    }
                    tile.position = GetTileWorldPosition(x, y, layer);
                    if (tile.worldTransform) {
                        tile.worldTransform->translate_ = tile.position;
                        tile.worldTransform->TransferMatrix();
                    }
                    if (tile.objectWorldTransform) {
                        tile.objectWorldTransform->translate_ = tile.position;
                        tile.objectWorldTransform->TransferMatrix();
                    }
                }
            }
        }
        tiles_ = std::move(resized);
        dashRecoveryPositions_.erase(std::remove_if(dashRecoveryPositions_.begin(), dashRecoveryPositions_.end(),
            [width, height](const DashRecoveryPosition& p) { return p.x >= width || p.y >= height; }), dashRecoveryPositions_.end());
        dirty_ = true;
        return true;
    }


    // ============================================================
    // Draw
    // ============================================================

    void TileMap::Draw(
        const Camera& camera,
        const Light& light)
    {
        if (!tileModel_)
        {
            return;
        }

        for (int layer = 0; layer < layerCount_; ++layer)
        {
          for (int y = 0; y < height_; ++y)
          {
            for (int x = 0; x < width_; ++x)
            {
                Tile& tile =
                    tiles_[GetIndex(x, y, layer)];

                // ------------------------------------------------
                // 地形
                // ------------------------------------------------

                if (tile.active)
                {
                    DrawTile(
                        tile,
                        camera,
                        light);
                }

                // ------------------------------------------------
                // オブジェクト
                // ------------------------------------------------

                if (tile.objectType != ObjectType::None)
                {
                    DrawObject(
                        tile,
                        camera,
                        light);
                }
            }
          }
        }
    }


    // ============================================================
    // DrawTile
    // ============================================================

    void TileMap::DrawTile(
        Tile& tile,
        const Camera& camera,
        const Light& light)
    {
        if (!tileModel_)
        {
            return;
        }

        if (tile.tileType < 0)
        {
            return;
        }

        uint32_t textureHandle =
            GetTileTextureHandle(tile.tileType);

        if (textureHandle == 0)
        {
            return;
        }

        if (!tile.worldTransform)
        {
            return;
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


    // ============================================================
    // DrawObject
    // ============================================================

    void TileMap::DrawObject(
        Tile& tile,
        const Camera& camera,
        const Light& light)
    {
        if (tile.objectType == ObjectType::None)
        {
            return;
        }

        const ObjectDefinition* definition =
            GetObjectDefinition(tile.objectType);

        if (!definition)
        {
            return;
        }

        if (!definition->model)
        {
            return;
        }

        if (!tile.objectWorldTransform)
        {
            return;
        }

        // --------------------------------------------------------
        // オブジェクトの位置
        // --------------------------------------------------------

        tile.objectWorldTransform->translate_ =
            tile.position;

        tile.objectWorldTransform->TransferMatrix();

        // --------------------------------------------------------
        // 描画
        // --------------------------------------------------------

        definition->model->Draw(
            *tile.objectWorldTransform,
            camera,
            light);
    }


    // ============================================================
    // Finalize
    // ============================================================

    void TileMap::Finalize()
    {
        tiles_.clear();

        tileDefinitions_.clear();

        objectDefinitions_.clear();

        tileModel_.reset();

        width_ = 0;
        height_ = 0;
        layerCount_ = 1;
        layerAxis_ = LayerAxis::Z;
        tileSize_ = 1.0f;
        dashRecoveryPositions_.clear();

        dirty_ = false;
    }


    // ============================================================
    // SetTile
    // ============================================================

    void TileMap::SetTile(
        int x,
        int y,
        int tileType)
    {
        SetTile(x, y, 0, tileType);
    }

    void TileMap::SetTile(int x, int y, int layer, int tileType)
    {
        if (!IsValidPosition(x, y, layer))
        {
            return;
        }

        if (tileType < 0 ||
            tileType >=
            static_cast<int>(
                tileDefinitions_.size()))
        {
            return;
        }

        Tile& tile =
            tiles_[GetIndex(x, y, layer)];

        tile.active = true;

        tile.tileType =
            tileType;

        // 現状は地形を配置したら
        // 当たり判定あり
        tile.hasCollision = true;

        tile.position =
            GetTileWorldPosition(x, y, layer);

        // --------------------------------------------------------
        // Transform更新
        // --------------------------------------------------------

        if (tile.worldTransform)
        {
            tile.worldTransform->translate_ =
                tile.position;

            tile.worldTransform->TransferMatrix();
        }

        dirty_ = true;
    }


    // ============================================================
    // RemoveTile
    // ============================================================

    void TileMap::RemoveTile(
        int x,
        int y)
    {
        RemoveTile(x, y, 0);
    }

    void TileMap::RemoveTile(int x, int y, int layer)
    {
        if (!IsValidPosition(x, y, layer))
        {
            return;
        }

        Tile& tile =
            tiles_[GetIndex(x, y, layer)];

        tile.active = false;

        tile.tileType = -1;

        tile.hasCollision = false;

        dirty_ = true;
    }


    // ============================================================
    // SetObject
    // ============================================================

    void TileMap::SetObject(
        int x,
        int y,
        ObjectType objectType)
    {
        SetObject(x, y, 0, objectType);
    }

    void TileMap::SetObject(int x, int y, int layer, ObjectType objectType)
    {
        if (!IsValidPosition(x, y, layer))
        {
            return;
        }

        if (objectType == ObjectType::None)
        {
            RemoveObject(x, y, layer);
            return;
        }

        if (!GetObjectDefinition(objectType))
        {
            return;
        }

        Tile& tile =
            tiles_[GetIndex(x, y, layer)];

        tile.objectType =
            objectType;

        tile.position =
            GetTileWorldPosition(x, y, layer);

        // --------------------------------------------------------
        // ダッシュオーブなら配置場所を記憶
        // --------------------------------------------------------

        if (objectType == ObjectType::DashRecovery)
        {
            bool alreadyExists = false;

            for (const auto& position :
                dashRecoveryPositions_)
            {
                if (position.x == x && position.y == y && position.layer == layer)
                {
                    alreadyExists = true;
                    break;
                }
            }

            if (!alreadyExists)
            {
                dashRecoveryPositions_.push_back({ x, y, layer });
            }
        }

        // --------------------------------------------------------
        // Transform更新
        // --------------------------------------------------------

        if (tile.objectWorldTransform)
        {
            tile.objectWorldTransform->translate_ =
                tile.position;

            tile.objectWorldTransform->scale_ =
            {
                tileSize_,
                tileSize_,
                tileSize_
            };

            tile.objectWorldTransform->TransferMatrix();
        }

        dirty_ = true;
    }


    // ============================================================
    // RemoveObject
    // ============================================================

    void TileMap::RemoveObject(
        int x,
        int y)
    {
        RemoveObject(x, y, 0);
    }

    void TileMap::RemoveObject(int x, int y, int layer)
    {
        if (!IsValidPosition(x, y, layer))
        {
            return;
        }

        Tile& tile =
            tiles_[GetIndex(x, y, layer)];

        tile.objectType =
            ObjectType::None;

        dirty_ = true;
    }


    // ============================================================
    // GetObjectType
    // ============================================================

    TileMap::ObjectType TileMap::GetObjectType(
        int x,
        int y) const
    {
        return GetObjectType(x, y, 0);
    }

    TileMap::ObjectType TileMap::GetObjectType(int x, int y, int layer) const
    {
        if (!IsValidPosition(x, y, layer))
        {
            return ObjectType::None;
        }

        return tiles_[GetIndex(x, y, layer)].objectType;
    }


    // ============================================================
    // GetTile
    // ============================================================

    TileMap::Tile* TileMap::GetTile(
        int x,
        int y)
    {
        return GetTile(x, y, 0);
    }

    TileMap::Tile* TileMap::GetTile(int x, int y, int layer)
    {
        if (!IsValidPosition(x, y, layer))
        {
            return nullptr;
        }

        return &tiles_[GetIndex(x, y, layer)];
    }


    const TileMap::Tile* TileMap::GetTile(
        int x,
        int y) const
    {
        return GetTile(x, y, 0);
    }

    const TileMap::Tile* TileMap::GetTile(int x, int y, int layer) const
    {
        if (!IsValidPosition(x, y, layer))
        {
            return nullptr;
        }

        return &tiles_[GetIndex(x, y, layer)];
    }


    // ============================================================
    // IsValidPosition
    // ============================================================

    bool TileMap::IsValidPosition(
        int x,
        int y) const
    {
        return IsValidPosition(x, y, 0);
    }

    bool TileMap::IsValidPosition(int x, int y, int layer) const
    {
        return
            x >= 0 &&
            x < width_ &&
            y >= 0 && y < height_ &&
            layer >= 0 && layer < layerCount_;
    }

    bool TileMap::IntersectsSolidTiles(const Vector3& center, const Vector3& halfExtents) const
    {
        if (tileSize_ <= 0.0f || halfExtents.x < 0.0f || halfExtents.y < 0.0f || halfExtents.z < 0.0f) return false;
        constexpr float epsilon = 0.00001f;
        const bool layersOnZ = layerAxis_ == LayerAxis::Z;
        const float secondCenter = layersOnZ ? center.y : center.z;
        const float secondHalf = layersOnZ ? halfExtents.y : halfExtents.z;
        const float layerCenter = layersOnZ ? center.z : center.y;
        const float layerHalf = layersOnZ ? halfExtents.z : halfExtents.y;

        const int minX = (std::max)(0, static_cast<int>(std::floor((center.x - halfExtents.x + epsilon) / tileSize_)));
        const int maxX = (std::min)(width_ - 1, static_cast<int>(std::floor((center.x + halfExtents.x - epsilon) / tileSize_)));
        const int minSecond = (std::max)(0, static_cast<int>(std::floor((secondCenter - secondHalf + epsilon) / tileSize_)));
        const int maxSecond = (std::min)(height_ - 1, static_cast<int>(std::floor((secondCenter + secondHalf - epsilon) / tileSize_)));
        const int minLayer = (std::max)(0, static_cast<int>(std::ceil((layerCenter - layerHalf - tileSize_ * 0.5f - epsilon) / tileSize_)));
        const int maxLayer = (std::min)(layerCount_ - 1, static_cast<int>(std::floor((layerCenter + layerHalf + tileSize_ * 0.5f + epsilon) / tileSize_)));

        for (int layer = minLayer; layer <= maxLayer; ++layer) {
            for (int second = minSecond; second <= maxSecond; ++second) {
                for (int x = minX; x <= maxX; ++x) {
                    const Tile* tile = &tiles_[GetIndex(x, second, layer)];
                    if (tile->active && tile->hasCollision) return true;
                }
            }
        }
        return false;
    }


    // ============================================================
    // GetTileWorldPosition
    // ============================================================

    Vector3 TileMap::GetTileWorldPosition(
        int x,
        int y) const
    {
        return GetTileWorldPosition(x, y, 0);
    }

    Vector3 TileMap::GetTileWorldPosition(int x, int y, int layer) const
    {
        const float planeX = (static_cast<float>(x) + 0.5f) * tileSize_;
        const float planeY = (static_cast<float>(y) + 0.5f) * tileSize_;
        const float layerOffset = static_cast<float>(layer) * tileSize_;
        return layerAxis_ == LayerAxis::Y
            ? Vector3{ planeX, layerOffset, planeY }
            : Vector3{ planeX, planeY, layerOffset };
    }


    // ============================================================
    // WorldToTile
    // ============================================================

    bool TileMap::WorldToTile(
        const Vector3& worldPosition,
        int& outX,
        int& outY) const
    {
        return WorldToTile(worldPosition, 0, outX, outY);
    }

    bool TileMap::WorldToTile(const Vector3& worldPosition, int layer, int& outX, int& outY) const
    {
        outX =
            static_cast<int>(
                std::floor(
                    worldPosition.x /
                    tileSize_));

        outY =
            static_cast<int>(
                std::floor(
                    (layerAxis_ == LayerAxis::Y ? worldPosition.z : worldPosition.y) /
                    tileSize_));

        return IsValidPosition(outX, outY, layer);
    }


    // ============================================================
    // GetIndex
    // ============================================================

    int TileMap::GetIndex(
        int x,
        int y) const
    {
        return GetIndex(x, y, 0);
    }

    int TileMap::GetIndex(int x, int y, int layer) const
    {
        assert(
            IsValidPosition(x, y, layer));

        return layer * width_ * height_ + y * width_ + x;
    }


    // ============================================================
    // RegisterTileType
    // ============================================================

    void TileMap::RegisterTileType(
        int tileType,
        uint32_t textureHandle)
    {
        if (tileType < 0)
        {
            return;
        }

        if (tileType >=
            static_cast<int>(
                tileDefinitions_.size()))
        {
            tileDefinitions_.resize(
                tileType + 1);
        }

        tileDefinitions_[tileType].textureHandle =
            textureHandle;
    }


    // ============================================================
    // GetTileTextureHandle
    // ============================================================

    uint32_t TileMap::GetTileTextureHandle(
        int tileType) const
    {
        if (tileType < 0 ||
            tileType >=
            static_cast<int>(
                tileDefinitions_.size()))
        {
            return 0;
        }

        return
            tileDefinitions_[tileType]
            .textureHandle;
    }


    // ============================================================
    // RegisterObjectType
    // ============================================================
    void TileMap::RegisterObjectType(
        ObjectType objectType,
        const std::string& name,
        std::unique_ptr<Model> model)
    {
        // None / Count は登録しない
        if (objectType == ObjectType::None ||
            objectType == ObjectType::Count)
        {
            return;
        }

        const size_t index =
            static_cast<size_t>(objectType);

        // ObjectTypeの番号をそのまま添字として使えるようにする
        if (objectDefinitions_.size() <= index)
        {
            objectDefinitions_.resize(index + 1);
        }

        // 登録
        objectDefinitions_[index].type = objectType;
        objectDefinitions_[index].name = name;
        objectDefinitions_[index].model = std::move(model);
    }

    // ============================================================
    // GetObjectTypeCount
    // ============================================================

    int TileMap::GetObjectTypeCount() const
    {
        int count = 0;

        for (const ObjectDefinition& definition :
            objectDefinitions_)
        {
            if (definition.type != ObjectType::None)
            {
                ++count;
            }
        }

        return count;
    }


    // ============================================================
    // GetObjectTypeName
    // ============================================================

    const char* TileMap::GetObjectTypeName(
        int index) const
    {
        if (index < 0)
        {
            return "";
        }

        int currentIndex = 0;

        for (const ObjectDefinition& definition :
            objectDefinitions_)
        {
            if (definition.type ==
                ObjectType::None)
            {
                continue;
            }

            if (currentIndex == index)
            {
                return definition.name.c_str();
            }

            ++currentIndex;
        }

        return "";
    }


    // ============================================================
    // GetObjectTypeFromIndex
    // ============================================================

    TileMap::ObjectType
        TileMap::GetObjectTypeFromIndex(
            int index) const
    {
        if (index < 0)
        {
            return ObjectType::None;
        }

        int currentIndex = 0;

        for (const ObjectDefinition& definition :
            objectDefinitions_)
        {
            if (definition.type ==
                ObjectType::None)
            {
                continue;
            }

            if (currentIndex == index)
            {
                return definition.type;
            }

            ++currentIndex;
        }

        return ObjectType::None;
    }


    // ============================================================
    // GetObjectDefinition
    // ============================================================

    const TileMap::ObjectDefinition*
        TileMap::GetObjectDefinition(
            ObjectType objectType) const
    {
        if (objectType == ObjectType::None ||
            objectType == ObjectType::Count)
        {
            return nullptr;
        }

        const int index =
            static_cast<int>(objectType);

        if (index < 0 ||
            index >=
            static_cast<int>(
                objectDefinitions_.size()))
        {
            return nullptr;
        }

        const ObjectDefinition& definition =
            objectDefinitions_[index];

        if (definition.type != objectType)
        {
            return nullptr;
        }

        return &definition;
    }


    // ============================================================
    // Save
    // ============================================================

    void TileMap::Save(
        const std::string& filePath) const
    {
        json root;

        // --------------------------------------------------------
        // マップ基本情報
        // --------------------------------------------------------

        root["width"] =
            width_;

        root["height"] =
            height_;

        root["layerCount"] = layerCount_;
        root["layerAxis"] = layerAxis_ == LayerAxis::Y ? "Y" : "Z";

        root["tileSize"] =
            tileSize_;


        // --------------------------------------------------------
        // 地形
        // --------------------------------------------------------

        root["tiles"] =
            json::array();

        for (int layer = 0; layer < layerCount_; ++layer)
        {
          for (int y = 0; y < height_; ++y)
          {
            for (int x = 0; x < width_; ++x)
            {
                const Tile& tile =
                    tiles_[GetIndex(x, y, layer)];

                if (!tile.active)
                {
                    continue;
                }

                json tileData;

                tileData["x"] =
                    x;

                tileData["y"] =
                    y;
                tileData["layer"] = layer;

                tileData["tileType"] =
                    tile.tileType;

                tileData["hasCollision"] =
                    tile.hasCollision;

                root["tiles"].push_back(
                    tileData);
            }
          }
        }


        // --------------------------------------------------------
        // オブジェクト
        // --------------------------------------------------------

        root["objects"] =
            json::array();

        for (int layer = 0; layer < layerCount_; ++layer)
        {
          for (int y = 0; y < height_; ++y)
          {
            for (int x = 0; x < width_; ++x)
            {
                const Tile& tile =
                    tiles_[GetIndex(x, y, layer)];

                if (tile.objectType ==
                    ObjectType::None)
                {
                    continue;
                }

                json objectData;

                objectData["x"] =
                    x;

                objectData["y"] =
                    y;
                objectData["layer"] = layer;

                objectData["objectType"] =
                    static_cast<int>(
                        tile.objectType);

                root["objects"].push_back(
                    objectData);
            }
          }
        }


        // --------------------------------------------------------
        // ファイル保存
        // --------------------------------------------------------

        std::ofstream file(
            filePath);

        if (!file.is_open())
        {
            return;
        }

        file << root.dump(4);
    }


    // ============================================================
    // Load
    // ============================================================

    bool TileMap::Load(
        const std::string& filePath)
    {
        std::ifstream file(
            filePath);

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


        // --------------------------------------------------------
        // マップ情報
        // --------------------------------------------------------

        int width =
            root.value(
                "width",
                0);

        int height =
            root.value(
                "height",
                0);

        const int layerCount = root.value("layerCount", 1);
        const std::string layerAxisName = root.value("layerAxis", std::string("Z"));
        const LayerAxis layerAxis = layerAxisName == "Y" ? LayerAxis::Y : LayerAxis::Z;

        float tileSize =
            root.value(
                "tileSize",
                1.0f);

        if (width <= 0 ||
            height <= 0 || layerCount <= 0 ||
            tileSize <= 0.0f)
        {
            return false;
        }


        // --------------------------------------------------------
        // 現在のマップとサイズが違う場合
        // --------------------------------------------------------

        if (tileSize != tileSize_) return false;
        if ((width != width_ || height != height_) && !SetMapSize(width, height)) return false;

        if (layerCount != layerCount_) SetLayerCount(layerCount);
        if (layerAxis != layerAxis_) SetLayerAxis(layerAxis);


        // --------------------------------------------------------
        // 現在の配置を全消去
        // --------------------------------------------------------

        for (Tile& tile : tiles_)
        {
            tile.active = false;

            tile.tileType = -1;

            tile.hasCollision = false;

            tile.objectType =
                ObjectType::None;
        }
        dashRecoveryPositions_.clear();


        // --------------------------------------------------------
        // 地形復元
        // --------------------------------------------------------

        if (root.contains("tiles") &&
            root["tiles"].is_array())
        {
            for (const auto& tileData :
                root["tiles"])
            {
                int x =
                    tileData.value(
                        "x",
                        -1);

                int y =
                    tileData.value(
                        "y",
                        -1);

                int layer = tileData.value("layer", 0);

                int tileType =
                    tileData.value(
                        "tileType",
                        -1);

                bool hasCollision =
                    tileData.value(
                        "hasCollision",
                        true);

                if (!IsValidPosition(
                    x,
                    y, layer))
                {
                    continue;
                }

                if (tileType < 0 ||
                    tileType >=
                    static_cast<int>(
                        tileDefinitions_.size()))
                {
                    continue;
                }

                Tile& tile =
                    tiles_[GetIndex(x, y, layer)];

                tile.active = true;

                tile.tileType =
                    tileType;

                tile.hasCollision =
                    hasCollision;

                tile.position =
                    GetTileWorldPosition(
                        x,
                        y, layer);

                if (tile.worldTransform)
                {
                    tile.worldTransform->translate_ =
                        tile.position;

                    tile.worldTransform->TransferMatrix();
                }
            }
        }


        // --------------------------------------------------------
        // オブジェクト復元
        // --------------------------------------------------------

        if (root.contains("objects") &&
            root["objects"].is_array())
        {
            for (const auto& objectData :
                root["objects"])
            {
                int x =
                    objectData.value(
                        "x",
                        -1);

                int y =
                    objectData.value(
                        "y",
                        -1);

                int layer = objectData.value("layer", 0);

                int objectTypeValue =
                    objectData.value(
                        "objectType",
                        0);

                if (!IsValidPosition(
                    x,
                    y, layer))
                {
                    continue;
                }

                if (objectTypeValue <=
                    static_cast<int>(
                        ObjectType::None) ||
                    objectTypeValue >=
                    static_cast<int>(
                        ObjectType::Count))
                {
                    continue;
                }

                ObjectType objectType =
                    static_cast<ObjectType>(
                        objectTypeValue);

                // 登録されていないオブジェクトは無視
                if (!GetObjectDefinition(
                    objectType))
                {
                    continue;
                }

                Tile& tile =
                    tiles_[GetIndex(x, y, layer)];

                tile.objectType =
                    objectType;

                tile.position =
                    GetTileWorldPosition(
                        x,
                        y, layer);

                if (objectType == ObjectType::DashRecovery) dashRecoveryPositions_.push_back({ x, y, layer });

                if (tile.objectWorldTransform)
                {
                    tile.objectWorldTransform->translate_ =
                        tile.position;

                    tile.objectWorldTransform->scale_ =
                    {
                        tileSize_,
                        tileSize_,
                        tileSize_
                    };

                    tile.objectWorldTransform->TransferMatrix();
                }
            }
        }


        // --------------------------------------------------------
        // Load直後は未変更
        // --------------------------------------------------------

        dirty_ = false;

        return true;
    }


    // ============================================================
    // IsDirty
    // ============================================================

    bool TileMap::IsDirty() const
    {
        return dirty_;
    }


    // ============================================================
    // ClearDirty
    // ============================================================

    void TileMap::ClearDirty()
    {
        dirty_ = false;
    }

    // ============================================================
    // IsGoal
    // ============================================================
    
    bool TileMap::IsGoal(const Vector3& worldPosition) const
    {
        return IsGoal(worldPosition, 0);
    }

    bool TileMap::IsGoal(const Vector3& worldPosition, int layer) const
    {
        int tileX;
        int tileY;

        // プレイヤーのワールド座標をタイル座標へ変換
        if (!WorldToTile(
            worldPosition, layer,
            tileX,
            tileY))
        {
            return false;
        }

        // そのマスを取得
        const Tile* tile =
            GetTile(tileX, tileY, layer);

        if (!tile)
        {
            return false;
        }

        // ゴールなら true
        return tile->objectType ==
            ObjectType::Goal;
    }

    // ============================================================
    // TryConsumeDashRecovery
    // ============================================================

    bool TileMap::TryConsumeDashRecovery(const Vector3& worldPosition)
    {
        return TryConsumeDashRecovery(worldPosition, 0);
    }

    bool TileMap::TryConsumeDashRecovery(const Vector3& worldPosition, int layer)
    {
        int tileX;
        int tileY;

        if (!WorldToTile(
            worldPosition, layer,
            tileX,
            tileY))
        {
            return false;
        }

        Tile& tile =
            tiles_[GetIndex(tileX, tileY, layer)];

        if (tile.objectType !=
            ObjectType::DashRecovery)
        {
            return false;
        }

        // オーブを消す
        tile.objectType =
            ObjectType::None;

        dirty_ = true;

        return true;
    }

    // ============================================================
    // RespawnDashRecoveries
    // ============================================================

    void TileMap::RespawnDashRecoveries()
    {
        for (const auto& position :
            dashRecoveryPositions_)
        {
            int x = position.x;
            int y = position.y;
            int layer = position.layer;

            if (!IsValidPosition(x, y, layer))
            {
                continue;
            }

            Tile& tile =
                tiles_[GetIndex(x, y, layer)];

            tile.objectType =
                ObjectType::DashRecovery;

            tile.position =
                GetTileWorldPosition(x, y, layer);

            if (tile.objectWorldTransform)
            {
                tile.objectWorldTransform->translate_ =
                    tile.position;

                tile.objectWorldTransform->scale_ =
                {
                    tileSize_,
                    tileSize_,
                    tileSize_
                };

                tile.objectWorldTransform->TransferMatrix();
            }
        }

        dirty_ = true;
    }

    bool TileMap::IsSpike(const Vector3& worldPosition) const
    {
        return IsSpike(worldPosition, 0);
    }

    bool TileMap::IsSpike(const Vector3& worldPosition, int layer) const
    {
        int tileX;
        int tileY;

        if (!WorldToTile(
            worldPosition, layer,
            tileX,
            tileY))
        {
            return false;
        }

        const Tile* tile =
            GetTile(tileX, tileY, layer);

        if (!tile)
        {
            return false;
        }

        return tile->objectType ==
            ObjectType::Spike;
    }

    bool TileMap::IsCheckpoint(const Vector3& worldPosition) const
    {
        return IsCheckpoint(worldPosition, 0);
    }

    bool TileMap::IsCheckpoint(const Vector3& worldPosition, int layer) const
    {
        int tileX;
        int tileY;

        if (!WorldToTile(
            worldPosition, layer,
            tileX,
            tileY))
        {
            return false;
        }

        const Tile* tile =
            GetTile(tileX, tileY, layer);

        if (!tile)
        {
            return false;
        }

        return tile->objectType ==
            ObjectType::Checkpoint;
    }

}
