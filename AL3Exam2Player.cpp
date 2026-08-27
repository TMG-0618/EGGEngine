#include "AL3Exam2Player.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Light/Light.h"
#include "EGGEngine/Model/Model.h"
#include "EGGEngine/TileMap/TileMap.h"
#include "EGGEngine/Input/Input.h"
#include"EGGEngine/TextureManager/TextureManager.h"
#include <cmath>
#include <algorithm>
#include"EGGEngine/Audio/Audio.h"
#ifdef _DEBUG
#include "externals/ImGui/imgui.h"
#endif

using namespace EGGEngine;

AL3Exam2Player::AL3Exam2Player() = default;
AL3Exam2Player::~AL3Exam2Player() {

	delete spriteDashCountText_;
	delete spriteDashCount1_;
	delete spriteDashCount2_;

}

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
    model_.reset(Model::CreateFromOBJ("AL3Exam2Player.obj"));

    spriteDashCountText_ = Sprite::Create(TextureManager::GetInstance()->Load("resources/DashCountText.png"), { 0.0f,0.0f });
	spriteDashCount1_ = Sprite::Create(TextureManager::GetInstance()->Load("resources/DashCount.png"), { 0.0f,128.0f });
	spriteDashCount2_ = Sprite::Create(TextureManager::GetInstance()->Load("resources/DashCount.png"), { 64.0f,128.0f });

    spriteDashCount1_->SetScale({ 0.5f,0.5f });
    spriteDashCount2_->SetScale({ 0.5f,0.5f });

    worldTransform_.Initialize();
    worldTransform_.scale_ = { 1.0f, 1.0f, 1.0f }; // サイズは Draw() の halfExtent (halfSize_.x) だけで決まる
    worldTransform_.rotate_ = { 0.0f, 0.0f, 0.0f };
    worldTransform_.translate_ = startPosition;
    worldTransform_.TransferMatrix();

    Audio::GetInstance()->SoundLoadWave("resources/AL3Exam2Dash.wav","dash");
}

void AL3Exam2Player::Update(float gravity)
{
    auto* input = Input::GetInstance();

    // ========================================
    // ダッシュ終了硬直中
    // ========================================

    if (isDashRecovery_)
    {
        dashRecoveryFrame_++;

        dashVelocity_ = { 0.0f, 0.0f };

        velocityY_ = 0.0f;

        rotationSpeed_ = 0.0f;

        // ========================================
        // 硬直中でもダッシュ可能
        // ========================================

        if (input->IsKeyTriggered(DIK_SPACE))
        {
            Vector2 direction = GetInputDirection();

            StartDash(direction);

            // ダッシュできたら硬直終了
            if (isDashing_)
            {
                isDashRecovery_ = false;
                dashRecoveryFrame_ = 0;
            }
        }

        if (isDashRecovery_)
        {
            if (dashRecoveryFrame_ >= dashRecoveryDuration_)
            {
                isDashRecovery_ = false;
                dashRecoveryFrame_ = 0;
            }

            worldTransform_.TransferMatrix();
            return;
        }
    }

    // ========================================
    // ダッシュ入力
    // ========================================

    if (input->IsKeyTriggered(DIK_SPACE))
    {
        Vector2 direction = GetInputDirection();

        StartDash(direction);
    }

    // ========================================
    // ダッシュ中
    // ========================================

    if (isDashing_)
    {
        Vector2 dashMovement = dashVelocity_;

        UpdateDash();

        UpdateRotationAnimation(
            dashMovement,
            true);
    } else
    {
        // ========================================
        // 通常移動
        // ========================================

        Vector2 direction = GetInputDirection();

        Vector2 velocity =
        {
            direction.x * moveSpeed_,
            0.0f
        };

        velocityY_ += gravity;

        // 落下速度に上限を設定
        velocityY_ = (std::max)(velocityY_, -0.6f);

        velocity.y = velocityY_;

        MoveWithCollision(velocity);

        Vector2 movement =
        {
            velocity.x,
            0.0f
        };

        UpdateRotationAnimation(
            movement,
            false);
    }

    // ========================================
    // ダッシュオーブ取得
    // ========================================

    CheckDashRecoveryPickup();

    worldTransform_.TransferMatrix();

    worldTransform_.TransferMatrix();
}

