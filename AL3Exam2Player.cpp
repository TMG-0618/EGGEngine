#include "AL3Exam2Player.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Light/Light.h"
#include "EGGEngine/Model/Model.h"
#include "EGGEngine/TileMap/TileMap.h"
#include "EGGEngine/Input/Input.h"
#include <cmath>
#include <algorithm>

#ifdef _DEBUG
#include "externals/ImGui/imgui.h"
#endif

using namespace EGGEngine;

AL3Exam2Player::AL3Exam2Player() = default;
AL3Exam2Player::~AL3Exam2Player() = default;

// ============================================================
// Initialize
// ============================================================
void AL3Exam2Player::Initialize(TileMap* tileMap, uint32_t textureHandle, const Vector3& startPosition)
{
    tileMap_ = tileMap;
    textureHandle_ = textureHandle;

    // Model::Create() は OBJ を読まない汎用モデル。
    // Draw(worldTransform, camera, textureHandle, light, halfExtent) の
    // オーバーロードで、指定サイズの立方体として描画される。
    model_.reset(Model::Create());

    worldTransform_.Initialize();
    worldTransform_.scale_ = { 1.0f, 1.0f, 1.0f }; // サイズは Draw() の halfExtent (halfSize_.x) だけで決まる
    worldTransform_.rotate_ = { 0.0f, 0.0f, 0.0f };
    worldTransform_.translate_ = startPosition;
    worldTransform_.TransferMatrix();
}

// ============================================================
// Update
// ============================================================
void AL3Exam2Player::Update(float gravity)
{
    Vector2 dir{ 0.0f, 0.0f };

    // TODO: Input のキー押しっぱなし判定関数名が IsKeyDown で合っているか確認してください
    auto* input = Input::GetInstance();
    if (input->IsKeyDown(DIK_A) || input->IsKeyDown(DIK_LEFT))  dir.x -= 1.0f;
    if (input->IsKeyDown(DIK_D) || input->IsKeyDown(DIK_RIGHT)) dir.x += 1.0f;

    // 重力を毎フレーム加算していく (下向きに落下速度が蓄積される)
    velocityY_ += gravity;

    // 接地しているときだけジャンプできる
    if (jumpEnabled_ && isGrounded_ && input->IsKeyTriggered(DIK_SPACE)) {
        velocityY_ = jumpSpeed_;
    }

    Vector2 velocity{ dir.x * moveSpeed_, velocityY_ };
    MoveWithCollision(velocity);

    worldTransform_.TransferMatrix();
}

void AL3Exam2Player::MoveWithCollision(
    const Vector2& velocity)
{
    Vector3 pos = worldTransform_.translate_;

    // ========================================
    // X方向
    // ========================================

    pos.x =
        ResolveAxisMove(
            pos,
            velocity.x,
            true);

    // ========================================
    // Y方向
    // ========================================

    const float oldY = pos.y;

    pos.y =
        ResolveAxisMove(
            pos,
            velocity.y,
            false);

    // 実際に移動できた量
    const float actualMoveY =
        pos.y - oldY;

    // ========================================
    // Y方向の衝突判定
    // ========================================

    if (velocity.y < 0.0f)
    {
        // 下方向へ移動しようとして、
        // 実際の移動量が小さくなった
        if (actualMoveY > velocity.y + 0.00001f)
        {
            isGrounded_ = true;
            velocityY_ = 0.0f;
        } else
        {
            isGrounded_ = false;
        }
    } else if (velocity.y > 0.0f)
    {
        // 上方向
        if (actualMoveY < velocity.y - 0.00001f)
        {
            // 天井にぶつかった
            velocityY_ = 0.0f;
        }
    }

    worldTransform_.translate_ = pos;
}

