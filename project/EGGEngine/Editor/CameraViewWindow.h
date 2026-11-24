#pragma once
// ============================================================================
//  CameraViewWindow : 選んだカメラでシーンを見るウィンドウ (エディタだけ。Unity の Scene ビュー / Game ビューを並べるような物)
//
//  ・Windows メニューの「Camera View 1」〜「Camera View 4」。いくつでも並べられる (ドッキングもできる)
//  ・ウィンドウの上の欄で、どのカメラで見るかを選ぶ
//      ゲームのカメラ : Play 中は今使っているカメラ (CameraComponent)。編集中は最初に使うカメラ (isStarting)
//      自由カメラ     : このウィンドウだけのカメラ。画像の上で
//                       右ドラッグ = 見回す / 右ドラッグ中に W A S D (前後左右)・E Q (上下)・Shift (速く) / ホイール = 前後 / 中ドラッグ = 平行移動
//      カメラの名前   : シーンの CameraComponent を持つオブジェクト
//    → Game View を F1 (デバッグカメラ) で編集しながら、ここでゲームのカメラの見え方を確かめられる
//  ・描く物 : モデル・スカイボックス・影 (影の範囲はゲームの画面のカメラに合わせた物)
//    描かない物 : UI・ポストエフェクト・ブルーム・パーティクル・水・雨・当たり判定などの線
//  ・ウィンドウの中のクリックでの選択・ギズモはまだ無い (Game View で行う)
//
//  仕組み : EGGEngine::Run が、ゲームの画面を描き終わった後 (ImGui の前) に CameraViews::RenderAll を呼ぶ。
//           開いているウィンドウごとに、自分の RenderTexture へ SceneObjectManager::DrawView で描く。
//           DataScene が Initialize で SetSource、Finalize で ClearSource する (コードのシーンでは使えない)
// ============================================================================
#ifdef EGG_EDITOR
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "externals/imgui/imgui.h"
#include "EGGEngine/Editor/EditorWindow.h"
#include "EGGEngine/RenderTexture/RenderTexture.h"
#include "EGGEngine/Renderer/Renderer.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Light/Light.h"
#include "EGGEngine/SceneData/SceneObjectManager.h"

namespace EGGEngine {

    class CameraViewWindow;

    // 描くシーン (今の DataScene) と、開いている Camera View の一覧
    class CameraViews {
    public:
        struct Source {
            SceneObjectManager* objects = nullptr;
            Light* light = nullptr;
            const Camera* mainCamera = nullptr;     // DataScene のカメラ (ゲームのカメラが無いときに使う)
        };
        static Source& GetSource() { static Source source; return source; }
        static void SetSource(SceneObjectManager* objects, Light* light, const Camera* mainCamera) {
            GetSource() = Source{ objects, light, mainCamera };
        }
        static void ClearSource() { GetSource() = Source{}; }
        static std::vector<CameraViewWindow*>& Windows() { static std::vector<CameraViewWindow*> windows; return windows; }
        // ゲームの画面を描き終わった後・ImGui の前に呼ぶ (EGGEngine::Run)
        static inline void RenderAll();
    };

    class CameraViewWindow : public EditorWindow {
    public:
        explicit CameraViewWindow(int number) : number_(number) {
            std::snprintf(name_, sizeof(name_), "Camera View %d", number);
            isOpen_ = false;                    // はじめは閉じておく (Windows メニューから開く)
            CameraViews::Windows().push_back(this);
        }
        // 一覧からは Finalize で外す (デストラクタでは外さない : 終了時、一覧 (関数の中の static) の方が
        //   Editor (これを持っている static) より先に消えるので、消えた一覧を触ってしまう)
        ~CameraViewWindow() override = default;

        const char* GetName() const override { return name_; }

        void Finalize() override {
            auto& list = CameraViews::Windows();
            list.erase(std::remove(list.begin(), list.end(), this), list.end());
            if (rtReady_) rt_.Finalize();
            rtReady_ = false;
            camera_.Reset();
            cameraReady_ = false;
        }

        // ---------------- ImGui ----------------
        void Draw() override {
            shown_ = false;
            ImGui::SetNextWindowSize(ImVec2(480.0f, 300.0f), ImGuiCond_FirstUseEver);
            char title[64];
            std::snprintf(title, sizeof(title), "%s###CameraView%d", name_, number_);
            if (!ImGui::Begin(title, &isOpen_)) { ImGui::End(); return; }
            shown_ = true;
            const CameraViews::Source& src = CameraViews::GetSource();

            DrawToolbar(src);

            const ImVec2 avail = ImGui::GetContentRegionAvail();
            want_[0] = (std::max)(16, static_cast<int>(avail.x));
            want_[1] = (std::max)(16, static_cast<int>(avail.y));
            if (!src.objects) {
                ImGui::TextDisabled("このシーンでは使えません (データのシーン *.scene.json だけ)");
            } else if (rtReady_ && drawn_[0] > 0) {
                const ImVec2 uv1(static_cast<float>(drawn_[0]) / static_cast<float>(rt_.GetWidth()),
                                 static_cast<float>(drawn_[1]) / static_cast<float>(rt_.GetHeight()));
                const ImVec2 pos = ImGui::GetCursorScreenPos();
                ImGui::Image(static_cast<ImTextureID>(rt_.GetSRVHandle().ptr), avail, ImVec2(0.0f, 0.0f), uv1);
                // 自由カメラの操作 (画像の上で)
                ImGui::SetCursorScreenPos(pos);
                ImGui::InvisibleButton("##view", avail, ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonLeft);
                if (mode_ == kFree) UpdateFreeCamera(ImGui::IsItemHovered(), ImGui::IsItemActive());
            }
            ImGui::End();
        }

