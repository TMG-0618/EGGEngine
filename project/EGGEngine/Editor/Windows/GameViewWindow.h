#pragma once

#ifdef EGG_EDITOR

#include "EGGEngine/Editor/EditorWindow.h"
#include "externals/imgui/imgui.h"

#include "EGGEngine/Math/Vector/Vector2/Vector2.h"
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"

namespace EGGEngine
{

    class Camera;

    class GameViewWindow : public EditorWindow
    {
    public:

        void SetTexture(ImTextureID textureID);

        // エディタで使用するカメラを設定
        void SetCamera(Camera* camera);

        void Draw() override;

		void Update() override;

        const char* GetName() const override {
            return "Game View";
        }

        bool IsHovered() const {
            return isHovered_;
        }

        bool IsFocused() const {
            return isFocused_;
        }

        Camera* GetCamera() const { return camera_; }
        ImVec2  GetImageMin() const { return imageMin_; }

        // ==========================================
        // GameView上のマウス
        // ==========================================

        bool IsMouseOverGameImage() const {
            return isMouseOverGameImage_;
        }

        ImVec2 GetMousePositionInGameView() const {
            return mousePositionInGameView_;
        }

        ImVec2 GetGameViewImageSize() const {
            return imageSize_;
        }

        // ==========================================
        // 3D変換
        // ==========================================

        bool ScreenToWorldRay(
            const ImVec2& screenPosition,
            Vector3& outOrigin,
            Vector3& outDirection) const;

        bool GetMouseWorldRay(
            Vector3& outOrigin,
            Vector3& outDirection) const;

        bool GetMouseWorldPositionOnZPlane(
            float z,
            Vector3& outWorldPosition) const;

        bool GetMouseWorldPositionOnYPlane(
            float y,
            Vector3& outWorldPosition) const;



        bool GetVisibleWorldRect(
            Vector2& min,
            Vector2& max) const;

    private:

        ImTextureID textureID_{};

        Camera* camera_ = nullptr;

        bool isHovered_ = false;
        bool isFocused_ = false;

        bool isMouseOverGameImage_ = false;

        // GameView画像左上
        ImVec2 imageMin_{};

        // GameView画像右下
        ImVec2 imageMax_{};

        // GameView画像サイズ
        ImVec2 imageSize_{};

        // GameView画像内のマウス座標
        ImVec2 mousePositionInGameView_{};
    };

}

#endif
