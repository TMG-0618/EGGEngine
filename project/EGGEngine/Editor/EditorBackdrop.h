#pragma once
// ============================================================
// EditorBackdrop : エディタのウィンドウの後ろ (どのウィンドウも置いていない所) に出す背景
//
//   Release の起動演出 (LogoIntro3D) が終わったときと同じ絵 : 暗い部屋に、クロームのエンブレムと「EGG ENGINE」。
//   床にロゴがうっすら映る (下へ行くほど薄く)。
//   ImGui の一番後ろ (GetBackgroundDrawList) に描くので、ウィンドウを全部どかしたとき・ウィンドウを小さくしたときに見える。
//
//   画像 : EngineResources/Textures/Splash/splash_background.png (部屋。起動画面と同じ物)
//          EngineResources/Textures/Logo/EGGEngineLogo_Transparent.png (ロゴ。透明な所あり)
//   位置は起動画面 (BootSplashLogo, 640 x 360) と同じ。画面いっぱいに広げて (はみ出た所は切る) 合わせる
//
//   Draw : ImGui を組み立てている間に、毎フレーム呼ぶ (Editor::DrawMenuBar)
// ============================================================
#ifdef EGG_EDITOR

#include <algorithm>
#include <filesystem>
#include <system_error>

#include "externals/imgui/imgui.h"
#include "EGGEngine/Editor/Windows/CharacterEditorWindow/EditorImageCache.h"

namespace EGGEngine {

    class EditorBackdrop {
    public:
        static void Draw() {
            static bool tried = false;
            static ImTextureID room = 0, logo = 0;
            if (!tried) {
                tried = true;
                std::error_code ec;
                if (std::filesystem::exists(kRoomPath, ec)) room = EditorImageCache::GetOrLoad(kRoomPath);
                if (std::filesystem::exists(kLogoPath, ec)) logo = EditorImageCache::GetOrLoad(kLogoPath);
            }

            const ImGuiViewport* viewport = ImGui::GetMainViewport();
            ImDrawList* dl = ImGui::GetBackgroundDrawList(const_cast<ImGuiViewport*>(viewport));
            const ImVec2 pos = viewport->Pos, size = viewport->Size;
            if (size.x <= 0.0f || size.y <= 0.0f) return;
            dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(4, 4, 5, 255));     // 画像が無くても青くしない

            // 起動画面 (640 x 360) の座標 → 画面の座標 (画面いっぱいに広げる。はみ出た所は切れる)
            const float scale = (std::max)(size.x / kSplashW, size.y / kSplashH);
            const ImVec2 origin(pos.x + (size.x - kSplashW * scale) * 0.5f, pos.y + (size.y - kSplashH * scale) * 0.5f);
            auto at = [&](float x, float y) { return ImVec2(origin.x + x * scale, origin.y + y * scale); };

            if (room) dl->AddImage(room, at(0.0f, 0.0f), at(kSplashW, kSplashH));
            if (!logo) return;

            // ロゴ : 下 (文字の下) を部屋の床の線に置き、起動画面と同じ大きさにする。
            //   画面が横に長くて部屋の上が切れたとき・縦に長いときは、ロゴが全部見えるところまで小さくする
            const float floorY = origin.y + kFloorY * scale;                               // 画面の座標
            float logoScale = scale * (kLogoBottom - kLogoTop) / (kLogoContentBottom - kLogoContentTop);   // 画面の 1 ピクセル / ロゴの 1 ピクセル
            const float margin = size.y * 0.06f;
            const float contentH = kLogoContentBottom - kLogoContentTop;
            if (contentH * logoScale > floorY - pos.y - margin) logoScale = (std::max)(0.0f, floorY - pos.y - margin) / contentH;
            if (kLogoImageW * logoScale > size.x * 0.9f) logoScale = size.x * 0.9f / kLogoImageW;
            if (logoScale <= 0.0f) return;
            const float logoW = kLogoImageW * logoScale, logoH = kLogoImageH * logoScale;
            const float logoX = origin.x + kLogoCenterX * scale - logoW * 0.5f;
            const float logoY = floorY - kLogoContentBottom * logoScale;
            dl->AddImage(logo, ImVec2(logoX, logoY), ImVec2(logoX + logoW, logoY + logoH));

            // 床に映ったロゴ : 床の線から下へ、上下さかさまに。下へ行くほど薄く (帯に分けて、濃さの変わり方を曲線にする)
            const float reflection = kReflection * (logoScale / ((kLogoBottom - kLogoTop) / contentH));    // ロゴの大きさに合わせる
            dl->PushTextureID(logo);
            for (int i = 0; i < kReflectionBands; ++i) {
                const float f0 = static_cast<float>(i) / kReflectionBands;
                const float f1 = static_cast<float>(i + 1) / kReflectionBands;
                const auto alpha = [](float f) {
                    const float r = 1.0f - f;
                    return static_cast<int>(255.0f * kReflectionStrength * r * r + 0.5f);
                };
                const ImU32 c0 = IM_COL32(255, 255, 255, alpha(f0));
                const ImU32 c1 = IM_COL32(255, 255, 255, alpha(f1));
                const float d0 = reflection * f0, d1 = reflection * f1;
                // 床から d 下がった所には、床から d 上の所 (ロゴの画像の v) が映る
                const float v0 = (floorY - d0 - logoY) / logoH;
                const float v1 = (floorY - d1 - logoY) / logoH;
                const ImVec2 a(logoX, floorY + d0), b(logoX + logoW, floorY + d0);
                const ImVec2 c(logoX + logoW, floorY + d1), d(logoX, floorY + d1);
                dl->PrimReserve(6, 4);
                const ImDrawIdx base = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
                dl->PrimWriteIdx(base); dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + 1)); dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + 2));
                dl->PrimWriteIdx(base); dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + 2)); dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + 3));
                dl->PrimWriteVtx(a, ImVec2(0.0f, v0), c0);
                dl->PrimWriteVtx(b, ImVec2(1.0f, v0), c0);
                dl->PrimWriteVtx(c, ImVec2(1.0f, v1), c1);
                dl->PrimWriteVtx(d, ImVec2(0.0f, v1), c1);
            }
            dl->PopTextureID();
        }

    private:
        static constexpr const char* kRoomPath = "EngineResources/Textures/Splash/splash_background.png";
        static constexpr const char* kLogoPath = "EngineResources/Textures/Logo/EGGEngineLogo_Transparent.png";
        static constexpr float kSplashW = 640.0f, kSplashH = 360.0f;
        // 起動画面のロゴの位置 (BootSplashLogo と同じ。床の線 = kLogoBottom の 1 つ下)
        static constexpr float kLogoTop = 15.0f, kLogoBottom = 235.0f, kLogoCenterX = 320.0f, kFloorY = 236.0f;
        // ロゴの画像の大きさと、中身 (透明でない所) の上下
        static constexpr float kLogoImageW = 858.0f, kLogoImageH = 686.0f;
        static constexpr float kLogoContentTop = 8.0f, kLogoContentBottom = 678.0f;
        // 床に映る高さ (起動画面と同じ大きさのロゴのとき、起動画面のピクセルで)・濃さ
        static constexpr float kReflection = 70.0f;
        static constexpr float kReflectionStrength = 0.28f;
        static constexpr int kReflectionBands = 16;
    };

} // namespace EGGEngine

#endif
