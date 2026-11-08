#include "EGGEngine/SceneManager/EngineScreens.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <externals/nlohmann/json.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include "EGGEngine/Core/ProjectSettings.h"
#include "EGGEngine/Renderer/Renderer.h"
#include "EGGEngine/Sprite/Sprite.h"
#include "EGGEngine/UI/UIPlatform.h"
#include "EGGEngine/Core/BootSplash.h"
#include "EGGEngine/Core/EggIntroAnimation.h"
#include "EGGEngine/Renderer/Intro/LogoIntro3D.h"
#include "EGGEngine/Input/Input.h"
#include "EGGEngine/WindowApp/WindowApp.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Light/Light.h"
#include "EGGEngine/Model/Model.h"
#include "EGGEngine/WorldTransform/WorldTransform.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"

namespace EGGEngine {

    namespace {
        constexpr float kWidth = UIPlatform::kReferenceWidth;
        constexpr float kHeight = UIPlatform::kReferenceHeight;
        constexpr float kPi = 3.14159265358979f;
        constexpr double kFrameInterval = 1.0 / 30.0;   // 読み込み中に描く間隔 (秒)
        constexpr size_t kSpriteCount = 32;

        float Smooth(float t) { t = (std::clamp)(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
        constexpr float kIntroHold = EggIntro::kReleaseHold;    // 2D の卵 : ロゴが消え始める (飛ばすとここへ)
        constexpr float kIntroEnd = EggIntro::kReleaseEnd;      // 2D の卵 : ロゴが消え終わる (この後、真っ暗)
        constexpr const char* kStatsPath = "Library/LoadingStats.json";
        constexpr const char* kFont = "Yu Gothic UI";
        const float kWhite[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

        std::map<std::string, int>& Stats() {
            static std::map<std::string, int> stats;
            return stats;
        }

        float Clamp01(float v) { return (std::clamp)(v, 0.0f, 1.0f); }
    }

    EngineScreens* EngineScreens::Get() {
        static EngineScreens instance;
        return &instance;
    }

    EngineScreens::~EngineScreens() = default;

    double EngineScreens::Now() const {
        using namespace std::chrono;
        return duration<double>(steady_clock::now().time_since_epoch()).count();
    }

    bool EngineScreens::ShouldShowLoading() const {
        const LoadingScreenSettings& s = ProjectSettings::Get().loadingScreen;
#ifdef EGG_EDITOR
        return s.enabled && s.showInEditor;
#else
        return s.enabled;
#endif
    }

    bool EngineScreens::IsCovering() const {
        return mode_ != Mode::None;
    }

    // ============================================================
    // 描画に使うもの (テクスチャを作るので、描画の途中では呼ばない)
    // ============================================================
    void EngineScreens::EnsureResources() {
        const bool wasRendering = rendering_;
        rendering_ = true;      // ここで画像を読んでも Tick が描かないように
        if (!resourcesReady_) {
            float w = 0.0f, h = 0.0f;
            UIPlatform::LoadTexture(UIPlatform::kWhiteTexturePath, white_, w, h);
            // ぼかした丸 (くるくる回る印の 1 粒)
            constexpr int kDot = 32;
            std::vector<uint8_t> rgba(kDot * kDot * 4);
            for (int y = 0; y < kDot; ++y) for (int x = 0; x < kDot; ++x) {
                const float dx = (x + 0.5f) / kDot * 2.0f - 1.0f, dy = (y + 0.5f) / kDot * 2.0f - 1.0f;
                const float a = Clamp01((1.0f - std::sqrt(dx * dx + dy * dy)) * 6.0f);
                uint8_t* p = &rgba[(static_cast<size_t>(y) * kDot + x) * 4];
                p[0] = p[1] = p[2] = 255;
                p[3] = static_cast<uint8_t>(a * 255.0f);
            }
            dot_ = UIPlatform::CreateTextureRGBA(rgba.data(), kDot, kDot, "EngineScreensDot");
            while (sprites_.size() < kSpriteCount) sprites_.push_back(Sprite::Create(white_, { 0.0f, 0.0f }));
            resourcesReady_ = true;
        }
        const ProjectSettings& settings = ProjectSettings::Get();
        // 背景の画像 (設定が変わったら読み直す。読み込んだ画像は共有なので解放しない)
        if (backgroundPath_ != settings.loadingScreen.image) {
            backgroundPath_ = settings.loadingScreen.image;
            background_ = UIPlatform::kInvalidTexture;
            float w = 0.0f, h = 0.0f;
            if (!backgroundPath_.empty() && !UIPlatform::LoadTexture(backgroundPath_, background_, w, h)) background_ = UIPlatform::kInvalidTexture;
        }
        // 文字
        if (textValue_ != settings.loadingScreen.text || text_ == UIPlatform::kInvalidTexture) {
            UIPlatform::ReleaseTexture(text_);
            text_ = UIPlatform::kInvalidTexture;
            textValue_ = settings.loadingScreen.text;
            if (!textValue_.empty()) text_ = UIPlatform::CreateTextTexture(textValue_, kFont, 34, true, 0, textSize_[0], textSize_[1]);
        }
        rendering_ = wasRendering;
    }

    void EngineScreens::ReleaseTexts() {
        UIPlatform::ReleaseTexture(text_);
        UIPlatform::ReleaseTexture(tip_);
        text_ = tip_ = UIPlatform::kInvalidTexture;
        textValue_.clear();
        tipValue_.clear();
    }

    void EngineScreens::Finalize() {
        mode_ = Mode::None;
        stage_ = Stage::None;
        ReleaseTexts();
        UIPlatform::ReleaseTexture(dot_);
        dot_ = UIPlatform::kInvalidTexture;
        sprites_.clear();
        white_ = background_ = UIPlatform::kInvalidTexture;
        backgroundPath_.clear();
        resourcesReady_ = false;
        for (uint32_t& handle : intro_) handle = UIPlatform::kInvalidTexture;     // 読み込んだ画像は共有なので解放しない
        introLoaded_ = false;
        if (logo3D_) logo3D_->Finalize();
        logo3D_.reset();
        use3D_ = false;
        ReleasePreScreen();
        preCamera_.reset();
        preLight_.reset();
    }

    // ============================================================
    // ローディング画面
    // ============================================================
    void EngineScreens::BeginLoading(const std::string& sceneKey) {
        if (BootSplash::IsActive()) return;     // 起動画面 (別ウィンドウ) が出ている間は、そちらで見せる
        if (mode_ == Mode::Intro) return;       // 起動演出の間は、起動演出のまま
        if (!ShouldShowLoading()) return;
        const LoadingScreenSettings& settings = ProjectSettings::Get().loadingScreen;
        mode_ = Mode::Loading;
        stage_ = Stage::Sync;
        preview_ = false;
        sceneKey_ = sceneKey;
        loadedCount_ = 0;
        LoadStats();
        auto it = Stats().find(sceneKey_);
        expectedCount_ = it != Stats().end() ? it->second : 0;
        EnsureResources();
        // ヒント : 毎回 1 つ選ぶ
        const bool wasRendering = rendering_;
        rendering_ = true;
        UIPlatform::ReleaseTexture(tip_);
        tip_ = UIPlatform::kInvalidTexture;
        tipValue_.clear();
        if (!settings.tips.empty()) {
            static std::mt19937 random{ std::random_device{}() };
            tipValue_ = settings.tips[std::uniform_int_distribution<size_t>(0, settings.tips.size() - 1)(random)];
            if (!tipValue_.empty()) tip_ = UIPlatform::CreateTextTexture(tipValue_, kFont, 24, false, 0, tipSize_[0], tipSize_[1]);
        }
        rendering_ = wasRendering;
        startTime_ = Now();
        lastPresent_ = startTime_;
    }

    void EngineScreens::EndLoading() {
        if (mode_ != Mode::Loading || stage_ != Stage::Sync) return;
        // 次に同じシーンを読むときの進み具合に使う
        if (!sceneKey_.empty() && loadedCount_ > 0) {
            Stats()[sceneKey_] = loadedCount_;
            SaveStats();
        }
        const float delay = ProjectSettings::Get().loadingScreen.showDelay;
        if (Now() - startTime_ < delay) {
            // すぐ読み終わった : 一度も出していないので、そのまま終わる
            mode_ = Mode::None;
            stage_ = Stage::None;
            return;
        }
        stage_ = Stage::Overlay;
        overlayTime_ = 0.0;
    }

    void EngineScreens::Tick(const char* detail) {
        if (BootSplash::IsActive()) {
            BootSplash::Tick(detail ? std::string(detail) : std::string());
            return;
        }
        EngineScreens* self = Get();
        if (self->rendering_ || self->mode_ != Mode::Loading || self->stage_ != Stage::Sync) return;
        ++self->loadedCount_;
        const double now = self->Now();
        if (now - self->lastPresent_ < kFrameInterval) return;
        if (self->mode_ == Mode::Loading && now - self->startTime_ < ProjectSettings::Get().loadingScreen.showDelay) return;
        self->PresentFrame();
    }

    // ============================================================
    // プレビュー (エディタ)
    // ============================================================
    void EngineScreens::PreviewLoading(float seconds) { pendingPreview_ = true; previewLength_ = (std::max)(seconds, 0.1f); }
    void EngineScreens::PreviewBootIntro() { pendingIntroPreview_ = true; }
    void EngineScreens::PreviewPreScreen(int index) { pendingPrePreview_ = index < 0 ? -1 : index; }
    void EngineScreens::HoldPreScreen(int index) { holdRequest_ = index; }

    // ============================================================
    // エンブレムの前の画面
    // ============================================================
    int EngineScreens::NextEnabledPreScreen(int from) {
        const auto& screens = ProjectSettings::Get().bootScreen.preScreens;
        const int count = (std::min)(static_cast<int>(screens.size()), BootScreenSettings::kMaxPreScreens);
        for (int i = (std::max)(from, 0); i < count; ++i) if (screens[i].enabled) return i;
        return -1;
    }

    float EngineScreens::PreScreenVisibility(float t) const {
        const auto& screens = ProjectSettings::Get().bootScreen.preScreens;
        if (preIndex_ < 0 || preIndex_ >= static_cast<int>(screens.size())) return 0.0f;
        const BootPreScreen& s = screens[preIndex_];
        const float fadeIn = (std::max)(s.fadeIn, 0.0f), hold = (std::max)(s.hold, 0.0f), fadeOut = (std::max)(s.fadeOut, 0.0f);
        if (t < fadeIn) return Smooth(t / (std::max)(fadeIn, 0.001f));
        if (t < fadeIn + hold) return 1.0f;
        return 1.0f - Smooth((t - fadeIn - hold) / (std::max)(fadeOut, 0.001f));
    }

    void EngineScreens::ReleasePreScreen() {
        for (PreScreenText& text : preTexts_) UIPlatform::ReleaseTexture(text.texture);
        preTexts_.clear();
        preModels_.clear();
        preTransforms_.clear();
        preImage_ = UIPlatform::kInvalidTexture;     // 読み込んだ画像は共有なので解放しない
        preSignature_.clear();
    }

    bool EngineScreens::PreparePreScreen(int index) {
        const auto& screens = ProjectSettings::Get().bootScreen.preScreens;
        if (index < 0 || index >= static_cast<int>(screens.size())) return false;
        const BootPreScreen& s = screens[index];
        // 中身が同じなら、作り直さない (編集しながらのプレビューで、変えたときだけ作り直す)
        const std::string signature = std::to_string(index) + ProjectSettingsJson::WritePreScreen(s).dump();
        if (signature == preSignature_ && preIndex_ == index) return true;

        EnsureResources();
        const bool wasRendering = rendering_;
        rendering_ = true;      // ここで読んでも Tick が描かないように
        ReleasePreScreen();
        preSignature_ = signature;
        preIndex_ = index;
        if (!preCamera_) { preCamera_ = std::make_unique<Camera>(); preCamera_->Initialize(); }
        if (!preLight_) { preLight_ = std::make_unique<Light>(); preLight_->Initialize(); }
        // 背景の画像
        if (!s.image.empty()) {
            float w = 0.0f, h = 0.0f;
            if (!UIPlatform::LoadTexture(s.image, preImage_, w, h)) preImage_ = UIPlatform::kInvalidTexture;
        }
        // 文字 (白い文字のテクスチャ。色は描くときに掛ける)
        for (const BootPreScreenText& t : s.texts) {
            PreScreenText text;
            std::string font = t.font.empty() ? std::string(kFont) : t.font;
            if (!t.fontFile.empty()) {
                const std::string loaded = UIPlatform::LoadFontFile(t.fontFile);
                if (!loaded.empty()) font = loaded;
            }
            const int pixelSize = (std::max)(1, static_cast<int>(std::lround(t.size)));
            if (!t.text.empty()) {
                text.texture = UIPlatform::CreateTextTexture(t.text, font, pixelSize, t.bold, (std::clamp)(t.align, 0, 2), text.size[0], text.size[1]);
            }
            preTexts_.push_back(text);
        }
        // モデル
        for (const BootPreScreenModel& m : s.models) {
            std::unique_ptr<Model> model;
            if (!m.model.empty()) {
                const std::filesystem::path path(m.model);
                std::error_code ec;
                if (std::filesystem::exists(path, ec)) {
                    model = Model::CreateFromOBJ(path.filename().string(), path.parent_path().generic_string());
                }
            }
            if (model) model->SetColor(Vector4{ m.color[0], m.color[1], m.color[2], m.color[3] });
            auto transform = std::make_unique<WorldTransform>();
            transform->Initialize();
            preModels_.push_back(std::move(model));
            preTransforms_.push_back(std::move(transform));
        }
        rendering_ = wasRendering;
        return true;
    }

    void EngineScreens::ShowGameWindowOnce() {
        if (windowShown_) return;
        // 最初の絵を出してから、ウィンドウを見せる (白いウィンドウが一瞬見えないように)
        if (HWND hwnd = WindowApp::GetInstance()->GetHwnd()) {
            ShowWindow(hwnd, SW_SHOW);
            SetForegroundWindow(hwnd);
        }
        windowShown_ = true;
    }

    void EngineScreens::PlayPreScreens() {
        EnsureResources();
        for (int index = NextEnabledPreScreen(0); index >= 0 && !quitRequested_; index = NextEnabledPreScreen(index + 1)) {
            if (!PreparePreScreen(index)) continue;
            const BootPreScreen s = ProjectSettings::Get().bootScreen.preScreens[index];
            const double length = s.Length();
            mode_ = Mode::PreScreen;
            stage_ = Stage::Sync;
            preview_ = false;
            const double start = Now();
            double offset = 0.0;        // 飛ばしたとき、時間を進める分
            while (!quitRequested_) {
                const double t = Now() - start + offset;
                if (t >= length) break;
                Input::GetInstance()->Update();
                // 飛ばす : フェードアウトの始まりへ
                const double fadeOutStart = static_cast<double>(s.fadeIn) + s.hold;
                if (s.skippable && t > 0.3 && t < fadeOutStart && AnySkipPressed()) offset += fadeOutStart - t;
                preTime_ = Now() - start + offset;
                PresentFrame();
                ShowGameWindowOnce();
            }
        }
        ReleasePreScreen();
        preIndex_ = -1;
        mode_ = Mode::None;
        stage_ = Stage::None;
    }

    // 今の画面の t 秒の絵 : 背景 → 3D モデル → 文字 → フェード (起動演出の背景の色を重ねる)
    void EngineScreens::RenderPreScreen(float t) {
        const auto& screens = ProjectSettings::Get().bootScreen.preScreens;
        if (preIndex_ < 0 || preIndex_ >= static_cast<int>(screens.size())) return;
        const BootPreScreen& s = screens[preIndex_];
        const float visibility = PreScreenVisibility(t);
        size_t index = 0;

        // ---- 背景 ----
        UIPlatform::BeginDraw();
        if (preImage_ != UIPlatform::kInvalidTexture) {
            DrawQuad(index, preImage_, kWidth * 0.5f, kHeight * 0.5f, kWidth, kHeight, s.background, 1.0f);
        } else {
            const float color[4] = { s.background[0], s.background[1], s.background[2], 1.0f };
            DrawQuad(index, white_, kWidth * 0.5f, kHeight * 0.5f, kWidth, kHeight, color, 1.0f);
        }
        UIPlatform::EndDraw();

        // ---- 3D モデル (奥行きは消してから。後ろのシーンに隠れないように) ----
        bool anyModel = false;
        for (const auto& model : preModels_) anyModel |= (model != nullptr);
        if (anyModel && preCamera_ && preLight_) {
            DirectXCommon* dx = DirectXCommon::GetInstance();
            dx->GetCommandList()->ClearDepthStencilView(dx->GetDSVHandle(), D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
            Camera& camera = *preCamera_;
            const Vector3 eye{ s.cameraPosition[0], s.cameraPosition[1], s.cameraPosition[2] };
            const float dx3 = s.cameraTarget[0] - eye.x, dy3 = s.cameraTarget[1] - eye.y, dz3 = s.cameraTarget[2] - eye.z;
            const float horizontal = std::sqrt(dx3 * dx3 + dz3 * dz3);
            camera.translate = eye;
            camera.rotate = Vector3{ -std::atan2(dy3, horizontal), std::atan2(dx3, dz3), 0.0f };
            camera.fovY = (std::clamp)(s.cameraFov, 0.05f, 3.0f);
            camera.aspectRatio = kWidth / kHeight;
            camera.screenCenter = { 0.5f, 0.5f };
            camera.UpdateMatrix();
            camera.TransferMatrix();
            Light& light = *preLight_;
            light.SetColor(Vector4{ 1.0f, 1.0f, 1.0f, 1.0f });
            Vector3 direction{ s.lightDirection[0], s.lightDirection[1], s.lightDirection[2] };
            const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
            direction = length > 1e-4f ? Vector3{ direction.x / length, direction.y / length, direction.z / length } : Vector3{ 0.0f, -1.0f, 0.0f };
            light.SetDirection(direction);
            light.SetIntensity((std::max)(s.lightIntensity, 0.0f));
            light.SetLightingMode(LightingMode::kHalfLambert);
            light.SetMinBrightness(s.lightAmbient);
            light.SetPointLightCount(0);
            light.SetSpotLightCount(0);
            constexpr float kDegToRad = kPi / 180.0f;
            for (size_t i = 0; i < preModels_.size() && i < s.models.size(); ++i) {
                if (!preModels_[i]) continue;
                const BootPreScreenModel& m = s.models[i];
                WorldTransform& transform = *preTransforms_[i];
                transform.translate_ = Vector3{ m.position[0], m.position[1], m.position[2] };
                transform.SetRotateEuler(Vector3{ m.rotation[0] * kDegToRad, (m.rotation[1] + m.spin * t) * kDegToRad, m.rotation[2] * kDegToRad });
                transform.scale_ = Vector3{ m.scale, m.scale, m.scale };
                transform.TransferMatrix();
                preModels_[i]->Draw(transform, camera, light);
            }
        }

        // ---- 文字・フェード ----
        UIPlatform::BeginDraw();
        for (size_t i = 0; i < preTexts_.size() && i < s.texts.size(); ++i) {
            const PreScreenText& text = preTexts_[i];
            if (text.texture == UIPlatform::kInvalidTexture) continue;
            const BootPreScreenText& data = s.texts[i];
            DrawQuad(index, text.texture, data.position[0], data.position[1], text.size[0], text.size[1], data.color, 1.0f);
        }
        // フェード : 起動演出の背景の色 (エンブレムの前後とつながるように) を、見えていない分だけ重ねる
        const float* boot = ProjectSettings::Get().bootScreen.background;
        const float cover[4] = { boot[0], boot[1], boot[2], 1.0f };
        DrawQuad(index, white_, kWidth * 0.5f, kHeight * 0.5f, kWidth, kHeight, cover, 1.0f - visibility);
        UIPlatform::EndDraw();
    }

    // ============================================================
    // 起動演出 (Release)
    // ============================================================
    bool EngineScreens::AnySkipPressed() {
        Input* input = Input::GetInstance();
        static const uint8_t kKeys[] = { DIK_SPACE, DIK_RETURN, DIK_ESCAPE, DIK_Z, DIK_X, DIK_J, DIK_K };
        for (uint8_t key : kKeys) if (input->IsKeyTriggered(key)) return true;
        if (input->IsMouseButtonTriggered(Input::MouseButton::Left)) return true;
        return input->IsGamePadButtonTriggered(Input::GamePadButton::A) || input->IsGamePadButtonTriggered(Input::GamePadButton::B)
            || input->IsGamePadButtonTriggered(Input::GamePadButton::Start);
    }

    bool EngineScreens::EnsureIntroResources() {
        EnsureResources();
        if (!introLoaded_) {
            const bool wasRendering = rendering_;
            rendering_ = true;
            for (int i = 0; i < EggIntro::kImageCount; ++i) {
                intro_[i] = UIPlatform::kInvalidTexture;
                const char* name = EggIntro::FileName(static_cast<EggIntro::Image>(i));
                if (!name) continue;
                const std::string path = std::string(EggIntro::kDirectory) + name + ".png";
                float w = 0.0f, h = 0.0f;
                // 光は、重ね方 (sRGB の画面での半透明) に合わせて、透明度の付け方を変えた画像があればそちらを使う
                //   (同じ画像のままだと、エディタの起動画面よりも広く・明るく光って見える)
                if (i == EggIntro::kGlow) {
                    std::error_code ec;
                    const std::string linearPath = std::string(EggIntro::kDirectory) + "glow_linear.png";
                    if (std::filesystem::exists(linearPath, ec) && UIPlatform::LoadTexture(linearPath, intro_[i], w, h)) continue;
                }
                if (!UIPlatform::LoadTexture(path, intro_[i], w, h)) intro_[i] = UIPlatform::kInvalidTexture;
            }
            // 3D ロゴ (データ・テクスチャ・シェーダが揃っていれば使う)
            if (!logo3D_) logo3D_ = std::make_unique<LogoIntro3D>();
            use3D_ = logo3D_->Load();
            rendering_ = wasRendering;
            introLoaded_ = true;
        }
        return use3D_ || intro_[EggIntro::kEgg] != UIPlatform::kInvalidTexture;
    }

    float EngineScreens::IntroHold() const { return use3D_ ? LogoIntro3D::kHold : kIntroHold; }
    float EngineScreens::IntroEnd() const { return use3D_ ? LogoIntro3D::kEnd : kIntroEnd; }

    void EngineScreens::PlayBootIntro() {
        if (!ProjectSettings::Get().bootScreen.enabled) return;
        // エンブレムの前の画面 (あれば)
        PlayPreScreens();
        if (quitRequested_) return;
        if (!EnsureIntroResources()) return;        // 画像 / 3D のデータが無ければ演出しない
        const float introHold = IntroHold(), introEnd = IntroEnd();
        mode_ = Mode::Intro;
        stage_ = Stage::Sync;
        preview_ = false;
        startTime_ = Now();
        double offset = 0.0;        // 飛ばしたとき、時間を進める分
        const bool skippable = ProjectSettings::Get().bootScreen.skippable;    // false : 最後まで流す
        while (!quitRequested_) {
            const double t = Now() - startTime_ + offset;
            if (t >= introEnd) break;
            Input::GetInstance()->Update();
            if (skippable && t > 0.3 && t < introHold && AnySkipPressed()) offset += introHold - t;
            introTime_ = Now() - startTime_ + offset;
            PresentFrame();
            ShowGameWindowOnce();       // 最初の真っ暗な絵を出してから、ウィンドウを見せる
        }
        // 最後は真っ暗な絵にしておく (この後シーンを読む間、これが出ている)
        introTime_ = introEnd;
        PresentFrame();
        stage_ = Stage::Black;
    }

    void EngineScreens::EndBootIntro() {
        if (mode_ != Mode::Intro || stage_ != Stage::Black) return;
        stage_ = Stage::Overlay;
        introTime_ = IntroEnd();
    }

    // 起動演出の t 秒の絵 (動きは EggIntroAnimation)
    void EngineScreens::RenderIntro(float t, float blackAlpha) {
        // 背景 (暗転) は、エディタの起動画面と同じ色 (Project Settings の Boot Screen の Background)
        const float* background = ProjectSettings::Get().bootScreen.background;
        const float black[4] = { background[0], background[1], background[2], 1.0f };
        size_t index = 0;
        if (use3D_) {
            // 3D ロゴは Render() で先に描いてある。ここでは、ロゴが消えていく暗転と、その後の暗転が明ける所だけ
            const float alpha = t < LogoIntro3D::kEnd ? Smooth((t - LogoIntro3D::kHold) / (LogoIntro3D::kEnd - LogoIntro3D::kHold)) : blackAlpha;
            DrawQuad(index, white_, kWidth * 0.5f, kHeight * 0.5f, kWidth, kHeight, black, alpha);
            return;
        }
        DrawQuad(index, white_, kWidth * 0.5f, kHeight * 0.5f, kWidth, kHeight, black, blackAlpha);
        if (t >= kIntroEnd) return;
        static std::vector<EggIntro::Item> items;
        EggIntro::Release(t, items);
        const float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        const float chip[4] = { 1.0f, 0.75f, 0.35f, 1.0f };
        for (const EggIntro::Item& item : items) {
            const bool isChip = item.image == EggIntro::kChip;
            const uint32_t texture = isChip ? dot_ : intro_[item.image];
            DrawQuad(index, texture, item.cx, item.cy, item.w, item.h, isChip ? chip : white, item.alpha, item.rotation * kPi / 180.0f);
        }
    }

    // ============================================================
    // 毎フレーム
    // ============================================================
    void EngineScreens::Update(float realDeltaTime) {
        const float dt = (std::clamp)(realDeltaTime, 0.0f, 1.0f / 30.0f);     // 読み込み直後の長いフレームで、一気に消えないように

        // ---- エンブレムの前の画面のプレビュー (エディタ) ----
        if (pendingPrePreview_ != -2) {
            const int request = pendingPrePreview_;
            pendingPrePreview_ = -2;
            preAll_ = request < 0;
            const int index = preAll_ ? NextEnabledPreScreen(0) : request;
            if (PreparePreScreen(index)) {
                mode_ = Mode::PreScreen;
                stage_ = Stage::Overlay;
                preview_ = true;
                holding_ = false;
                preTime_ = 0.0;
            }
        }
        {
            const int hold = holdRequest_;
            holdRequest_ = -1;
            if (hold >= 0 && (mode_ == Mode::None || mode_ == Mode::PreScreen) && PreparePreScreen(hold)) {
                // 出し続ける (フェードしきった状態)
                mode_ = Mode::PreScreen;
                stage_ = Stage::Overlay;
                preview_ = true;
                holding_ = true;
                const auto& screens = ProjectSettings::Get().bootScreen.preScreens;
                preTime_ = (std::max)(screens[hold].fadeIn, 0.0f);
            } else if (holding_) {
                // 頼まれなくなったら消す
                holding_ = false;
                if (mode_ == Mode::PreScreen) { mode_ = Mode::None; stage_ = Stage::None; preview_ = false; }
            }
        }
        if (mode_ == Mode::PreScreen && stage_ == Stage::Overlay && !holding_) {
            PreparePreScreen(preIndex_);    // 編集したら、すぐ反映する
            const auto& screens = ProjectSettings::Get().bootScreen.preScreens;
            const bool valid = preIndex_ >= 0 && preIndex_ < static_cast<int>(screens.size());
            if (valid && screens[preIndex_].skippable && preTime_ > 0.3 &&
                preTime_ < screens[preIndex_].fadeIn + screens[preIndex_].hold && AnySkipPressed()) {
                preTime_ = screens[preIndex_].fadeIn + screens[preIndex_].hold;
            }
            preTime_ += dt;
            if (!valid || preTime_ >= screens[preIndex_].Length()) {
                const int next = preAll_ && valid ? NextEnabledPreScreen(preIndex_ + 1) : -1;
                if (next >= 0 && PreparePreScreen(next)) {
                    preTime_ = 0.0;
                } else {
                    mode_ = Mode::None;
                    stage_ = Stage::None;
                    preview_ = false;
                }
            }
            return;
        }
        if (mode_ == Mode::PreScreen) return;
        if (pendingIntroPreview_) {
            pendingIntroPreview_ = false;
            if (EnsureIntroResources()) {
                mode_ = Mode::Intro;
                stage_ = Stage::Overlay;
                preview_ = true;
                introTime_ = 0.0;
            }
        }
        if (pendingPreview_) {
            EnsureResources();
            preview_ = true;
            stage_ = Stage::Overlay;
            mode_ = Mode::Loading;
            overlayTime_ = 0.0;
            expectedCount_ = 0;
            const auto& tips = ProjectSettings::Get().loadingScreen.tips;
            UIPlatform::ReleaseTexture(tip_);
            tip_ = UIPlatform::kInvalidTexture;
            tipValue_ = tips.empty() ? std::string() : tips.front();
            if (!tipValue_.empty()) tip_ = UIPlatform::CreateTextTexture(tipValue_, kFont, 24, false, 0, tipSize_[0], tipSize_[1]);
            pendingPreview_ = false;
        }
        if (mode_ == Mode::None || stage_ != Stage::Overlay) return;
        EnsureResources();      // 設定を変えたら (文字・画像)、すぐ反映する

        if (mode_ == Mode::Intro) {
            // プレビューは演出を最後まで。どちらも最後に暗転が明ける
            if (preview_ && introTime_ < IntroHold() && AnySkipPressed()) introTime_ = IntroHold();
            introTime_ += dt;
            if (introTime_ >= IntroEnd() + (std::max)(ProjectSettings::Get().bootScreen.fadeOut, 0.01f)) { mode_ = Mode::None; stage_ = Stage::None; preview_ = false; }
            return;
        }
        const LoadingScreenSettings& s = ProjectSettings::Get().loadingScreen;
        overlayTime_ += dt;
        const double end = (preview_ ? previewLength_ : 0.0) + s.fadeOut;
        if (overlayTime_ >= end) { mode_ = Mode::None; stage_ = Stage::None; }
    }

    void EngineScreens::Draw() {
        if (mode_ == Mode::None || stage_ != Stage::Overlay || !resourcesReady_) return;
        Render();
    }

    // 読み込みの途中 : メッセージを処理して (ウィンドウが固まらないように)、1 フレーム描いて出す
    void EngineScreens::PresentFrame() {
        if (!resourcesReady_) return;
        rendering_ = true;
        MSG msg{};
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                // 閉じられた : 読み込みが終わってから、いつもの終了処理に任せる
                quitRequested_ = true;
                PostQuitMessage(static_cast<int>(msg.wParam));
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Renderer* renderer = Renderer::GetInstance();
        renderer->BeginFrame();
        Render();
        renderer->EndFrame();
        renderer->Composite();
        renderer->Present();
        lastPresent_ = Now();
        rendering_ = false;
    }

    // ============================================================
    // 絵
    // ============================================================
    void EngineScreens::Render() {
        if (mode_ == Mode::PreScreen) {
            RenderPreScreen(static_cast<float>(preTime_));
            return;
        }
        // 3D ロゴは UI (スプライト) より先に描く (画面全体を覆う)
        if (mode_ == Mode::Intro && use3D_ && logo3D_ && introTime_ < IntroEnd()) logo3D_->Render(static_cast<float>(introTime_));
        UIPlatform::BeginDraw();
        if (mode_ == Mode::Intro) {
            const float t = static_cast<float>(introTime_);
            const float blackAlpha = 1.0f - Smooth((t - IntroEnd()) / (std::max)(ProjectSettings::Get().bootScreen.fadeOut, 0.01f));
            RenderIntro(t, blackAlpha);
        } else if (mode_ == Mode::Loading) {
            const LoadingScreenSettings& s = ProjectSettings::Get().loadingScreen;
            float alpha = 1.0f;
            float progress = -1.0f;     // -1 = 分からない
            if (stage_ == Stage::Overlay) {
                const double fadeStart = preview_ ? previewLength_ : 0.0;
                if (overlayTime_ > fadeStart) alpha = 1.0f - Clamp01(static_cast<float>((overlayTime_ - fadeStart) / (std::max)(s.fadeOut, 0.001f)));
                progress = preview_ ? Clamp01(static_cast<float>(overlayTime_ / previewLength_)) : 1.0f;
            } else if (expectedCount_ > 0) {
                progress = (std::min)(static_cast<float>(loadedCount_) / expectedCount_, 0.98f);
            }
            RenderLoading(alpha);
            size_t index = 12;      // RenderLoading の後ろのスプライトを使う
            if (s.showProgress) {
                // 進み具合のバー (画面の下)。分からないときは、短いバーが流れる
                const float x0 = 80.0f, width = kWidth - 160.0f, y = 700.0f;
                const float track[4] = { s.accent[0], s.accent[1], s.accent[2], 0.22f };
                DrawQuad(index, white_, x0 + width * 0.5f, y, width, 4.0f, track, alpha);
                if (progress >= 0.0f) {
                    DrawQuad(index, white_, x0 + width * progress * 0.5f, y, width * progress, 4.0f, s.accent, alpha);
                } else {
                    const float segment = 180.0f;
                    const float head = std::fmod(static_cast<float>(Now()) * 520.0f, width + segment);
                    const float left = (std::max)(0.0f, head - segment), right = (std::min)(width, head);
                    if (right > left) DrawQuad(index, white_, x0 + (left + right) * 0.5f, y, right - left, 4.0f, s.accent, alpha);
                }
            }
        }
        UIPlatform::EndDraw();
    }

    void EngineScreens::RenderLoading(float alpha) {
        const LoadingScreenSettings& s = ProjectSettings::Get().loadingScreen;
        size_t index = 0;
        // 背景 : 画像があれば画面いっぱいに (色を掛ける)、無ければ色
        if (background_ != UIPlatform::kInvalidTexture) {
            const float tint[4] = { 1.0f, 1.0f, 1.0f, s.background[3] };
            DrawQuad(index, background_, kWidth * 0.5f, kHeight * 0.5f, kWidth, kHeight, tint, alpha);
        } else {
            DrawQuad(index, white_, kWidth * 0.5f, kHeight * 0.5f, kWidth, kHeight, s.background, alpha);
        }
        float right = 1180.0f;
        // くるくる回る印 (右下)
        if (s.showSpinner) {
            const float spin = static_cast<float>(Now()) * 2.0f * kPi * 0.9f;
            for (int i = 0; i < 8; ++i) {
                const float a = spin - i * (2.0f * kPi / 8.0f);
                DrawQuad(index, dot_, 1212.0f + std::cos(a) * 15.0f, 652.0f + std::sin(a) * 15.0f, 8.0f, 8.0f, s.accent, alpha * (1.0f - i / 9.0f));
            }
        } else {
            right = 1220.0f;
        }
        // 「Now Loading」(右下。印の左)。ゆっくり明るさが変わる
        if (text_ != UIPlatform::kInvalidTexture) {
            const float pulse = 0.75f + 0.25f * std::sin(static_cast<float>(Now()) * 3.0f);
            DrawQuad(index, text_, right - textSize_[0] * 0.5f, 652.0f, textSize_[0], textSize_[1], s.textColor, alpha * pulse);
        }
        // ヒント (左下)
        if (tip_ != UIPlatform::kInvalidTexture) {
            const float tipColor[4] = { s.textColor[0], s.textColor[1], s.textColor[2], s.textColor[3] * 0.8f };
            DrawQuad(index, tip_, 80.0f + tipSize_[0] * 0.5f, 652.0f, tipSize_[0], tipSize_[1], tipColor, alpha);
        }
    }

    // 基準解像度 (1280 x 720) の中心 (cx, cy)・大きさ (w, h) の四角を描く
    void EngineScreens::DrawQuad(size_t& index, uint32_t texture, float cx, float cy, float w, float h, const float color[4], float alpha,
        float rotation) {
        if (index >= sprites_.size() || texture == UIPlatform::kInvalidTexture || alpha <= 0.0f) { ++index; return; }
        float screenWidth = 0.0f, screenHeight = 0.0f;
        UIPlatform::GetScreenSize(screenWidth, screenHeight);
        const float sx = screenWidth / kWidth, sy = screenHeight / kHeight;
        Sprite& sprite = *sprites_[index++];
        sprite.SetTextureHandle(texture);
        sprite.SetTextureRect(Vector2{ 0.0f, 0.0f }, sprite.GetTextureActualSize());
        sprite.SetAnchorPoint(Vector2{ 0.5f, 0.5f });
        sprite.SetPosition(Vector2{ cx * sx, cy * sy });
        sprite.SetSize(Vector2{ w * sx, h * sy });
        sprite.SetScale(Vector2{ 1.0f, 1.0f });
        sprite.SetRotation(rotation);
        // 画面は sRGB (色を「明るさの割合」に直してから描かれる) なので、指定した色 (見た目の色) を同じ見た目になるように直して渡す。
        // (直さないと、暗い色が白っぽく浮いて見える)
        auto linear = [](float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); };
        sprite.SetColor(Vector4{ linear(color[0]), linear(color[1]), linear(color[2]), color[3] * alpha });
        sprite.Draw();
    }

    // ============================================================
    // 進み具合の記録
    // ============================================================
    void EngineScreens::LoadStats() {
        static bool loaded = false;
        if (loaded) return;
        loaded = true;
        std::ifstream file(kStatsPath);
        if (!file.is_open()) return;
        const nlohmann::json root = nlohmann::json::parse(file, nullptr, false);
        if (!root.is_object()) return;
        for (auto it = root.begin(); it != root.end(); ++it) {
            if (it.value().is_number_integer()) Stats()[it.key()] = it.value().get<int>();
        }
    }

    void EngineScreens::SaveStats() {
        nlohmann::json root = nlohmann::json::object();
        for (const auto& [key, count] : Stats()) root[key] = count;
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(kStatsPath).parent_path(), ec);
        std::ofstream file(kStatsPath);
        if (file.is_open()) file << root.dump(2);
    }

} // namespace EGGEngine
