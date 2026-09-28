#pragma once
#include "EGGEngine/Core/EGGEngine.h"
#include "Player.h"
#include "PlayerBullet.h"
#include"Enemy.h"
#include"EnemyBullet.h"
#include"Skydome.h"
#include"Ground.h"
#include"RailCameraController.h"
#include<memory>
#include<list>
#include<sstream>

class GameScene : public IScene {
public:
    GameScene() = default;
    ~GameScene() override;

    void Initialize() override;
    void Update(float time)     override;
    void Draw()       override;
	void DrawImGui() override;
    void Finalize()   override;

    void CheckAllCollision();

    void AddEnemyBullet(std::unique_ptr<EnemyBullet> enemyBullet);
    void AddPlayerBullet(std::unique_ptr<PlayerBullet> playerBullet);

    void SpawnEnemy(const Vector3& pos);

    //敵の発生制御スクリプト用メンバ関数
    void LoadEnemyPopData();
    void UpdateEnemyPopCommands();

private:


    std::unique_ptr<EGGEngine::Camera> camera_ = nullptr;
    std::unique_ptr<EGGEngine::DebugCamera> debugCamera_ = nullptr;
    std::unique_ptr<RailCameraController> railCameraController_ = nullptr;

    std::unique_ptr<EGGEngine::Light> light_ = nullptr;

    std::unique_ptr<Player> player_ = nullptr;
    std::list< std::unique_ptr<PlayerBullet>> playerBullets_;
    EGGEngine::Model* modelPlayer_ = nullptr;
    EGGEngine::Model* modelPlayerBullet_ = nullptr;
    EGGEngine::Model* modelPlayer3DReticle_ = nullptr;


    std::list<std::unique_ptr<Enemy>> enemies_;
    std::list< std::unique_ptr<EnemyBullet>> enemyBullets_;
    EGGEngine::Model* modelEnemy_ = nullptr;
    EGGEngine::Model* modelEnemyBullet_ = nullptr;

    std::unique_ptr<Skydome> skydome_ = nullptr;
    EGGEngine::Model* modelSkydome_ = nullptr;

    std::unique_ptr<Ground> ground_ = nullptr;
    EGGEngine::Model* modelGround_ = nullptr;

    bool debugCameraActive_ = false;

    //敵の発生制御スクリプト用メンバ変数
    std::stringstream enemyPopCommands;

    bool isWaitEnemyPopCommands_ = false;
    int enemyPopCommandsWaitTime_ = 0;
};