float AL3Exam2Player::ResolveAxisMove(
    const Vector3& currentPos,
    float delta,
    bool isXAxis) const
{
    if (delta == 0.0f || !tileMap_)
    {
        return isXAxis
            ? currentPos.x
            : currentPos.y;
    }

    const float tileSize =
        tileMap_->GetTileSize();

    const float halfX =
        halfSize_.x;

    const float halfY =
        halfSize_.y;

    // ====================================================
    // X方向移動
    // ====================================================

    if (isXAxis)
    {
        const float currentX =
            currentPos.x;

        const float targetX =
            currentX + delta;

        const float minY =
            currentPos.y - halfY;

        const float maxY =
            currentPos.y + halfY;

        // プレイヤーが横方向に接触する可能性のある
        // タイルY範囲
        int minTileY =
            static_cast<int>(
                std::floor(minY / tileSize));

        int maxTileY =
            static_cast<int>(
                std::floor(
                    (maxY - 0.00001f) /
                    tileSize));

        float resolvedX =
            targetX;

        bool hit = false;

        // ------------------------------------------------
        // 右方向
        // ------------------------------------------------

        if (delta > 0.0f)
        {
            const float currentRight =
                currentX + halfX;

            const float targetRight =
                targetX + halfX;

            int minTileX =
                static_cast<int>(
                    std::floor(
                        currentRight /
                        tileSize));

            int maxTileX =
                static_cast<int>(
                    std::floor(
                        targetRight /
                        tileSize));

            float nearestWall =
                targetX;

            for (int tileY = minTileY;
                tileY <= maxTileY;
                ++tileY)
            {
                for (int tileX = minTileX;
                    tileX <= maxTileX;
                    ++tileX)
                {
                    const TileMap::Tile* tile =
                        tileMap_->GetTile(
                            tileX,
                            tileY);

                    if (!tile || !tile->active)
                    {
                        continue;
                    }

                    const float tileLeft =
                        tileX * tileSize;

                    // プレイヤー右端が
                    // タイル左端を通過したか
                    if (currentRight <=
                        tileLeft + 0.00001f &&
                        targetRight >=
                        tileLeft - 0.00001f)
                    {
                        if (!hit ||
                            tileLeft < nearestWall)
                        {
                            nearestWall =
                                tileLeft;

                            hit = true;
                        }
                    }
                }
            }

            if (hit)
            {
                resolvedX =
                    nearestWall - halfX;
            }
        }

        // ------------------------------------------------
        // 左方向
        // ------------------------------------------------

        else
        {
            const float currentLeft =
                currentX - halfX;

            const float targetLeft =
                targetX - halfX;

            int minTileX =
                static_cast<int>(
                    std::floor(
                        targetLeft /
                        tileSize));

            int maxTileX =
                static_cast<int>(
                    std::floor(
                        currentLeft /
                        tileSize));

            float nearestWall =
                targetX;

            for (int tileY = minTileY;
                tileY <= maxTileY;
                ++tileY)
            {
                for (int tileX = minTileX;
                    tileX <= maxTileX;
                    ++tileX)
                {
                    const TileMap::Tile* tile =
                        tileMap_->GetTile(
                            tileX,
                            tileY);

                    if (!tile || !tile->active)
                    {
                        continue;
                    }

                    const float tileRight =
                        (tileX + 1) *
                        tileSize;

                    if (currentLeft >=
                        tileRight - 0.00001f &&
                        targetLeft <=
                        tileRight + 0.00001f)
                    {
                        if (!hit ||
                            tileRight > nearestWall)
                        {
                            nearestWall =
                                tileRight;

                            hit = true;
                        }
                    }
                }
            }

            if (hit)
            {
                resolvedX =
                    nearestWall + halfX;
            }
        }

        return resolvedX;
    }

    // ====================================================
    // Y方向移動
    // ====================================================

    const float currentY =
        currentPos.y;

    const float targetY =
        currentY + delta;

    const float minX =
        currentPos.x - halfX;

    const float maxX =
        currentPos.x + halfX;

    int minTileX =
        static_cast<int>(
            std::floor(minX / tileSize));

    int maxTileX =
        static_cast<int>(
            std::floor(
                (maxX - 0.00001f) /
                tileSize));

    float resolvedY =
        targetY;

    bool hit = false;

    // ------------------------------------------------
    // 下方向
    // ------------------------------------------------

    if (delta < 0.0f)
    {
        const float currentBottom =
            currentY - halfY;

        const float targetBottom =
            targetY - halfY;

        int minTileY =
            static_cast<int>(
                std::floor(
                    targetBottom /
                    tileSize));

        int maxTileY =
            static_cast<int>(
                std::floor(
                    currentBottom /
                    tileSize));

        float nearestFloor =
            targetY;

        for (int tileX = minTileX;
            tileX <= maxTileX;
            ++tileX)
        {
            for (int tileY = minTileY;
                tileY <= maxTileY;
                ++tileY)
            {
                const TileMap::Tile* tile =
                    tileMap_->GetTile(
                        tileX,
                        tileY);

                if (!tile || !tile->active)
                {
                    continue;
                }

                const float tileTop =
                    (tileY + 1) *
                    tileSize;

                // プレイヤーの足が
                // この床を通過したか
                if (currentBottom >=
                    tileTop - 0.00001f &&
                    targetBottom <=
                    tileTop + 0.00001f)
                {
                    if (!hit ||
                        tileTop > nearestFloor)
                    {
                        nearestFloor =
                            tileTop;

                        hit = true;
                    }
                }
            }
        }

        if (hit)
        {
            resolvedY =
                nearestFloor + halfY;
        }
    }

    // ------------------------------------------------
    // 上方向
    // ------------------------------------------------

    else
    {
        const float currentTop =
            currentY + halfY;

        const float targetTop =
            targetY + halfY;

        int minTileY =
            static_cast<int>(
                std::floor(
                    currentTop /
                    tileSize));

        int maxTileY =
            static_cast<int>(
                std::floor(
                    targetTop /
                    tileSize));

        float nearestCeiling =
            targetY;

        for (int tileX = minTileX;
            tileX <= maxTileX;
            ++tileX)
        {
            for (int tileY = minTileY;
                tileY <= maxTileY;
                ++tileY)
            {
                const TileMap::Tile* tile =
                    tileMap_->GetTile(
                        tileX,
                        tileY);

                if (!tile || !tile->active)
                {
                    continue;
                }

                const float tileBottom =
                    tileY * tileSize;

                if (currentTop <=
                    tileBottom + 0.00001f &&
                    targetTop >=
                    tileBottom - 0.00001f)
                {
                    if (!hit ||
                        tileBottom < nearestCeiling)
                    {
                        nearestCeiling =
                            tileBottom;

                        hit = true;
                    }
                }
            }
        }

        if (hit)
        {
            resolvedY =
                nearestCeiling - halfY;
        }
    }

    return resolvedY;
}

