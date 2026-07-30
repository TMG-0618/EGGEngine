#pragma once
#include"EGGEngine/Core/EGGEngine.h"

class PlayerBullet{

public:
	PlayerBullet() = default;
	~PlayerBullet() = default;

	void Initialize(EGGEngine::Model* model, const Vector3& position,const Vector3 velocity,const Vector3& radian);

	void Update();

	void Draw(EGGEngine::Camera& camera, EGGEngine::Light& light);

	void OnCollision();

	///===================================
	/// Getter/Setter
	///===================================
	bool IsDead()const { return isDead_; }
	Vector3 GetWorldPosition();
	const float GetCollisionRadius() { return kCollisionRadius_; }

private:

	EGGEngine::WorldTransform worldTransform_;
	EGGEngine::Model* model_ = nullptr;

	Vector3 velocity_;

	static const int32_t kLifeTime = 60 * 5;

	int32_t deathTimer_ = kLifeTime;
	bool isDead_ = false;

	const float kCollisionRadius_ = 0.5f;
};

