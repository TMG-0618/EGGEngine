#pragma once
#include"EGGEngine/Core/EGGEngine.h"
#include"PlayerBullet.h"
#include<list>

class GameScene;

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

	void SetParent(const EGGEngine::WorldTransform* parent);
	void SetGameScene(GameScene* gameScene) { gameScene_ = gameScene; }

private:

	EGGEngine::WorldTransform worldTransform_;
	EGGEngine::Model* model_ = nullptr;
	EGGEngine::Model* modelBullet_ = nullptr;
	EGGEngine::Input* input_ = nullptr;

	GameScene* gameScene_ = nullptr;

	const float collisionRadius_ = 0.5f;
};

