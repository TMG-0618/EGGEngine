#pragma once
// ============================================================
// PrimitiveWindow : プリミティブ (基本の形) を選んで、設定を決めてシーンに置くウィンドウ
//   Hierarchy の「+」→「Primitive...」で開く。
//   左 : 形の一覧 (くるくる回るプレビュー)。クリックで選ぶ、ダブルクリックでそのまま置く
//   右 : 選んだ形の大きなプレビュー (ドラッグで回せる)・設定 (半径・大きさ・分割数など)・「Create」ボタン
//   置いたオブジェクトの modelPath は「primitive:<形>?<設定>」(PrimitiveMesh.h)。後から Inspector でも設定を変えられる
// ============================================================
#ifdef EGG_EDITOR
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "externals/imgui/imgui.h"
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Model/PrimitiveMesh.h"

namespace EGGEngine {

    class PrimitiveWindow {
    public:
        static PrimitiveWindow* GetInstance();

        void Open() { open_ = true; focusRequested_ = true; }
        // ImGui::EndMainMenuBar() の後 (メニューの外) で毎フレーム呼ぶ
        void Draw();

        // 設定の編集欄 (このウィンドウと Inspector で使う)。変えたら true
        static bool DrawParameters(PrimitiveMesh::Spec& spec);

        // プレビュー用の形 (位置と三角形)
        struct MeshPreview {
            bool ok = false;
            std::vector<Vector3> positions;
            std::vector<std::array<uint32_t, 3>> triangles;
            float radius = 1.0f;        // 原点からの一番遠い頂点 (プレビューの大きさを合わせる)
        };
        static MeshPreview MakePreview(const PrimitiveMesh::Spec& spec);
        // min〜max の四角に、yaw / pitch (度) で回した形を、面の向きで明るさを付けて描く。fitRadius > 0 ならその大きさで合わせる
        static void DrawMesh(ImDrawList* dl, const MeshPreview& mesh, const ImVec2& min, const ImVec2& max,
            float yaw, float pitch, ImU32 baseColor, float fitRadius = 0.0f);

    private:
        const MeshPreview& CachedPreview(const PrimitiveMesh::Spec& spec);
        void Create(const PrimitiveMesh::Spec& spec);

        bool open_ = false;
        bool focusRequested_ = false;
        size_t selected_ = 0;
        float yaw_ = 35.0f;
        float pitch_ = 25.0f;
        bool autoRotate_ = true;
        std::map<std::string, PrimitiveMesh::Spec> specs_;     // 形ごとの、今の設定 (Create で使う)
        std::map<std::string, MeshPreview> previews_;          // modelPath → プレビュー
    };

} // namespace EGGEngine
#endif