void AL3Exam2Player::MoveWithCollision(
    const Vector2& velocity)
{
    Vector3 pos =
        worldTransform_.translate_;

    bool wasGrounded =
        isGrounded_;

    // ========================================
    // X
    // ========================================

    pos.x =
        ResolveAxisMove(
            pos,
            velocity.x,
            true);

    // ========================================
    // Y
    // ========================================

    const float targetY =
        pos.y + velocity.y;

    const float resolvedY =
        ResolveAxisMove(
            pos,
            velocity.y,
            false);

    pos.y = resolvedY;

    const bool blockedY =
        (velocity.y != 0.0f) &&
        (std::fabs(
            resolvedY - targetY) > 1e-5f);

    if (blockedY)
    {
        if (velocity.y < 0.0f)
        {
            // ====================================
            // 床に着地
            // ====================================

            isGrounded_ = true;
            velocityY_ = 0.0f;

            // ダッシュ回数回復
            dashCount_ = kMaxDashCount;

            // 空中から着地した瞬間
            if (!wasGrounded)
            {
                RestoreDashRecoveryObjects();

                hasDashRecovery_ = false;
            }
        } else
        {
            // ====================================
            // 天井
            // ====================================

            isGrounded_ = false;

            if (!isDashing_)
            {
                velocityY_ = 0.0f;
            }
        }
    } else
    {
        if (velocity.y < 0.0f)
        {
            isGrounded_ = false;

            // 地面から離れた直後は
            // 空中ダッシュを1回だけ許可
            if (wasGrounded)
            {
                if (!hasDashRecovery_)
                {
                    dashCount_ =
                        (std::min)(dashCount_, 1);
                }
            }
        }
    }

    worldTransform_.translate_ = pos;
}

float AL3Exam2Player::ResolveAxisMove(
    const Vector3& currentPos,
    float delta,
    bool isXAxis) const
{
    if (!tileMap_ || delta == 0.0f)
    {
        return isXAxis
            ? currentPos.x + delta
            : currentPos.y + delta;
    }

    const float tileSize = tileMap_->GetTileSize();

    const float currentValue =
        isXAxis ? currentPos.x : currentPos.y;

    const float targetValue =
        currentValue + delta;

    const float half =
        isXAxis ? halfSize_.x : halfSize_.y;

    const float otherHalf =
        isXAxis ? halfSize_.y : halfSize_.x;

    const float otherValue =
        isXAxis ? currentPos.y : currentPos.x;

    constexpr float epsilon = 0.0001f;

    // ------------------------------------------------------------
    // プレイヤーの「移動方向側の面」
    // ------------------------------------------------------------

    const float currentLeading =
        delta > 0.0f
        ? currentValue + half
        : currentValue - half;

    const float targetLeading =
        delta > 0.0f
        ? targetValue + half
        : targetValue - half;


    // ------------------------------------------------------------
    // プレイヤーが移動中に通過する範囲
    // ------------------------------------------------------------

    const float sweepMin =
        (std::min)(currentLeading, targetLeading);

    const float sweepMax =
        (std::max)(currentLeading, targetLeading);


    // ------------------------------------------------------------
    // プレイヤーの、移動軸と垂直な方向の範囲
    //
    // 「ちょうど接しているだけ」のタイルは除外する。
    // これが段差に引っかかる問題にかなり重要。
    // ------------------------------------------------------------

    const float otherMin =
        otherValue - otherHalf;

    const float otherMax =
        otherValue + otherHalf;


    int minOtherTile =
        static_cast<int>(
            std::floor(
                (otherMin + epsilon) / tileSize));

    int maxOtherTile =
        static_cast<int>(
            std::floor(
                (otherMax - epsilon) / tileSize));


    // ------------------------------------------------------------
    // 移動方向に応じて、通過するタイルを調べる
    // ------------------------------------------------------------

    float resolved = targetValue;

    if (delta > 0.0f)
    {
        // --------------------------------------------------------
        // +方向
        // --------------------------------------------------------

        int minTile =
            static_cast<int>(
                std::floor(
                    (sweepMin + epsilon) / tileSize));

        int maxTile =
            static_cast<int>(
                std::floor(
                    (sweepMax + epsilon) / tileSize));

        bool hit = false;

        for (int tileIndex = minTile;
            tileIndex <= maxTile;
            ++tileIndex)
        {
            for (int otherTileIndex = minOtherTile;
                otherTileIndex <= maxOtherTile;
                ++otherTileIndex)
            {
                int tileX;
                int tileY;

                if (isXAxis)
                {
                    tileX = tileIndex;
                    tileY = otherTileIndex;
                } else
                {
                    tileX = otherTileIndex;
                    tileY = tileIndex;
                }

                if (!tileMap_->IsValidPosition(tileX, tileY))
                {
                    continue;
                }

                const TileMap::Tile* tile =
                    tileMap_->GetTile(tileX, tileY);

                if (!tile || !tile->active)
                {
                    continue;
                }

                // タイルの移動軸方向の手前側
                const float tileMin =
                    static_cast<float>(tileIndex) * tileSize;

                // プレイヤーの先端がここに来たら衝突
                const float candidate =
                    tileMin - half;

                // 現在位置より前にある壁だけを対象にする
                if (candidate < currentValue - epsilon)
                {
                    continue;
                }

                if (!hit || candidate < resolved)
                {
                    resolved = candidate;
                    hit = true;
                }
            }
        }
    } else
    {
        // --------------------------------------------------------
        // -方向
        // --------------------------------------------------------

        int minTile =
            static_cast<int>(
                std::floor(
                    (sweepMin - epsilon) / tileSize));

        int maxTile =
            static_cast<int>(
                std::floor(
                    (sweepMax - epsilon) / tileSize));

        bool hit = false;

        for (int tileIndex = minTile;
            tileIndex <= maxTile;
            ++tileIndex)
        {
            for (int otherTileIndex = minOtherTile;
                otherTileIndex <= maxOtherTile;
                ++otherTileIndex)
            {
                int tileX;
                int tileY;

                if (isXAxis)
                {
                    tileX = tileIndex;
                    tileY = otherTileIndex;
                } else
                {
                    tileX = otherTileIndex;
                    tileY = tileIndex;
                }

                if (!tileMap_->IsValidPosition(tileX, tileY))
                {
                    continue;
                }

                const TileMap::Tile* tile =
                    tileMap_->GetTile(tileX, tileY);

                if (!tile || !tile->active)
                {
                    continue;
                }

                // タイルの移動軸方向の奥側
                const float tileMax =
                    static_cast<float>(tileIndex + 1) * tileSize;

                // プレイヤーの先端がここに来たら衝突
                const float candidate =
                    tileMax + half;

                // 現在位置より後ろにある壁だけを対象にする
                if (candidate > currentValue + epsilon)
                {
                    continue;
                }

                if (!hit || candidate > resolved)
                {
                    resolved = candidate;
                    hit = true;
                }
            }
        }
    }

    // ------------------------------------------------------------
    // 最終的な移動範囲を保証
    // ------------------------------------------------------------

    if (delta > 0.0f)
    {
        resolved =
            (std::min)(resolved, targetValue);

        resolved =
            (std::max)(resolved, currentValue);
    } else
    {
        resolved =
            (std::max)(resolved, targetValue);

        resolved =
            (std::min)(resolved, currentValue);
    }

    return resolved;
}

