#pragma once
// ============================================================
// PrimitiveWindow : プリミティブ (基本の形) を選んで、設定を決めてシーンに置くウィンドウ
//   Hierarchy の「+」→「Primitive...」で開く。
//   左 : 形の一覧 (くるくる回るプレビュー)。クリックで選ぶ、ダブルクリックでそのまま置く
//   右 : 選んだ形の大きなプレビュー (ドラッグで回せる) / UV の並び・形の設定・見た目 (テクスチャ・半透明など)・「Create」
//   置いたオブジェクトの modelPath は「primitive:<形>?<設定>」(PrimitiveMesh.h)。後から Inspector でも同じ設定を変えられる
// ============================================================
#ifdef EGG_EDITOR
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "externals/imgui/imgui.h"
#include "EGGEngine/Math/Vector/Vector2/Vector2.h"
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Model/PrimitiveMesh.h"

namespace EGGEngine {

    class PrimitiveWindow {
    public:
        static PrimitiveWindow* GetInstance();

        void Open() { open_ = true; focusRequested_ = true; }
        // ImGui::EndMainMenuBar() の後 (メニューの外) で毎フレーム呼ぶ
        void Draw();

        // ---- このウィンドウと Inspector で使う部品 ----
        // 形の設定 (半径・大きさ・分割数など)。変えたら true
        static bool DrawShapeParameters(PrimitiveMesh::Spec& spec);
        // 見た目の設定 (テクスチャ・色の重ね方・ライト・色・UV)。変えたら true
        static bool DrawMaterialParameters(PrimitiveMesh::Spec& spec);

        // プレビュー用の形
        struct MeshPreview {
            bool ok = false;
            std::vector<Vector3> positions;
            std::vector<ImVec2> uvs;                    // ImGui の UV (左上が 0,0。エンジンと同じ向き)
            std::vector<std::array<uint32_t, 3>> triangles;
            size_t frontTriangleCount = 0;              // 表の三角形の数 (UV の表示に使う)
            float radius = 1.0f;                        // 原点からの一番遠い頂点 (プレビューの大きさを合わせる)
        };
        static MeshPreview MakePreview(const PrimitiveMesh::Spec& spec);
        // spec の形を、テクスチャ・色を付けて描く (yaw / pitch は度)。fitRadius > 0 ならその大きさで合わせる
        static void DrawMesh(ImDrawList* dl, const MeshPreview& mesh, const PrimitiveMesh::Spec& spec, const ImVec2& min, const ImVec2& max,
            float yaw, float pitch, float fitRadius = 0.0f, bool highlight = false);
        // UV の並び (0〜1 の四角に、テクスチャと三角形の辺を描く)
        static void DrawUVLayout(ImDrawList* dl, const MeshPreview& mesh, const PrimitiveMesh::Spec& spec, const ImVec2& min, const ImVec2& max);
        // テクスチャの ImGui 用の ID (無い / 読めないときは 0)
        static ImTextureID TextureOf(const PrimitiveMesh::Spec& spec);

        const MeshPreview& CachedPreview(const PrimitiveMesh::Spec& spec);

    private:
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
