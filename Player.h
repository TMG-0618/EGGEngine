#pragma once
#include"EGGEngine/Core/EGGEngine.h"
#include"PlayerBullet.h"
#include<list>

class GameScene;

class Player{

public:

	Player() = default;
	~Player();

	void Initialize(EGGEngine::Model* model,EGGEngine::Model* modelBullet,EGGEngine::Model* model3DReticle,Vector3 pos);
	void Update();
	void Draw(EGGEngine::Camera& camera, EGGEngine::Light& light);

	void Rotate();

	void Move();

	void Attack();

	void OnCollision();

	///================================
	/// Getter/Setter
	///================================
	
	Vector3 GetWorldPosition();
	Vector3 GetWorldRotation();
	const float GetCollisionRadius() { return kCollisionRadius_; }

	void SetParent(const EGGEngine::WorldTransform* parent);
	void SetGameScene(GameScene* gameScene) { gameScene_ = gameScene; }

	void ReticleUpdate();

private:

	EGGEngine::WorldTransform worldTransform_;
	EGGEngine::Model* model_ = nullptr;
	EGGEngine::Model* modelBullet_ = nullptr;
	EGGEngine::Input* input_ = nullptr;

	EGGEngine::WorldTransform worldTransform3DReticle_;
	EGGEngine::Model* model3DReticle_ = nullptr;

	EGGEngine::Sprite* sprite2DReticle_ = nullptr;

	GameScene* gameScene_ = nullptr;

	const float kCollisionRadius_ = 0.5f;
};

