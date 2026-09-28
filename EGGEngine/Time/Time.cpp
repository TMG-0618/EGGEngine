#include "Time.h"

#include <chrono>
#include <algorithm>

Time* Time::GetInstance() {

	static Time instance;

	return &instance;
}

namespace {

	using Clock = std::chrono::steady_clock;

	Clock::time_point previousTime;

}

void Time::Initialize() {

	deltaTime_ = 1.0f / 60.0f;
	gameDeltaTime_ = 1.0f / 60.0f;

	timeScale_ = 1.0f;

	fps_ = 60.0f;

	fpsFrameCount_ = 0;
	fpsUpdateInterval_ = 30;
	fpsElapsedTime_ = 0.0f;

	previousTime = Clock::now();
}

void Time::Update() {

	Clock::time_point currentTime = Clock::now();

	deltaTime_ =
		std::chrono::duration<float>(
			currentTime - previousTime
		).count();

	previousTime = currentTime;

	// TimeScaleを適用
	gameDeltaTime_ = deltaTime_ * timeScale_;


	// =========================================================
	// FPS計測
	// =========================================================

	fpsElapsedTime_ += deltaTime_;
	fpsFrameCount_++;

	if (fpsFrameCount_ >= fpsUpdateInterval_) {

		if (fpsElapsedTime_ > 0.0f) {
			fps_ =
				static_cast<float>(fpsFrameCount_)
				/ fpsElapsedTime_;
		}

		fpsFrameCount_ = 0;
		fpsElapsedTime_ = 0.0f;
	}
}

float Time::GetDeltaTime() const {

	return deltaTime_;
}

float Time::GetGameDeltaTime() const {

	return gameDeltaTime_;
}

float Time::GetFPS() const {

	return fps_;
}

void Time::SetTimeScale(float timeScale) {

	timeScale_ = timeScale;
}

float Time::GetTimeScale() const {

	return timeScale_;
}

void Time::SetFPSUpdateInterval(int frameCount) {

	if (frameCount < 1) {
		frameCount = 1;
	}

	fpsUpdateInterval_ = frameCount;

	// 設定変更時に現在の計測をリセット
	fpsFrameCount_ = 0;
	fpsElapsedTime_ = 0.0f;
}

int Time::GetFPSUpdateInterval() const {

	return fpsUpdateInterval_;
}