// ============================================================
// IsCollidingAt
// プレイヤーのAABB(中心+半径)の四隅がそれぞれどのタイルに入るかを調べ、
// いずれかが active なタイルなら衝突とみなす。
// ============================================================
bool AL3Exam2Player::IsCollidingAt(const Vector3& position) const
{
    if (!tileMap_) {
        return false;
    }

    const Vector3 corners[4] = {
        { position.x - halfSize_.x, position.y - halfSize_.y, position.z },
        { position.x + halfSize_.x, position.y - halfSize_.y, position.z },
        { position.x - halfSize_.x, position.y + halfSize_.y, position.z },
        { position.x + halfSize_.x, position.y + halfSize_.y, position.z },
    };

    for (const auto& corner : corners) {
        int tileX = 0;
        int tileY = 0;
        if (!tileMap_->WorldToTile(corner, tileX, tileY)) {
            // マップ範囲外は当たり判定なし。
            // 外周を壁として扱いたい場合はここを true にする。
            continue;
        }

        const TileMap::Tile* tile = tileMap_->GetTile(tileX, tileY);
        if (tile && tile->active) {
            return true;
        }
    }

    return false;
}

// ============================================================
// Draw
// ============================================================
void AL3Exam2Player::Draw(const Camera& camera, const Light& light)
{
    if (!model_) {
        return;
    }

    model_->Draw(worldTransform_, camera, textureHandle_, light, halfSize_.x);
}

void AL3Exam2Player::DrawImGui() {

#ifdef _DEBUG
	ImGui::Begin("Player");
	ImGui::Text("Position: (%.2f, %.2f, %.2f)", worldTransform_.translate_.x, worldTransform_.translate_.y, worldTransform_.translate_.z);
	ImGui::Text("VelocityY: %.2f", velocityY_);
	ImGui::Text("IsGrounded: %s", isGrounded_ ? "true" : "false");
	ImGui::Text("HalfSize: (%.2f, %.2f)", halfSize_.x, halfSize_.y);
	ImGui::Text("MoveSpeed: %.2f", moveSpeed_);
	ImGui::Text("JumpEnabled: %s", jumpEnabled_ ? "true" : "false");
	ImGui::Text("JumpSpeed: %.2f", jumpSpeed_);
	ImGui::End();
#endif

}