        // ---------------- 描く (CameraViews::RenderAll から) ----------------
        void Render(const CameraViews::Source& src) {
            if (!isOpen_ || !shown_ || !src.objects || !src.light) return;
            RenderTexture& scene = Renderer::GetInstance()->GetSceneTexture();
            const uint32_t width = scene.GetWidth(), height = scene.GetHeight();
            if (width == 0 || height == 0) return;
            // 描き先 : ゲームの画面と同じ大きさ (奥行きのバッファを共用するため)。ウィンドウの大きさの分だけ使う
            if (!rtReady_) { rt_.Initialize(width, height); rtReady_ = true; }
            else if (rt_.GetWidth() != width || rt_.GetHeight() != height) rt_.Resize(width, height);
            if (!cameraReady_) { camera_.Initialize(); cameraReady_ = true; }
            const int w = (std::min)(want_[0], static_cast<int>(width));
            const int h = (std::min)(want_[1], static_cast<int>(height));
            camera_.aspectRatio = static_cast<float>(w) / static_cast<float>((std::max)(h, 1));

            if (!SetupCamera(src)) return;
            camera_.weather = src.objects->GetWeatherGpu();
            camera_.puddles = src.objects->GetPuddleSetGpu();
            camera_.TransferMatrix();

            rt_.BeginRender();
            auto cmd = DirectXCommon::GetInstance()->GetCommandList();
            D3D12_VIEWPORT vp{};
            vp.Width = static_cast<float>(w);
            vp.Height = static_cast<float>(h);
            vp.MaxDepth = 1.0f;
            cmd->RSSetViewports(1, &vp);
            D3D12_RECT scissor{ 0, 0, static_cast<LONG>(w), static_cast<LONG>(h) };
            cmd->RSSetScissorRects(1, &scissor);
            src.objects->DrawView(camera_, *src.light);
            rt_.EndRender();
            drawn_[0] = w;
            drawn_[1] = h;
        }

    private:
        enum Mode { kGame = 0, kFree = 1, kObject = 2 };

