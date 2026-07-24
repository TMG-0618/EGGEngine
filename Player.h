#pragma once
#include"EGGEngine/Core/EGGEngine.h"
#include"PlayerBullet.h"
#include<list>

class Player{

public:

	Player() = default;
	~Player();

	void Initialize(EGGEngine::Model* model,EGGEngine::Model* modelBullet,Vector3 pos);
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
	Vector3 GetWorldRotation();
	const float GetCollisionRadius() { return collisionRadius_; }
	const std::list<PlayerBullet*>& GetBullets()const { return bullets_; }

	void SetParent(const EGGEngine::WorldTransform* parent);

private:

	EGGEngine::WorldTransform worldTransform_;
	EGGEngine::Model* model_ = nullptr;
	EGGEngine::Model* modelBullet_ = nullptr;
	EGGEngine::Input* input_ = nullptr;

	std::list<PlayerBullet*> bullets_;

	const float collisionRadius_ = 0.5f;
};

