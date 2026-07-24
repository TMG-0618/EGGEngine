#pragma once
#include"EGGengine/Core/EGGEngine.h"
#include"EnemyBullet.h"
#include<list>

class Player;

enum class Phase {
	Approach,
	Leave,
};

class Enemy{

public:

	Enemy() = default;
	~Enemy();

	void Initialize(EGGEngine::Model* model, EGGEngine::Model* modelBullet);
	void Update();
	void Draw(EGGEngine::Camera& camera);

	void InitializeApproach();

	void OnCollision();

	///========================================
	/// Getter/Setter
	///========================================
	Vector3 GetWorldPosition();
	const std::list<EnemyBullet*>& GetBullets()const { return bullets_; }
	const float GetCollisionRadius() { return collisionRadius_; }

	void SetPlayer(Player* player) { player_ = player; }

private:
	void Fire();

	void UpdateApproach();
	void UpdateLeave();

private:
	EGGEngine::WorldTransform worldTransform_;
	EGGEngine::Model* model_ = nullptr;
	EGGEngine::Model* modelBullet_ = nullptr;
	Phase phase_ = Phase::Approach;

	std::list<EnemyBullet*> bullets_;
	static const int kFireInterval = 60;
	int fireTimer_ = 0;

	Player* player_ = nullptr;


	static void (Enemy::* enemyFuncTable[])();

	const float collisionRadius_ = 0.5f;
};

