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

        // 盤面をX-Y平面に置いてZをレイヤーにするか、X-Z平面に置いてYをレイヤーにするか。
        enum class LayerAxis { Z, Y };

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

        // height は盤面の2軸目、layerCount は積層数。既存の3引数版はZレイヤー1枚。
        void Initialize(int width, int height, int layerCount, float tileSize, LayerAxis layerAxis = LayerAxis::Z);
        bool SetLayerAxis(LayerAxis layerAxis);
        bool SetLayerCount(int layerCount);
        bool SetMapSize(int width, int height);
        LayerAxis GetLayerAxis() const { return layerAxis_; }
        int GetLayerCount() const { return layerCount_; }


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
        void SetTile(int x, int y, int layer, int tileType);

        void RemoveTile(
            int x,
            int y);
        void RemoveTile(int x, int y, int layer);


        // ============================================================
        // オブジェクト
        // ============================================================

        void SetObject(
            int x,
            int y,
            ObjectType objectType);
        void SetObject(int x, int y, int layer, ObjectType objectType);

        void RemoveObject(
            int x,
            int y);
        void RemoveObject(int x, int y, int layer);

        ObjectType GetObjectType(
            int x,
            int y) const;
        ObjectType GetObjectType(int x, int y, int layer) const;


        // ============================================================
        // Tile取得
        // ============================================================

        Tile* GetTile(
            int x,
            int y);

        const Tile* GetTile(
            int x,
            int y) const;
        Tile* GetTile(int x, int y, int layer);
        const Tile* GetTile(int x, int y, int layer) const;


        // ============================================================
        // 座標変換
        // ============================================================

        bool IsValidPosition(
            int x,
            int y) const;
        bool IsValidPosition(int x, int y, int layer) const;
        bool IntersectsSolidTiles(const Vector3& center, const Vector3& halfExtents) const;

        Vector3 GetTileWorldPosition(
            int x,
            int y) const;
        Vector3 GetTileWorldPosition(int x, int y, int layer) const;

        bool WorldToTile(
            const Vector3& worldPosition,
            int& outX,
            int& outY) const;
        bool WorldToTile(const Vector3& worldPosition, int layer, int& outX, int& outY) const;

        int GetIndex(
            int x,
            int y) const;
        int GetIndex(int x, int y, int layer) const;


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
        bool IsGoal(const Vector3& worldPosition, int layer) const;

        // ============================================================
        // ダッシュオーブ
        // ============================================================

        bool TryConsumeDashRecovery(
            const Vector3& worldPosition);
        bool TryConsumeDashRecovery(const Vector3& worldPosition, int layer);

        void RespawnDashRecoveries();

		//棘判定
        bool IsSpike(const Vector3& worldPosition) const;
        bool IsSpike(const Vector3& worldPosition, int layer) const;

		//チェックポイント判定
        bool IsCheckpoint(const Vector3& worldPosition) const;
        bool IsCheckpoint(const Vector3& worldPosition, int layer) const;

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

        int layerCount_ = 1;

        LayerAxis layerAxis_ = LayerAxis::Z;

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
        struct DashRecoveryPosition { int x; int y; int layer; };
        std::vector<DashRecoveryPosition> dashRecoveryPositions_;

        // ============================================================
        // Save状態
        // ============================================================

        bool dirty_ = false;
    };

}
