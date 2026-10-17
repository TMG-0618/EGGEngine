#include "GameViewWindow.h"
#include <cfloat>
#include <algorithm>
#ifdef USE_IMGUI

#include "externals/imgui/imgui.h"
#include "EGGEngine/RenderTexture/RenderTexture.h"
#include"EGGEngine/Camera/CameraIncludeFile.h"
#include "EGGEngine/Editor/SceneEditor.h"

namespace EGGEngine
{

    void GameViewWindow::SetTexture(ImTextureID textureID)
    {
        textureID_ = textureID;
    }


    void GameViewWindow::SetCamera(Camera* camera)
    {
        camera_ = camera;
    }

	void GameViewWindow::Update()
	{
		// 特に何もしない
	}

    void GameViewWindow::Draw()
    {
        if (!ImGui::Begin(GetName(), &isOpen_))
        {
            ImGui::End();
            return;
        }

        isHovered_ = ImGui::IsWindowHovered();
        isFocused_ = ImGui::IsWindowFocused();

        // 上部: ▶ Play / ⏸ 一時停止 / ⏭ 1コマ送り / ■ 停止
        SceneEditor::GetInstance()->DrawPlayToolbar();

        isMouseOverGameImage_ = false;

        if (textureID_ != 0)
        {
            constexpr float kAspect = 1280.0f / 720.0f;

            ImVec2 avail = ImGui::GetContentRegionAvail();

            ImVec2 imageSize;

            if (avail.x / avail.y > kAspect)
            {
                imageSize.y = avail.y;
                imageSize.x = avail.y * kAspect;
            } else
            {
                imageSize.x = avail.x;
                imageSize.y = avail.x / kAspect;
            }

            ImVec2 offset(
                (avail.x - imageSize.x) * 0.5f,
                (avail.y - imageSize.y) * 0.5f);

            ImVec2 cursorPos = ImGui::GetCursorPos();

            ImGui::SetCursorPos(
                ImVec2(
                    cursorPos.x + offset.x,
                    cursorPos.y + offset.y));

            // ==========================================
            // ここがゲーム画面の左上
            // ==========================================

            imageMin_ = ImGui::GetCursorScreenPos();

            imageSize_ = imageSize;

            imageMax_ = ImVec2(
                imageMin_.x + imageSize.x,
                imageMin_.y + imageSize.y);

            ImGui::Image(
                textureID_,
                imageSize);

            // ==========================================
            // 実際のGameView画像にマウスがあるか
            // ==========================================

            isMouseOverGameImage_ =
                ImGui::IsItemHovered();

            if (isMouseOverGameImage_)
            {
                ImVec2 mousePos =
                    ImGui::GetMousePos();

                mousePositionInGameView_ = ImVec2(
                    mousePos.x - imageMin_.x,
                    mousePos.y - imageMin_.y);
            }

            SceneEditor::GetInstance()->DrawGameViewOverlay(*this);
        }

        ImGui::End();
    }

    bool GameViewWindow::ScreenToWorldRay(
        const ImVec2& screenPosition,
        Vector3& outOrigin,
        Vector3& outDirection) const
    {
        if (!camera_)
        {
            return false;
        }

        if (imageSize_.x <= 0.0f ||
            imageSize_.y <= 0.0f)
        {
            return false;
        }

        // ==========================================
        // GameView画像内座標 → 0～1
        // ==========================================

        float normalizedX =
            screenPosition.x / imageSize_.x;

        float normalizedY =
            screenPosition.y / imageSize_.y;

        // ==========================================
        // 0～1 → NDC -1～+1
        // ==========================================

        float ndcX =
            normalizedX * 2.0f - 1.0f;

        float ndcY =
            1.0f - normalizedY * 2.0f;

        // ==========================================
        // ViewProjectionの逆行列
        // ==========================================

        Matrix4x4 viewProjection =
            camera_->GetViewProjectionMatrix();

        Matrix4x4 inverseViewProjection =
            Matrix4x4::Inverse(viewProjection);

        // ==========================================
        // Near / Far の2点をWorldへ戻す
        // ==========================================

        Vector3 nearPoint =
            Matrix4x4::Transform(
                Vector3{
                    ndcX,
                    ndcY,
                    0.0f
                },
                inverseViewProjection);

        Vector3 farPoint =
            Matrix4x4::Transform(
                Vector3{
                    ndcX,
                    ndcY,
                    1.0f
                },
                inverseViewProjection);

        // ==========================================
        // Ray
        // ==========================================

        outOrigin = nearPoint;

        outDirection =
            Vector3::Normalize(
                farPoint - nearPoint);

        return true;
    }

