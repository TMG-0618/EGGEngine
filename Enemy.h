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

	void Initialize(EGGEngine::Model* model, uint32_t textureHandle);
	void Update();
	void Draw(EGGEngine::Camera& camera);

	void InitializeApproach();

	///========================================
	/// Getter/Setter
	///========================================
	Vector3 GetWorldPosition();

	void SetPlayer(Player* player) { player_ = player; }

private:
	void Fire();

	EGGEngine::WorldTransform worldTransform_;
	EGGEngine::Model* model_ = nullptr;
	uint32_t textureHandle_ = 0u;
	Phase phase_ = Phase::Approach;

	std::list<EnemyBullet*> bullets_;
	static const int kFireInterval = 60;
	int fireTimer_ = 0;

	Player* player_ = nullptr;

	void UpdateApproach();
	void UpdateLeave();

	static void (Enemy::* enemyFuncTable[])();
};

