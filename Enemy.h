#pragma once
#include"EGGengine/Core/EGGEngine.h"
#include"EnemyBullet.h"
#include<list>

class Player;
class GameScene;

enum class Phase {
	Approach,
	Leave,
};

class Enemy{

public:

	Enemy() = default;
	~Enemy();

	void Initialize(EGGEngine::Model* model,EGGEngine::Model* modelBullet,const Vector3& pos);
	void Update();
	void Draw(EGGEngine::Camera& camera,EGGEngine::Light& light);

	void InitializeApproach();

	void OnCollision();

	///========================================
	/// Getter/Setter
	///========================================
	Vector3 GetWorldPosition();
	const float GetCollisionRadius() { return kCollisionRadius_; }
	bool IsDead() { return isDead_; }

	void SetPlayer(Player* player) { player_ = player; }
	void SetGameScene(GameScene* gameScene) { gameScene_ = gameScene; }

private:
	void Fire();

	void UpdateApproach();
	void UpdateLeave();

private:
	EGGEngine::WorldTransform worldTransform_;
	EGGEngine::Model* model_ = nullptr;
	EGGEngine::Model* modelBullet_ = nullptr;
	Phase phase_ = Phase::Approach;

	static const int kFireInterval = 60;
	int fireTimer_ = 0;

	Player* player_ = nullptr;
	GameScene* gameScene_ = nullptr;

	static void (Enemy::* enemyFuncTable[])();

	const float kCollisionRadius_ = 0.5f;

	bool isDead_ = true;
};