    bool GameViewWindow::GetMouseWorldRay(
        Vector3& outOrigin,
        Vector3& outDirection) const
    {
        if (!isMouseOverGameImage_)
        {
            return false;
        }

        return ScreenToWorldRay(
            mousePositionInGameView_,
            outOrigin,
            outDirection);
    }

    bool GameViewWindow::GetMouseWorldPositionOnZPlane(
        float z,
        Vector3& outWorldPosition) const
    {
        Vector3 rayOrigin;
        Vector3 rayDirection;

        if (!GetMouseWorldRay(
            rayOrigin,
            rayDirection))
        {
            return false;
        }

        // 平行
        if (std::abs(rayDirection.z) < 0.00001f)
        {
            return false;
        }

        float t =
            (z - rayOrigin.z) /
            rayDirection.z;

        // カメラの後ろ側
        if (t < 0.0f)
        {
            return false;
        }

        outWorldPosition =
            rayOrigin + rayDirection * t;

        return true;
    }

    bool GameViewWindow::GetMouseWorldPositionOnYPlane(
        float y,
        Vector3& outWorldPosition) const
    {
        Vector3 rayOrigin;
        Vector3 rayDirection;
        if (!GetMouseWorldRay(rayOrigin, rayDirection) || std::abs(rayDirection.y) < 0.00001f) {
            return false;
        }
        const float t = (y - rayOrigin.y) / rayDirection.y;
        if (t < 0.0f) return false;
        outWorldPosition = rayOrigin + rayDirection * t;
        return true;
    }


    bool GameViewWindow::GetVisibleWorldRect(
        Vector2& min,
        Vector2& max) const
    {
        if (!camera_)
        {
            return false;
        }

        if (imageSize_.x <= 0.0f ||
            imageSize_.y <= 0.0f)
        {
            return false;
        }

        // ==========================================
        // GameViewの四隅
        // ==========================================

        const ImVec2 corners[4] =
        {
            // 左上
            { 0.0f, 0.0f },

            // 右上
            { imageSize_.x, 0.0f },

            // 左下
            { 0.0f, imageSize_.y },

            // 右下
            { imageSize_.x, imageSize_.y }
        };

        // ==========================================
        // 四隅をワールド座標へ変換
        // ==========================================

        Vector2 worldMin =
        {
            FLT_MAX,
            FLT_MAX
        };

        Vector2 worldMax =
        {
            -FLT_MAX,
            -FLT_MAX
        };

        for (const ImVec2& corner : corners)
        {
            Vector3 rayOrigin;
            Vector3 rayDirection;

            if (!ScreenToWorldRay(
                corner,
                rayOrigin,
                rayDirection))
            {
                return false;
            }

            // ==========================================
            // Z=0平面との交点を求める
            // ==========================================

            if (std::abs(rayDirection.z) < 0.00001f)
            {
                return false;
            }

            const float t =
                (0.0f - rayOrigin.z) /
                rayDirection.z;

            if (t < 0.0f)
            {
                return false;
            }

            Vector3 worldPosition =
                rayOrigin + rayDirection * t;

            // ==========================================
            // X/Yの最小・最大を更新
            // ==========================================

            worldMin.x =
                (std::min)(
                    worldMin.x,
                    worldPosition.x);

            worldMin.y =
                (std::min)(
                    worldMin.y,
                    worldPosition.y);

            worldMax.x =
                (std::max)(
                    worldMax.x,
                    worldPosition.x);

            worldMax.y =
                (std::max)(
                    worldMax.y,
                    worldPosition.y);
        }

        min = worldMin;
        max = worldMax;

        return true;
    }
}


#endif
