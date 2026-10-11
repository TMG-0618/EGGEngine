#pragma once
#include <string>
#include <vector>
#include "EGGEngine/WorldTransform/WorldTransform.h"
#include "EGGEngine/Editor/Windows/CharacterEditorWindow/Datas/CharacterData.h"
#include "FightCharacterHitboxWorld.h"
#include <filesystem>
#include <chrono>


enum class ActionPhase
{
	None,     // Neutral中(行動可能状態)
	Startup,
	Active,
	Recovery
};

enum class HitConfirmType
{
	Normal,   // 行動可能状態(ニュートラル)を食らった
	Counter,  // 発生/持続中に食らった
	Punish,   // 後隙に食らった
};

class FightCharacter
{

public:

	// 100pxを1.0ワールド単位として扱う(仮値。見た目を見て調整する)
	static constexpr float kPixelToWorldScale = 0.01f;

	bool LoadFromFile(const std::string& path);

	// 名前でアクションを再生開始する（"A", "2B", "波動(↓↘→)_技0" など）
	bool PlayAction(const std::string& actionName);

	void Update();

	// 現在有効な攻撃/やられ判定をワールド座標で取得
	std::vector<WorldHitbox> GetActiveAttackBoxesWorld() const;
	std::vector<WorldHitbox> GetActiveHurtBoxesWorld() const;
	std::vector<WorldHitbox> GetActiveBodyPartsWorld() const;

	bool IsActionFinished() const;
	int GetTotalFrames() const;
	EGGEngine::WorldTransform& GetWorldTransform() { return worldTransform_; }
	const EGGEngine::WorldTransform& GetWorldTransform() const { return worldTransform_; }
	WorldHitbox GetRootWorldHitbox() const;
	const CharacterData& GetData() const { return data_; }
	Stance GetStance() const { return stance_; }
	std::string GetCurrentActionName() const;
	bool IsInNeutral() const;


	void SetStance(Stance stance) { stance_ = stance; }

	bool IsActionable() const; // Neutral中か
	ActionPhase GetCurrentPhase() const;
	HitConfirmType GetHitConfirmType() const; // 「今」食らったらどの判定になるか

	void CheckForFileUpdate();
private:
	const ActionData* GetCurrentAction() const;

	WorldHitbox ToWorldHitbox(const HitboxRect& rect) const;

	static HitboxRect EvaluateKeyframe(const std::vector<HitboxKeyframe>& keys, int frame);

private:
	CharacterData data_;
	EGGEngine::WorldTransform worldTransform_;

	int currentActionIndex_ = -1;
	int currentFrame_ = 0;
	Stance stance_ = Stance::Stand;

	HitboxRect currentRootOffset_;

	static constexpr const char* kNeutralActionName = "Neutral";

	std::string loadedFilePath_;
	std::filesystem::file_time_type lastWriteTime_{};
};