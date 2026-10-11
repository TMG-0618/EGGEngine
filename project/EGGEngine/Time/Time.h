#pragma once

class Time {
public:

	static Time* GetInstance();

	void Initialize();
	void Update();

	// Freeze game time for the requested number of rendered frames.
	void RequestHitStop(int frameCount);
	int GetHitStopFramesRemaining() const;

	// 実際の経過時間
	float GetDeltaTime() const;

	// TimeScaleを適用したゲーム内時間
	float GetGameDeltaTime() const;

	// FPS
	float GetFPS() const;

	// 時間倍率
	void SetTimeScale(float timeScale);
	float GetTimeScale() const;

	// FPS計測間隔
	void SetFPSUpdateInterval(int frameCount);
	int GetFPSUpdateInterval() const;

private:

	Time() = default;
	~Time() = default;

	Time(const Time&) = delete;
	Time& operator=(const Time&) = delete;

	float deltaTime_ = 1.0f / 60.0f;
	float gameDeltaTime_ = 1.0f / 60.0f;

	float timeScale_ = 1.0f;
	int hitStopFramesRemaining_ = 0;
	bool hitStopActiveThisFrame_ = false;

	float fps_ = 60.0f;

	// FPS計測用
	int fpsFrameCount_ = 0;
	int fpsUpdateInterval_ = 30;

	float fpsElapsedTime_ = 0.0f;
};