        void DrawToolbar(const CameraViews::Source& src) {
            std::vector<SceneObjectManager::ViewCameraInfo> cameras;
            if (src.objects) cameras = src.objects->ListViewCameras();
            std::string current = mode_ == kGame ? "ゲームのカメラ" : (mode_ == kFree ? "自由カメラ" : "(無くなったカメラ)");
            if (mode_ == kObject) for (const auto& c : cameras) if (c.id == objectId_) current = "カメラ : " + c.name;
            ImGui::SetNextItemWidth(220.0f);
            if (ImGui::BeginCombo("##camera", current.c_str())) {
                if (ImGui::Selectable("ゲームのカメラ", mode_ == kGame)) mode_ = kGame;
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Play 中は今使っているカメラ、編集中は最初に使うカメラ");
                if (ImGui::Selectable("自由カメラ", mode_ == kFree)) {
                    if (mode_ != kFree && !freeReady_ && src.mainCamera) MatchFreeTo(src.mainCamera->GetViewMatrix());
                    mode_ = kFree;
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("このウィンドウだけのカメラ。右ドラッグで見回す、右ドラッグ中に WASD / EQ で移動、ホイールで前後、中ドラッグで平行移動");
                if (!cameras.empty()) ImGui::Separator();
                for (const auto& c : cameras) {
                    ImGui::PushID(static_cast<int>(c.id));
                    const std::string label = "カメラ : " + c.name + (c.starting ? "  (最初)" : "");
                    if (ImGui::Selectable(label.c_str(), mode_ == kObject && objectId_ == c.id)) { mode_ = kObject; objectId_ = c.id; }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
            if (mode_ == kFree) {
                ImGui::SameLine();
                if (ImGui::SmallButton("Game View に合わせる") && src.mainCamera) MatchFreeTo(src.mainCamera->GetViewMatrix());
                ImGui::SameLine();
                ImGui::SetNextItemWidth(90.0f);
                ImGui::SliderFloat("速さ", &moveSpeed_, 1.0f, 60.0f, "%.0f m/s", ImGuiSliderFlags_Logarithmic);
            }
        }

        bool SetupCamera(const CameraViews::Source& src) {
            if (mode_ == kGame) {
                if (src.objects->ApplyActiveCamera(camera_)) return true;              // Play 中のカメラ
                const uint32_t id = src.objects->FindStartingCameraObject();          // 編集中 : 最初に使うカメラ
                if (id != 0 && src.objects->ComputeViewCamera(id, camera_)) return true;
                if (!src.mainCamera) return false;                                    // カメラが無い : シーンの既定のカメラ
                camera_.translate = src.mainCamera->translate;
                camera_.rotate = src.mainCamera->rotate;
                camera_.fovY = src.mainCamera->fovY;
                camera_.nearZ = src.mainCamera->nearZ;
                camera_.farZ = src.mainCamera->farZ;
                camera_.screenCenter = src.mainCamera->screenCenter;
                camera_.UpdateMatrix();
                camera_.occlusion = CameraOcclusionGpu{};
                return true;
            }
            if (mode_ == kObject) {
                if (src.objects->ComputeViewCamera(objectId_, camera_)) return true;
                mode_ = kGame;                  // そのカメラが無くなった
                return false;
            }
            // 自由カメラ
            if (!freeReady_ && src.mainCamera) MatchFreeTo(src.mainCamera->GetViewMatrix());
            camera_.translate = freePos_;
            camera_.rotate = Vector3{ freePitch_, freeYaw_, 0.0f };
            camera_.fovY = 0.8f;
            camera_.nearZ = 0.1f;
            camera_.farZ = 2000.0f;
            camera_.screenCenter = Vector2{ 0.5f, 0.5f };
            camera_.UpdateMatrix();
            camera_.occlusion = CameraOcclusionGpu{};
            return true;
        }

        // 自由カメラを、ビュー行列の位置・向きに合わせる
        void MatchFreeTo(const Matrix4x4& view) {
            const Matrix4x4 world = Matrix4x4::Inverse(view);
            freePos_ = Vector3{ world.m[3][0], world.m[3][1], world.m[3][2] };
            const Vector3 f{ world.m[2][0], world.m[2][1], world.m[2][2] };
            freePitch_ = std::asin((std::clamp)(-f.y, -1.0f, 1.0f));
            freeYaw_ = std::atan2(f.x, f.z);
            freeReady_ = true;
        }

        void UpdateFreeCamera(bool hovered, bool active) {
            ImGuiIO& io = ImGui::GetIO();
            const float dt = io.DeltaTime;
            const Vector3 forward{ std::cos(freePitch_) * std::sin(freeYaw_), -std::sin(freePitch_), std::cos(freePitch_) * std::cos(freeYaw_) };
            const Vector3 right{ std::cos(freeYaw_), 0.0f, -std::sin(freeYaw_) };
            const Vector3 up{ 0.0f, 1.0f, 0.0f };
            auto add = [this](const Vector3& v, float k) { freePos_.x += v.x * k; freePos_.y += v.y * k; freePos_.z += v.z * k; };
            const bool look = active && ImGui::IsMouseDown(ImGuiMouseButton_Right);
            const bool pan = active && ImGui::IsMouseDown(ImGuiMouseButton_Middle);
            if (look) {
                freeYaw_ += io.MouseDelta.x * 0.005f;
                freePitch_ = (std::clamp)(freePitch_ + io.MouseDelta.y * 0.005f, -1.55f, 1.55f);
                float speed = moveSpeed_ * (io.KeyShift ? 3.0f : 1.0f) * dt;
                if (ImGui::IsKeyDown(ImGuiKey_W)) add(forward, speed);
                if (ImGui::IsKeyDown(ImGuiKey_S)) add(forward, -speed);
                if (ImGui::IsKeyDown(ImGuiKey_D)) add(right, speed);
                if (ImGui::IsKeyDown(ImGuiKey_A)) add(right, -speed);
                if (ImGui::IsKeyDown(ImGuiKey_E)) add(up, speed);
                if (ImGui::IsKeyDown(ImGuiKey_Q)) add(up, -speed);
            }
            if (pan) {
                const float k = moveSpeed_ * 0.01f;
                add(right, -io.MouseDelta.x * k);
                add(up, io.MouseDelta.y * k);
            }
            if (hovered && io.MouseWheel != 0.0f) add(forward, io.MouseWheel * moveSpeed_ * 0.15f);
        }

        int number_ = 1;
        char name_[32] = {};
        bool shown_ = false;                    // このフレームで中身が見えている (タブの裏・折りたたみなら描かない)
        int want_[2] = { 0, 0 };                // ウィンドウの中の大きさ
        int drawn_[2] = { 0, 0 };               // 描いた大きさ
        RenderTexture rt_;
        bool rtReady_ = false;
        Camera camera_;
        bool cameraReady_ = false;
        int mode_ = kGame;
        uint32_t objectId_ = 0;
        // 自由カメラ
        bool freeReady_ = false;
        Vector3 freePos_{ 0.0f, 5.0f, -15.0f };
        float freeYaw_ = 0.0f;
        float freePitch_ = 0.3f;
        float moveSpeed_ = 10.0f;
    };

    inline void CameraViews::RenderAll() {
        const Source& src = GetSource();
        if (!src.objects || !src.light) return;
        for (CameraViewWindow* w : Windows()) w->Render(src);
    }

}
#endif
