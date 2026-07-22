#pragma once
#include"EGGEngine/Core/EGGEngine.h"
#include"PlayerBullet.h"
#include<list>

class Player{

private:

	EGGEngine::WorldTransform worldTransform_;
	EGGEngine::Model* model_ = nullptr;
	EGGEngine::Input* input_ = nullptr;

	uint32_t textureHandle_ = 0u;

	std::list<PlayerBullet*> bullets_;

	const float collisionRadius_ = 0.5f;
public:

	Player() = default;
	~Player();

	void Initialize(EGGEngine::Model* model,uint32_t textureHandle);
	void Update();
	void Draw(EGGEngine::Camera& camera);

	void Rotate();

	void Move();

	void Attack();

	void OnCollision();

	///================================
	/// Getter/Setter
	///================================
	
	Vector3 GetWorldPosition();
	const float GetCollisionRadius() { return collisionRadius_; }

	const std::list<PlayerBullet*>& GetBullets()const { return bullets_; }
};

