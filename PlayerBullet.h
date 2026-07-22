#pragma once
#include"EGGEngine/Core/EGGEngine.h"

class PlayerBullet{

public:
	PlayerBullet() = default;
	~PlayerBullet() = default;

	void Initialize(EGGEngine::Model* model, const Vector3& position,const Vector3 velocity);

	void Update();

	void Draw(EGGEngine::Camera& camera);

	void OnCollision();

	///===================================
	/// Getter/Setter
	///===================================
	bool IsDead()const { return isDead_; }
	Vector3 GetWorldPosition();
	const float GetCollisionRadius() { return collisionRadius_; }

private:

	EGGEngine::WorldTransform worldTransform_;
	EGGEngine::Model* model_ = nullptr;
	uint32_t textureHandle_ = 0u;

	Vector3 velocity_;

	static const int32_t kLifeTime = 60 * 5;

	int32_t deathTimer_ = kLifeTime;
	bool isDead_ = false;

	const float collisionRadius_ = 0.5f;
};

