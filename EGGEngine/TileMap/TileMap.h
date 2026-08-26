#pragma once

#include <vector>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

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

        // ============================================================
        // オブジェクトの種類
        // ============================================================

        enum class ObjectType
        {
            None = 0,
            Goal,
            DashRecovery,
            Spike,
            Checkpoint,

            Count
        };


        // ============================================================
        // タイル
        // ============================================================

        struct Tile
        {
            // --------------------------------------------------------
            // 地形
            // --------------------------------------------------------

            // 地形が存在するか
            bool active = false;

            // 地形の種類
            // -1なら地形なし
            int tileType = -1;

            // 地形の当たり判定を有効にするか
            bool hasCollision = false;


            // --------------------------------------------------------
            // オブジェクト
            // --------------------------------------------------------

            // このマスに配置されているオブジェクト
            ObjectType objectType = ObjectType::None;


            // --------------------------------------------------------
            // 共通
            // --------------------------------------------------------

            // タイルのワールド座標
            Vector3 position{};

            // 地形用Transform
            std::unique_ptr<WorldTransform> worldTransform;

            // オブジェクト用Transform
            std::unique_ptr<WorldTransform> objectWorldTransform;
        };


        // ============================================================
        // 地形定義
        // ============================================================

        struct TileDefinition
        {
            // 地形に貼るテクスチャ
            uint32_t textureHandle = 0;
        };


        // ============================================================
        // オブジェクト定義
        // ============================================================

        struct ObjectDefinition
        {
            ObjectType type = ObjectType::None;
            std::string name;
            std::unique_ptr<Model> model;
        };


        // ============================================================
        // コンストラクタ / デストラクタ
        // ============================================================

        TileMap() = default;
        ~TileMap() = default;

        TileMap(const TileMap&) = delete;
        TileMap& operator=(const TileMap&) = delete;


        // ============================================================
        // Singleton
        // ============================================================

        static TileMap* GetInstance();


        // ============================================================
        // 初期化
        // ============================================================

        void Initialize(
            int width,
            int height,
            float tileSize);


        // ============================================================
        // 描画
        // ============================================================

        void Draw(
            const Camera& camera,
            const Light& light);

        void Finalize();


        // ============================================================
        // 地形
        // ============================================================

        void SetTile(
            int x,
            int y,
            int tileType);

        void RemoveTile(
            int x,
            int y);


        // ============================================================
        // オブジェクト
        // ============================================================

        void SetObject(
            int x,
            int y,
            ObjectType objectType);

        void RemoveObject(
            int x,
            int y);

        ObjectType GetObjectType(
            int x,
            int y) const;


        // ============================================================
        // Tile取得
        // ============================================================

        Tile* GetTile(
            int x,
            int y);

        const Tile* GetTile(
            int x,
            int y) const;


        // ============================================================
        // 座標変換
        // ============================================================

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


        // ============================================================
        // マップ情報
        // ============================================================

        int GetWidth() const
        {
            return width_;
        }

        int GetHeight() const
        {
            return height_;
        }

        float GetTileSize() const
        {
            return tileSize_;
        }


        // ============================================================
        // 地形タイプ登録
        // ============================================================

        void RegisterTileType(
            int tileType,
            uint32_t textureHandle);

        int GetTileTypeCount() const
        {
            return static_cast<int>(
                tileDefinitions_.size());
        }

        uint32_t GetTileTextureHandle(
            int tileType) const;


        // ============================================================
        // オブジェクトタイプ登録
        // ============================================================

        void RegisterObjectType(
            ObjectType objectType,
            const std::string& name,
            std::unique_ptr<Model> model);

        int GetObjectTypeCount() const;

        const char* GetObjectTypeName(
            int index) const;

        ObjectType GetObjectTypeFromIndex(
            int index) const;

        const ObjectDefinition* GetObjectDefinition(
            ObjectType objectType) const;


        // ============================================================
        // Save / Load
        // ============================================================

        void Save(
            const std::string& filePath) const;

        bool Load(
            const std::string& filePath);


        // ============================================================
        // Dirty
        // ============================================================

        bool IsDirty() const;

        void ClearDirty();

        // ============================================================
        // ゴール判定
        // ============================================================

        bool IsGoal(
            const Vector3& worldPosition) const;

        // ============================================================
        // ダッシュオーブ
        // ============================================================

        bool TryConsumeDashRecovery(
            const Vector3& worldPosition);

        void RespawnDashRecoveries();

		//棘判定
        bool IsSpike(const Vector3& worldPosition) const;

		//チェックポイント判定
        bool IsCheckpoint(const Vector3& worldPosition) const;

    private:

        // ============================================================
        // 内部描画
        // ============================================================

        void DrawTile(
            Tile& tile,
            const Camera& camera,
            const Light& light);

        void DrawObject(
            Tile& tile,
            const Camera& camera,
            const Light& light);


        // ============================================================
        // マップ情報
        // ============================================================

        int width_ = 0;

        int height_ = 0;

        float tileSize_ = 1.0f;


        // ============================================================
        // タイル
        // ============================================================

        std::vector<Tile> tiles_;


        // ============================================================
        // 地形
        // ============================================================

        // 地形描画用Cubeモデル
        std::unique_ptr<Model> tileModel_;

        // 地形タイプ一覧
        std::vector<TileDefinition> tileDefinitions_;


        // ============================================================
        // オブジェクト
        // ============================================================

        // オブジェクトタイプ一覧
        std::vector<ObjectDefinition> objectDefinitions_;

        // ダッシュオーブの配置場所
        std::vector<std::pair<int, int>> dashRecoveryPositions_;

        // ============================================================
        // Save状態
        // ============================================================

        bool dirty_ = false;
    };

}