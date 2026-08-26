#pragma once
#include <memory>
#include <cstdint>
#include <vector>
#include <utility>
#include "EGGEngine/Math/Vector/Vector2/Vector2.h"
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/WorldTransform/WorldTransform.h"
#include"EGGEngine/Sprite/Sprite.h"

namespace EGGEngine {
    class Camera;
    class Light;
    class Model;
    class TileMap;
}

/// <summary>
/// AL3Exam2 用のプレイヤー。
/// TileMap 上を移動し、active なタイルと当たり判定を取る。
/// XY平面上を移動する想定 (Z=0固定)。
///
/// 使い方:
///   player_.Initialize(EGGEngine::TileMap::GetInstance(), textureHandle, { 2.0f, 2.0f, 0.0f });
///
///   // 毎フレーム
///   player_.Update();
///
///   // 描画
///   player_.Draw(*camera_, *light_);
/// </summary>
class AL3Exam2Player
{
public:
    AL3Exam2Player();
    ~AL3Exam2Player();

    /// <summary>初期化する</summary>
    /// <param name="tileMap">当たり判定を取るタイルマップ (nullptrなら当たり判定なし)</param>
    /// <param name="textureHandle">プレイヤーの見た目に貼るテクスチャハンドル</param>
    /// <param name="startPosition">初期位置 (Zは0推奨)</param>
    void Initialize(EGGEngine::TileMap* tileMap, uint32_t textureHandle, const Vector3& startPosition = { 0.0f, 0.0f, 0.0f });

    /// <summary>入力を読んで移動し、タイルマップとの当たり判定を解決する</summary>
    /// <param name="gravity">1フレームあたりの重力加速度 (下向きが負の値。例: -0.02f)</param>
    void Update(float gravity);

    void Draw(const EGGEngine::Camera& camera, const EGGEngine::Light& light);

    void DrawImGui();

    const Vector3& GetPosition() const { return worldTransform_.translate_; }
    void SetPosition(const Vector3& position) { worldTransform_.translate_ = position; }

    /// <summary>当たり判定に使うプレイヤーのAABB半径 (XY)</summary>
    void SetHalfSize(const Vector2& halfSize) { halfSize_ = halfSize; }
    const Vector2& GetHalfSize() const { return halfSize_; }

    void SetMoveSpeed(float speed) { moveSpeed_ = speed; }

    /// <summary>接地しているか (重力で下方向の移動がブロックされた状態)</summary>
    bool IsGrounded() const { return isGrounded_; }

	Vector3 GetWorldPosition() const { return worldTransform_.translate_; }
	void SetWorldPosition(const Vector3& position) { worldTransform_.translate_ = position; }

    void StartDash(const Vector2& direction);

    void UpdateDash();

    Vector2 GetInputDirection() const;

    void UpdateRotationAnimation(
        const Vector2& movement,
        bool isDashing);

private:
    /// <summary>速度ぶんタイルとの当たり判定を取りながら移動する (X軸→Y軸を別々に解決)</summary>
    void MoveWithCollision(const Vector2& velocity);

    /// <summary>
    /// 1軸ぶんの移動を解決する。めり込む場合は「めり込んだ分だけ押し戻して壁にぴったり」の
    /// 位置まで進める (1歩も動かさない、ではなく可能な限り近づける)。
    /// </summary>
    /// <param name="currentPos">移動前の座標 (他軸は解決済みの値を渡すこと)</param>
    /// <param name="delta">この軸方向の移動量</param>
    /// <param name="isXAxis">true:X軸を解決する / false:Y軸を解決する</param>
    /// <returns>解決後のその軸の座標値</returns>
    float ResolveAxisMove(const Vector3& currentPos, float delta, bool isXAxis) const;

    /// <summary>指定ワールド座標にプレイヤーを置いたとき、当たり判定タイルと重なるか</summary>
    bool IsCollidingAt(const Vector3& position) const;

    // ダッシュオーブ取得判定
    void CheckDashRecoveryPickup();

    // 着地したときに取得済みダッシュオーブを復活
    void RestoreDashRecoveryObjects();

private:

    EGGEngine::TileMap* tileMap_ = nullptr;
    std::unique_ptr<EGGEngine::Model> model_;
    EGGEngine::WorldTransform worldTransform_;

    EGGEngine::Sprite* spriteDashCountText_ = nullptr;
    EGGEngine::Sprite* spriteDashCount1_ = nullptr;
    EGGEngine::Sprite* spriteDashCount2_ = nullptr;

    uint32_t textureHandle_ = 0;

    Vector2 halfSize_ = { 0.4f, 0.4f }; // タイルサイズ1.0を想定した当たり判定の半径
    float moveSpeed_ = 0.1f;            // 1フレームあたりの水平移動量

    // --- 重力 ---
    float velocityY_ = 0.0f;

    // 接地しているか
    bool isGrounded_ = false;

    // --- ダッシュ ---
    static constexpr int kMaxDashCount = 2;

    // 残りダッシュ回数
    int dashCount_ = kMaxDashCount;

    // ダッシュ中か
    bool isDashing_ = false;

    // ダッシュ速度
    Vector2 dashVelocity_ = { 0.0f, 0.0f };

    // ダッシュ初速
    float dashSpeed_ = 0.6f;

    // ダッシュの減速率
    float dashDeceleration_ = 0.03f;

    // ダッシュが終了する速度
    float dashEndSpeed_ = 0.01f;

    // ========================================
    // ダッシュオーブ
    // ========================================

    // 取得して消したダッシュオーブのタイル座標
    std::vector<std::pair<int, int>> collectedDashRecoveryObjects_;

    bool hasDashRecovery_ = false;

    // ==============================
    // 回転アニメーション
    // ==============================

    // 現在のZ回転角
    float rotationZ_ = 0.0f;

    // 現在の回転速度
    float rotationSpeed_ = 0.0f;

    // 通常移動時の回転速度
    float moveRotationSpeed_ = 0.08f;

    // ダッシュによる追加回転速度
    float dashRotationSpeed_ = 0.50f;

    // 回転速度が止まるまでの減衰
    float rotationDamping_ = 0.90f;

    // 回転角を0へ戻す速度
    float rotationReturnSpeed_ = 0.05f;

    // ダッシュ終了時の硬直
    bool isDashRecovery_ = false;
    int dashRecoveryFrame_ = 0;

    // 何フレーム止めるか
    int dashRecoveryDuration_ = 6;

    float dashRotationAcceleration_ = 0.8f;
};