#include "AL3Exam2Title.h"

using namespace EGGEngine;

AL3Exam2Title::~AL3Exam2Title() {

}

void AL3Exam2Title::Initialize() {
	camera_ = std::make_unique<Camera>();
	camera_->Initialize();
	light_ = std::make_unique<Light>();
	light_->Initialize();
	light_->SetDirection(Vector3(0.0f, 0.0f, 1.0f));

	modelTitleDash_ = Model::CreateFromOBJ("DashText.obj");
	worldTransformTitleDash_.Initialize();
	worldTransformTitleDash_.translate_ = Vector3(-1.0f, 0.0f, 0.0f);
	worldTransformTitleDash_.rotate_ = Vector3(-1.5708f, 0.0f, 0.0f);

	modelTitleBI_ = Model::CreateFromOBJ("BIText.obj");
	worldTransformTitleBI_.Initialize();
	worldTransformTitleBI_.translate_ = Vector3(-2.5f, 0.0f, 0.0f);
	worldTransformTitleBI_.rotate_ = Vector3(-1.5708f, 0.0f, 0.0f);

	modelPressStart_ = Model::CreateFromOBJ("PressSpaceStart.obj");
	worldTransformPressStart_.Initialize();
	worldTransformPressStart_.translate_ = Vector3(-3.3f, -1.5f, 0.0f);
	worldTransformPressStart_.rotate_ = Vector3(-1.5708f, 0.0f, 0.0f);

	skydomeModel_ = Model::CreateFromOBJ("skyDomeNight.obj");
	skydome_ = std::make_unique<Skydome>();
	skydome_->Initialize(skydomeModel_);
	worldTransformSkydome_.Initialize();
	worldTransformSkydome_.TransferMatrix();

	textureHandleBlack_ = TextureManager::GetInstance()->Load("resources/black.png");
	spriteBlack_ = Sprite::Create(textureHandleBlack_, { 0.0f,0.0f }, {1.0f,1.0f,1.0f,1.0f});
	spriteBlack_->SetScale({ 320.0f,180.0f });

	fadeState_ = FadeState::FadeIn;
	fadeAlpha_ = 1.0f;

	playerModel_ = Model::CreateFromOBJ("AL3Exam2Player.obj");

	worldTransformPlayerModel_.Initialize();

	worldTransformPlayerModel_.translate_ =
	{
		-3.5f,
		1.6f,
		1.0f
	};

	worldTransformPlayerModel_.rotate_ =
	{
		0.0f,
		0.0f,
		0.0f
	};

	worldTransformPlayerModel_.TransferMatrix();

	playerMoveState_ = PlayerMoveState::Stop;
	playerTargetCorner_ = 1;

	playerStopFrameCount_ = 0;

	playerCurrentDashSpeed_ = 0.0f;

	playerRotationSpeed_ = 0.0f;
	playerRotationZ_ = 0.0f;
}

