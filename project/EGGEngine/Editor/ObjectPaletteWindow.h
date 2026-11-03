#pragma once
// ============================================================
// ObjectPaletteWindow : ゲームの部品 (メニューの「Window」→「Game Objects」)
//
//   プレイヤー・敵・アイテム・ゴール・床・カメラ・UI などを、コンポーネント付きで置く。
//   ・シーンのビューへドラッグ＆ドロップすると、落とした所 (3D は地面 y = 0、2D は z = 0 の面) に置く
//   ・クリックすると原点に置く
//   ・上の「3D / 2D」で、動き方 (PlayerMove3D / PlayerMove2D など) と置く面が変わる
//   付くコンポーネントは Assets/Scripts/Kit のスクリプト (中身を読んで改造してもよい) と、エンジンの物 (Rigidbody など)
// ============================================================
#ifdef EGG_EDITOR

#include <cstdint>
#include <string>

#include "EditorWindow.h"
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"

namespace EGGEngine {

    class ObjectPaletteWindow : public EditorWindow {
    public:
        static constexpr const char* kPayload = "GAME_PRESET";

        const char* GetName() const override { return "Game Objects"; }
        void Draw() override;

        // シーンのビューに落とされたとき (SceneEditor から)。hasRay が false なら原点に置く。置いた物の id (0 = 失敗)
        static uint32_t Spawn(const std::string& presetId, const Vector3& rayOrigin, const Vector3& rayDirection, bool hasRay);

    private:
        static bool twoD_;
    };

} // namespace EGGEngine

#endif