bool AL3Exam2Player::IsCollidingAt(
    const Vector3& position) const
{
    if (!tileMap_) {
        return false;
    }

    const float tileSize =
        tileMap_->GetTileSize();

    // プレイヤーAABB
    const float playerMinX =
        position.x - halfSize_.x;

    const float playerMaxX =
        position.x + halfSize_.x;

    const float playerMinY =
        position.y - halfSize_.y;

    const float playerMaxY =
        position.y + halfSize_.y;

    // プレイヤーが重なっている可能性のある
    // タイル範囲を求める
    int minTileX =
        static_cast<int>(
            std::floor(playerMinX / tileSize));

    int maxTileX =
        static_cast<int>(
            std::floor((playerMaxX - 0.00001f) / tileSize));

    int minTileY =
        static_cast<int>(
            std::floor(playerMinY / tileSize));

    int maxTileY =
        static_cast<int>(
            std::floor((playerMaxY - 0.00001f) / tileSize));

    for (int y = minTileY; y <= maxTileY; ++y)
    {
        for (int x = minTileX; x <= maxTileX; ++x)
        {
            if (!tileMap_->IsValidPosition(x, y))
            {
                continue;
            }

            const TileMap::Tile* tile =
                tileMap_->GetTile(x, y);

            if (!tile || !tile->active)
            {
                continue;
            }

            // タイルAABB
            const float tileMinX =
                static_cast<float>(x) * tileSize;

            const float tileMaxX =
                tileMinX + tileSize;

            const float tileMinY =
                static_cast<float>(y) * tileSize;

            const float tileMaxY =
                tileMinY + tileSize;

            // AABB同士の重なり判定
            if (playerMaxX > tileMinX &&
                playerMinX < tileMaxX &&
                playerMaxY > tileMinY &&
                playerMinY < tileMaxY)
            {
                return true;
            }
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

    spriteDashCountText_->Draw();
	if (dashCount_ >= 1)
	{
		spriteDashCount1_->Draw();
	}

	if (dashCount_ >= 2)
	{
		spriteDashCount2_->Draw();
	}

    model_->Draw(worldTransform_, camera, light);
}

void AL3Exam2Player::DrawImGui() {

#ifdef _DEBUG
	ImGui::Begin("Player");
	ImGui::Text("Position: (%.2f, %.2f, %.2f)", worldTransform_.translate_.x, worldTransform_.translate_.y, worldTransform_.translate_.z);
	ImGui::Text("VelocityY: %.2f", velocityY_);
	ImGui::Text("IsGrounded: %s", isGrounded_ ? "true" : "false");
	ImGui::Text("HalfSize: (%.2f, %.2f)", halfSize_.x, halfSize_.y);
	ImGui::Text("MoveSpeed: %.2f", moveSpeed_);
	ImGui::End();
#endif

}

Vector2 AL3Exam2Player::GetInputDirection() const
{
    auto* input = Input::GetInstance();

    Vector2 direction = { 0.0f, 0.0f };

    if (input->IsKeyDown(DIK_A) ||
        input->IsKeyDown(DIK_LEFT))
    {
        direction.x -= 1.0f;
    }

    if (input->IsKeyDown(DIK_D) ||
        input->IsKeyDown(DIK_RIGHT))
    {
        direction.x += 1.0f;
    }

    if (input->IsKeyDown(DIK_W) ||
        input->IsKeyDown(DIK_UP))
    {
        direction.y += 1.0f;
    }

    if (input->IsKeyDown(DIK_S) ||
        input->IsKeyDown(DIK_DOWN))
    {
        direction.y -= 1.0f;
    }

    // 斜め入力でも速度が速くならないようにする
    float length =
        std::sqrt(
            direction.x * direction.x +
            direction.y * direction.y);

    if (length > 0.0f)
    {
        direction.x /= length;
        direction.y /= length;
    }

    return direction;
}

void AL3Exam2Player::StartDash(
    const Vector2& direction)
{
    if (dashCount_ <= 0)
    {
        return;
    }

    if (direction.x == 0.0f &&
        direction.y == 0.0f)
    {
        return;
    }

    Audio::GetInstance()->SoundPlayWave("dash");

    isDashing_ = true;

    dashVelocity_.x =
        direction.x * dashSpeed_;

    dashVelocity_.y =
        direction.y * dashSpeed_;

    --dashCount_;
}

void AL3Exam2Player::UpdateDash()
{
    if (!isDashing_)
    {
        return;
    }

    MoveWithCollision(dashVelocity_);

    // X/Yそれぞれを減速
    if (dashVelocity_.x > 0.0f)
    {
        dashVelocity_.x =
            (std::max)(
                0.0f,
                dashVelocity_.x - dashDeceleration_);
    } else if (dashVelocity_.x < 0.0f)
    {
        dashVelocity_.x =
            (std::min)(
                0.0f,
                dashVelocity_.x + dashDeceleration_);
    }

    if (dashVelocity_.y > 0.0f)
    {
        dashVelocity_.y =
            (std::max)(
                0.0f,
                dashVelocity_.y - dashDeceleration_);
    } else if (dashVelocity_.y < 0.0f)
    {
        dashVelocity_.y =
            (std::min)(
                0.0f,
                dashVelocity_.y + dashDeceleration_);
    }

    float speed =   
        std::sqrt(
            dashVelocity_.x * dashVelocity_.x +
            dashVelocity_.y * dashVelocity_.y);

    if (speed <= dashEndSpeed_)
    {
        dashVelocity_ = { 0.0f, 0.0f };

        isDashing_ = false;

        // ダッシュ終了硬直開始
        isDashRecovery_ = true;
        dashRecoveryFrame_ = 0;

        // 硬直中は落下もしない
        velocityY_ = 0.0f;

        // 回転もここで止める
        rotationSpeed_ = 0.0f;
    }
}

void AL3Exam2Player::UpdateRotationAnimation(
    const Vector2& movement,
    bool isDashing)
{
    const float moveLength =
        std::sqrt(
            movement.x * movement.x +
            movement.y * movement.y);

    constexpr float epsilon = 0.0001f;

    // ========================================
    // 移動中
    // ========================================

    if (moveLength > epsilon)
    {
        float direction = 0.0f;

        if (std::fabs(movement.x) > epsilon)
        {
            direction =
                movement.x > 0.0f
                ? -1.0f
                : 1.0f;
        } else
        {
            direction =
                movement.y > 0.0f
                ? 1.0f
                : -1.0f;
        }

        // ========================================
        // 通常移動
        // ========================================

        if (!isDashing)
        {
            rotationSpeed_ =
                direction * moveRotationSpeed_;
        }
        // ========================================
        // ダッシュ
        // ========================================
        else
        {
            const float dashSpeed =
                std::sqrt(
                    dashVelocity_.x * dashVelocity_.x +
                    dashVelocity_.y * dashVelocity_.y);

            float dashRatio =
                dashSpeed / dashSpeed_;

            dashRatio =
                std::clamp(
                    dashRatio,
                    0.0f,
                    1.0f);

            // ------------------------------------
            // ダッシュ開始時は一気に回転速度を上げる
            // ------------------------------------

            const float targetRotationSpeed =
                moveRotationSpeed_ +
                dashRotationSpeed_ *
                dashRatio;

            // 回転速度を一気に目標へ近づける
            rotationSpeed_ +=
                (direction * targetRotationSpeed -
                    rotationSpeed_) *
                dashRotationAcceleration_;
        }

        // ========================================
        // 回転
        // ========================================

        rotationZ_ += rotationSpeed_;
    } else
    {
        // ========================================
        // 停止
        // ========================================

        rotationSpeed_ = 0.0f;

        // 回転角を0へ戻す
        if (std::fabs(rotationZ_) > rotationReturnSpeed_)
        {
            if (rotationZ_ > 0.0f)
            {
                rotationZ_ -= rotationReturnSpeed_;
            } else
            {
                rotationZ_ += rotationReturnSpeed_;
            }
        } else
        {
            rotationZ_ = 0.0f;
        }
    }

    // ========================================
    // -PI ～ PI
    // ========================================

    constexpr float kPi = 3.14159265359f;

    if (rotationZ_ > kPi)
    {
        rotationZ_ -= kPi * 2.0f;
    } else if (rotationZ_ < -kPi)
    {
        rotationZ_ += kPi * 2.0f;
    }

    worldTransform_.rotate_.z = rotationZ_;
}

void AL3Exam2Player::CheckDashRecoveryPickup()
{
    if (!tileMap_)
    {
        return;
    }

    const float tileSize =
        tileMap_->GetTileSize();

    // プレイヤーAABB
    const float playerMinX =
        worldTransform_.translate_.x - halfSize_.x;

    const float playerMaxX =
        worldTransform_.translate_.x + halfSize_.x;

    const float playerMinY =
        worldTransform_.translate_.y - halfSize_.y;

    const float playerMaxY =
        worldTransform_.translate_.y + halfSize_.y;

    // プレイヤーと重なる可能性がある
    // オブジェクトの範囲
    int minTileX =
        static_cast<int>(
            std::floor(playerMinX / tileSize));

    int maxTileX =
        static_cast<int>(
            std::floor(
                (playerMaxX - 0.00001f) / tileSize));

    int minTileY =
        static_cast<int>(
            std::floor(playerMinY / tileSize));

    int maxTileY =
        static_cast<int>(
            std::floor(
                (playerMaxY - 0.00001f) / tileSize));

    for (int y = minTileY; y <= maxTileY; ++y)
    {
        for (int x = minTileX; x <= maxTileX; ++x)
        {
            if (!tileMap_->IsValidPosition(x, y))
            {
                continue;
            }

            // オブジェクトの種類を取得
            TileMap::ObjectType objectType =
                tileMap_->GetObjectType(x, y);

            // ダッシュオーブ以外は無視
            if (objectType !=
                TileMap::ObjectType::DashRecovery)
            {
                continue;
            }

            // ========================================
            // ダッシュオーブ取得
            // ========================================

            // オーブを消す
            tileMap_->RemoveObject(x, y);

            // 復活させるため座標を記録
            collectedDashRecoveryObjects_.push_back(
                { x, y });

            // ダッシュ回数を2回にする
            dashCount_ = kMaxDashCount;
            hasDashRecovery_ = true;
        }
    }
}

void AL3Exam2Player::RestoreDashRecoveryObjects()
{
    if (!tileMap_)
    {
        return;
    }

    for (const auto& position :
        collectedDashRecoveryObjects_)
    {
        tileMap_->SetObject(
            position.first,
            position.second,
            TileMap::ObjectType::DashRecovery);
    }

    collectedDashRecoveryObjects_.clear();
}