void AL3Exam2Title::Update()
{
	const float deltaTime = 1.0f / 60.0f;

	// ==========================================
	// フェード処理
	// ==========================================

	switch (fadeState_)
	{
	case FadeState::FadeIn:

		fadeAlpha_ -= fadeSpeed_ * deltaTime;

		if (fadeAlpha_ <= 0.0f)
		{
			fadeAlpha_ = 0.0f;
			fadeState_ = FadeState::None;
		}

		break;

	case FadeState::None:

		if (Input::GetInstance()->IsKeyTriggered(DIK_SPACE))
		{
			fadeState_ = FadeState::FadeOut;
		}

		break;

	case FadeState::FadeOut:

		fadeAlpha_ += fadeSpeed_ * deltaTime;

		if (fadeAlpha_ >= 1.0f)
		{
			fadeAlpha_ = 1.0f;

			SceneManager::GetInstance()->RequestChange(
				SceneID::AL3Exam2);

			return;
		}

		break;
	}

	// ==========================================
// プレイヤー演出
// ==========================================

	if (fadeState_ != FadeState::FadeOut)
	{
		// ==========================================
		// 停止中
		// ==========================================

		if (playerMoveState_ == PlayerMoveState::Stop)
		{
			playerStopFrameCount_++;

			// 回転を停止
			playerRotationSpeed_ = 0.0f;

			// --------------------------------------
			// 一定時間止まったらダッシュ開始
			// --------------------------------------

			if (playerStopFrameCount_ >= playerStopFrame_)
			{
				playerStopFrameCount_ = 0;

				playerMoveState_ =
					PlayerMoveState::Dash;

				playerCurrentDashSpeed_ =
					playerDashSpeed_;

				// ----------------------------------
				// ダッシュ方向を求める
				// ----------------------------------

				Vector3 targetPosition =
					playerCorners_[playerTargetCorner_];

				Vector3 direction =
					targetPosition -
					worldTransformPlayerModel_.translate_;

				float length =
					std::sqrt(
						direction.x * direction.x +
						direction.y * direction.y);

				if (length > 0.001f)
				{
					direction.x /= length;
					direction.y /= length;
				}

				// ----------------------------------
				// ダッシュ開始時の回転方向
				// ----------------------------------

				if (std::fabs(direction.x) > 0.001f)
				{
					playerRotationSpeed_ =
						direction.x > 0.0f
						? -0.50f
						: 0.50f;
				} else
				{
					playerRotationSpeed_ =
						direction.y > 0.0f
						? 0.50f
						: -0.50f;
				}
			}
		}

		// ==========================================
		// ダッシュ中
		// ==========================================

		else if (playerMoveState_ == PlayerMoveState::Dash)
		{
			Vector3 targetPosition =
				playerCorners_[playerTargetCorner_];

			Vector3 direction =
				targetPosition -
				worldTransformPlayerModel_.translate_;

			float distance =
				std::sqrt(
					direction.x * direction.x +
					direction.y * direction.y);

			if (distance > 0.001f)
			{
				direction.x /= distance;
				direction.y /= distance;

				// ----------------------------------
				// 移動
				// ----------------------------------

				float moveAmount =
					playerCurrentDashSpeed_;

				// 角を通り過ぎないようにする
				if (moveAmount >= distance)
				{
					worldTransformPlayerModel_.translate_ =
						targetPosition;

					// ----------------------------------
					// ダッシュ終了
					// ----------------------------------

					playerCurrentDashSpeed_ = 0.0f;

					playerRotationSpeed_ = 0.0f;

					playerMoveState_ =
						PlayerMoveState::Stop;

					playerStopFrameCount_ = 0;

					// 次の角へ
					playerTargetCorner_++;

					if (playerTargetCorner_ >= 4)
					{
						playerTargetCorner_ = 0;
					}
				} else
				{
					worldTransformPlayerModel_.translate_.x +=
						direction.x * moveAmount;

					worldTransformPlayerModel_.translate_.y +=
						direction.y * moveAmount;

					// ----------------------------------
					// ダッシュ速度を減速
					// ----------------------------------

					playerCurrentDashSpeed_ =
						(std::max)(
							playerDashEndSpeed_,
							playerCurrentDashSpeed_ -
							playerDashDeceleration_);

					// ----------------------------------
					// 回転
					// ----------------------------------

					playerRotationZ_ +=
						playerRotationSpeed_;
				}
			}
		}
	}

	// ==========================================
	// プレイヤー回転
	// ==========================================

	// 元のモデル角度は変更しない
	worldTransformPlayerModel_.rotate_.x = 0.0f;
	worldTransformPlayerModel_.rotate_.y = 0.0f;

	// ダッシュ中のZ回転だけ変更
	worldTransformPlayerModel_.rotate_.z =
		playerRotationZ_;

	// ==========================================
	// フェードのアルファ更新
	// ==========================================

	spriteBlack_->SetColor(
		{ 1.0f, 1.0f, 1.0f, fadeAlpha_ }
	);

	// ==========================================
	// Transform更新
	// ==========================================

	worldTransformPressStart_.TransferMatrix();
	worldTransformTitleDash_.TransferMatrix();
	worldTransformTitleBI_.TransferMatrix();
	worldTransformPlayerModel_.TransferMatrix();

	if (Input::GetInstance()->IsKeyTriggered(DIK_ESCAPE))
	{
		RequestQuit();
	}
}

void AL3Exam2Title::Draw() {

	skydomeModel_->Draw(worldTransformSkydome_, *camera_, *light_);

	modelTitleDash_->Draw(worldTransformTitleDash_, *camera_, *light_);
	modelTitleBI_->Draw(worldTransformTitleBI_, *camera_, *light_);
	modelPressStart_->Draw(worldTransformPressStart_, *camera_, *light_);

	playerModel_->Draw(worldTransformPlayerModel_, *camera_, *light_);
	spriteBlack_->Draw();
}

void AL3Exam2Title::DrawImGui() {

#ifdef _DEBUG
	ImGui::Begin("AL3Exam2Title");

	ImGui::DragFloat3("TitleDash Translate", &worldTransformTitleDash_.translate_.x, 0.01f, -10.0f, 10.0f);
	ImGui::DragFloat3("TitleBI Translate", &worldTransformTitleBI_.translate_.x, 0.01f, -10.0f, 10.0f);
	ImGui::DragFloat3("PressStart Translate", &worldTransformPressStart_.translate_.x, 0.01f, -10.0f, 10.0f);

	ImGui::DragFloat3("TitleDash Rotate", &worldTransformTitleDash_.rotate_.x, 0.01f, -180.0f, 180.0f);
	ImGui::DragFloat3("TitleBI Rotate", &worldTransformTitleBI_.rotate_.x, 0.01f, -180.0f, 180.0f);
	ImGui::DragFloat3("PressStart Rotate", &worldTransformPressStart_.rotate_.x, 0.01f, -180.0f, 180.0f);

	ImGui::DragFloat3("PlayerModel translate", &worldTransformPlayerModel_.translate_.x, 0.01f);

	ImGui::End();

#endif

}

void AL3Exam2Title::Finalize() {
	delete modelTitleDash_;
	delete modelTitleBI_;
	delete modelPressStart_;
	delete skydomeModel_;
	delete playerModel_;
	delete spriteBlack_;
}