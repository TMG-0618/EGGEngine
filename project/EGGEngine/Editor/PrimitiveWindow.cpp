#include "EGGEngine/Editor/PrimitiveWindow.h"
#ifdef EGG_EDITOR

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <system_error>

#include "EGGEngine/Editor/SceneEditor.h"
#include "EGGEngine/Editor/Windows/CharacterEditorWindow/EditorImageCache.h"
#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/UI/UIPlatform.h"

namespace EGGEngine {

    namespace {
        constexpr float kDegToRad = 3.14159265358979f / 180.0f;
        const ImU32 kViewBackground = IM_COL32(28, 30, 36, 255);

        // 市松模様 (透明な所が分かるように、テクスチャの下に敷く)
        void DrawChecker(ImDrawList* dl, const ImVec2& min, const ImVec2& max, float cell) {
            dl->AddRectFilled(min, max, IM_COL32(70, 70, 76, 255));
            int row = 0;
            for (float y = min.y; y < max.y; y += cell, ++row) {
                int column = row & 1;
                for (float x = min.x; x < max.x; x += cell, ++column) {
                    if (column & 1) dl->AddRectFilled(ImVec2(x, y), ImVec2((std::min)(x + cell, max.x), (std::min)(y + cell, max.y)), IM_COL32(100, 100, 108, 255));
                }
            }
        }
    }

    PrimitiveWindow* PrimitiveWindow::GetInstance() {
        static PrimitiveWindow instance;
        return &instance;
    }

    // ============================================================
    // 設定の編集欄
    // ============================================================
    bool PrimitiveWindow::DrawShapeParameters(PrimitiveMesh::Spec& spec) {
        const PrimitiveMesh::TypeDef* def = PrimitiveMesh::FindType(spec.type);
        if (!def) return false;
        bool changed = false;
        ImGui::PushID(def->type);
        for (const auto& p : def->params) {
            float& value = spec.values[p.key];
            switch (p.kind) {
            case PrimitiveMesh::ParamDef::Kind::Float:
                changed |= ImGui::DragFloat(p.label, &value, p.speed, p.min, p.max, "%.3f", ImGuiSliderFlags_AlwaysClamp);
                break;
            case PrimitiveMesh::ParamDef::Kind::Int: {
                int count = static_cast<int>(std::lround(value));
                if (ImGui::SliderInt(p.label, &count, static_cast<int>(p.min), static_cast<int>(p.max), "%d", ImGuiSliderFlags_AlwaysClamp)) {
                    value = static_cast<float>(count);
                    changed = true;
                }
                break;
            }
            case PrimitiveMesh::ParamDef::Kind::Bool: {
                bool on = value > 0.5f;
                if (ImGui::Checkbox(p.label, &on)) {
                    value = on ? 1.0f : 0.0f;
                    changed = true;
                }
                break;
            }
            }
            if (p.help && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", p.help);
        }
        if (ImGui::SmallButton("形を初期値に戻す")) {
            const PrimitiveMesh::MaterialSpec material = spec.material;
            spec = PrimitiveMesh::MakeDefault(spec.type);
            spec.material = material;
            changed = true;
        }
        ImGui::PopID();
        if (changed) PrimitiveMesh::Validate(spec);
        return changed;
    }

    bool PrimitiveWindow::DrawMaterialParameters(PrimitiveMesh::Spec& spec) {
        PrimitiveMesh::MaterialSpec& m = spec.material;
        bool changed = false;
        ImGui::PushID("PrimitiveMaterial");
        // テクスチャ : resources の画像から選ぶ / Project ウィンドウからドラッグ
        {
            ImGuiPropertyVisitor picker;
            picker.Asset("Texture", m.texture, UIPlatform::kImageExtensions);
            changed |= picker.Changed();
            if (!m.texture.empty()) {
                ImGui::SameLine();
                if (ImGui::SmallButton("x")) { m.texture.clear(); changed = true; }
                ImGui::SetItemTooltip("テクスチャを外す (白に戻す)");
            }
        }
        int blend = static_cast<int>(std::find(PrimitiveMesh::BlendNames().begin(), PrimitiveMesh::BlendNames().end(), m.blend) - PrimitiveMesh::BlendNames().begin());
        static const char* kBlendLabels[] = { "Opaque (不透明)", "Alpha (半透明)", "Add (加算)", "Multiply (乗算)", "Screen (スクリーン)", "Subtract (減算)" };
        if (ImGui::Combo("Blend", &blend, kBlendLabels, IM_ARRAYSIZE(kBlendLabels))) {
            m.blend = PrimitiveMesh::BlendNames()[(std::clamp)(blend, 0, static_cast<int>(PrimitiveMesh::BlendNames().size()) - 1)];
            changed = true;
        }
        ImGui::SetItemTooltip("Alpha : 透過画像の奥が見える / Add : 重なるほど明るく光る (炎・光のエフェクト)\n半透明の物は、不透明な物を全部描いた後に、遠い順に描かれます");
        changed |= ImGui::Checkbox("Lighting (ライトの影響)", &m.lighting);
        ImGui::SetItemTooltip("オフにすると、ライトに関係なくテクスチャ × 色のまま光って見える (エフェクト向け)");
        changed |= ImGui::ColorEdit4("Color", m.color, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf);
        ImGui::SetItemTooltip("テクスチャに掛ける色。A で全体の透明度 (Blend が Opaque 以外のとき)");
        changed |= ImGui::DragFloat2("UV Tiling", m.uvScale, 0.01f, -100.0f, 100.0f, "%.2f");
        ImGui::SetItemTooltip("テクスチャを何回くり返すか (U, V)");
        changed |= ImGui::DragFloat2("UV Offset", m.uvOffset, 0.005f, -100.0f, 100.0f, "%.3f");
        ImGui::SetItemTooltip("テクスチャをずらす量 (U, V)");
        if (!m.texture.empty() && m.blend == "Opaque") {
            ImGui::TextDisabled("透過画像の半透明な所を透かすには、Blend を Alpha にします");
        }
        if (m.color[3] < 1.0f && m.blend == "Opaque") {
            ImGui::TextDisabled("Color の A を効かせるには、Blend を Alpha にします");
        }
        if (ImGui::SmallButton("見た目を初期値に戻す")) { m = PrimitiveMesh::MaterialSpec{}; changed = true; }
        ImGui::PopID();
        if (changed) PrimitiveMesh::Validate(spec);
        return changed;
    }

    // ============================================================
    // プレビュー
    // ============================================================
    PrimitiveWindow::MeshPreview PrimitiveWindow::MakePreview(const PrimitiveMesh::Spec& spec) {
        const PrimitiveMesh::RawMesh raw = PrimitiveMesh::BuildRaw(spec);
        MeshPreview mesh;
        mesh.positions = raw.positions;
        mesh.uvs.reserve(raw.texcoords.size());
        // エンジンと同じく V を反転 (画像の上が V = 0)
        for (const Vector2& t : raw.texcoords) mesh.uvs.push_back(ImVec2(t.x, 1.0f - t.y));
        for (size_t i = 0; i + 2 < raw.triangles.size(); i += 3) {
            mesh.triangles.push_back({ raw.triangles[i], raw.triangles[i + 1], raw.triangles[i + 2] });
        }
        mesh.frontTriangleCount = (std::min)(raw.frontTriangleCount, mesh.triangles.size());
        float radius = 0.0f;
        for (const Vector3& p : mesh.positions) radius = (std::max)(radius, std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z));
        mesh.radius = radius > 1e-4f ? radius : 1.0f;
        mesh.ok = !mesh.triangles.empty();
        return mesh;
    }

    const PrimitiveWindow::MeshPreview& PrimitiveWindow::CachedPreview(const PrimitiveMesh::Spec& spec) {
        PrimitiveMesh::Spec shape = spec;
        shape.material = PrimitiveMesh::MaterialSpec{};     // 形は見た目に関係ないので、見た目を外した名前で覚える
        const std::string key = PrimitiveMesh::ToPath(shape);
        auto it = previews_.find(key);
        if (it == previews_.end()) {
            if (previews_.size() > 64) previews_.clear();       // 設定をいじり続けても増えすぎないように
            it = previews_.emplace(key, MakePreview(shape)).first;
        }
        return it->second;
    }

    ImTextureID PrimitiveWindow::TextureOf(const PrimitiveMesh::Spec& spec) {
        const std::string& path = spec.material.texture;
        if (path.empty()) return ImTextureID{};
        static std::map<std::string, bool> exists;     // 毎フレーム探さないように覚えておく (無いファイルは読まない)
        auto it = exists.find(path);
        if (it == exists.end()) {
            std::error_code ec;
            it = exists.emplace(path, std::filesystem::is_regular_file(path, ec)).first;
        }
        return it->second ? EditorImageCache::GetOrLoad(path) : ImTextureID{};
    }

    // 回して正射影し、奥の面から順に塗る。座標は右手系・Y が上 (手前が +Z)
    //   テクスチャは UV (くり返し・ずらし込み) で貼り、色を掛ける。半透明は ImGui の重ね方 (α) で透ける
    void PrimitiveWindow::DrawMesh(ImDrawList* dl, const MeshPreview& mesh, const PrimitiveMesh::Spec& spec, const ImVec2& min, const ImVec2& max,
        float yaw, float pitch, float fitRadius, bool highlight) {
        if (!mesh.ok) return;
        const PrimitiveMesh::MaterialSpec& m = spec.material;
        const float cy = std::cos(yaw * kDegToRad), sy = std::sin(yaw * kDegToRad);
        const float cp = std::cos(pitch * kDegToRad), sp = std::sin(pitch * kDegToRad);
        auto rotate = [&](const Vector3& p) {
            // Y まわりに yaw → X まわりに pitch (上から見下ろす向き)
            const float x = p.x * cy + p.z * sy;
            const float z = -p.x * sy + p.z * cy;
            return Vector3{ x, p.y * cp - z * sp, p.y * sp + z * cp };
        };
        const ImVec2 center((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
        const float radius = fitRadius > 0.0f ? fitRadius : mesh.radius;
        const float scale = (std::min)(max.x - min.x, max.y - min.y) * 0.42f / radius;

        std::vector<Vector3> view(mesh.positions.size());
        for (size_t i = 0; i < mesh.positions.size(); ++i) view[i] = rotate(mesh.positions[i]);

        struct Face { float depth; uint32_t index; float light; };
        std::vector<Face> faces;
        faces.reserve(mesh.triangles.size());
        const float lx = -0.45f, ly = 0.7f, lz = 0.55f;     // 光 (見る空間) : 左上手前から
        const float ll = std::sqrt(lx * lx + ly * ly + lz * lz);
        for (size_t i = 0; i < mesh.triangles.size(); ++i) {
            const auto& t = mesh.triangles[i];
            const Vector3& a = view[t[0]];
            const Vector3& b = view[t[1]];
            const Vector3& c = view[t[2]];
            const Vector3 u{ b.x - a.x, b.y - a.y, b.z - a.z };
            const Vector3 w{ c.x - a.x, c.y - a.y, c.z - a.z };
            Vector3 n{ u.y * w.z - u.z * w.y, u.z * w.x - u.x * w.z, u.x * w.y - u.y * w.x };
            const float length = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
            if (length < 1e-9f) continue;
            n = Vector3{ n.x / length, n.y / length, n.z / length };
            if (n.z <= 0.0f) continue;      // 裏向きの面は描かない (左回りが表。ゲームでも裏は描かない)
            const float diffuse = (std::max)(0.0f, (n.x * lx + n.y * ly + n.z * lz) / ll);
            faces.push_back({ (a.z + b.z + c.z) / 3.0f, static_cast<uint32_t>(i), m.lighting ? 0.28f + 0.72f * diffuse : 1.0f });
        }
        std::sort(faces.begin(), faces.end(), [](const Face& l, const Face& r) { return l.depth < r.depth; });

        // 色 : Color × 明るさ。不透明 (Opaque) なら A は使わない。選んでいる形は少しオレンジに
        const bool transparent = m.IsTransparent();
        float tint[4] = { m.color[0], m.color[1], m.color[2], transparent ? m.color[3] : 1.0f };
        if (highlight) { tint[0] *= 1.0f; tint[1] *= 0.85f; tint[2] *= 0.6f; }
        const ImTextureID texture = TextureOf(spec);
        auto toScreen = [&](const Vector3& p) { return ImVec2(center.x + p.x * scale, center.y - p.y * scale); };
        auto uvOf = [&](uint32_t i) {
            // エンジンと同じ UV の変換 (くり返し → ずらし)。V は画像の上が 0
            const ImVec2& uv = mesh.uvs[i];
            return ImVec2(uv.x * m.uvScale[0] + m.uvOffset[0], uv.y * m.uvScale[1] + m.uvOffset[1]);
        };
        dl->PushClipRect(min, max, true);
        if (texture) dl->PushTexture(texture);
        const ImVec2 whiteUV = ImGui::GetFontTexUvWhitePixel();
        for (const Face& f : faces) {
            const auto& t = mesh.triangles[f.index];
            const ImU32 color = ImGui::ColorConvertFloat4ToU32(ImVec4(tint[0] * f.light, tint[1] * f.light, tint[2] * f.light, tint[3]));
            dl->PrimReserve(3, 3);
            for (int k = 0; k < 3; ++k) dl->PrimVtx(toScreen(view[t[k]]), texture ? uvOf(t[k]) : whiteUV, color);
        }
        if (texture) dl->PopTexture();
        dl->PopClipRect();
    }

    void PrimitiveWindow::DrawUVLayout(ImDrawList* dl, const MeshPreview& mesh, const PrimitiveMesh::Spec& spec, const ImVec2& min, const ImVec2& max) {
        // 0〜1 の正方形 (少し余白を空ける)
        const float side = (std::min)(max.x - min.x, max.y - min.y) - 16.0f;
        if (side <= 8.0f) return;
        const ImVec2 o(min.x + (max.x - min.x - side) * 0.5f, min.y + (max.y - min.y - side) * 0.5f);
        const ImVec2 e(o.x + side, o.y + side);
        dl->AddRectFilled(min, max, kViewBackground, 6.0f);
        DrawChecker(dl, o, e, side / 16.0f);
        if (const ImTextureID texture = TextureOf(spec)) dl->AddImage(texture, o, e);
        dl->AddRect(o, e, IM_COL32(255, 255, 255, 120));
        // 三角形の辺 (表の面だけ。両面のときの裏の面は、U が左右反転しているだけ)
        dl->PushClipRect(min, max, true);
        const ImU32 lineColor = IM_COL32(255, 210, 90, 220);
        auto at = [&](uint32_t i) { return ImVec2(o.x + mesh.uvs[i].x * side, o.y + mesh.uvs[i].y * side); };
        for (size_t i = 0; i < mesh.frontTriangleCount; ++i) {
            const auto& t = mesh.triangles[i];
            const ImVec2 a = at(t[0]), b = at(t[1]), c = at(t[2]);
            dl->AddLine(a, b, lineColor);
            dl->AddLine(b, c, lineColor);
            dl->AddLine(c, a, lineColor);
        }
        dl->PopClipRect();
        dl->AddText(ImVec2(o.x + 2.0f, e.y + 1.0f), IM_COL32(170, 170, 180, 255), "U →");
        dl->AddText(ImVec2(o.x - 14.0f, o.y), IM_COL32(170, 170, 180, 255), "V");
    }

    void PrimitiveWindow::Create(const PrimitiveMesh::Spec& spec) {
        SceneEditor::GetInstance()->AddPrimitiveModel(spec.type, PrimitiveMesh::ToPath(spec));
    }

    // ============================================================
    // ウィンドウ
    // ============================================================
    void PrimitiveWindow::Draw() {
        if (!open_) return;
        ImGui::SetNextWindowSize(ImVec2(860.0f, 640.0f), ImGuiCond_FirstUseEver);
        if (focusRequested_) { ImGui::SetNextWindowFocus(); focusRequested_ = false; }
        if (!ImGui::Begin("Primitives", &open_)) { ImGui::End(); return; }

        auto* ed = SceneEditor::GetInstance();
        const bool canCreate = ed->GetData() != nullptr && !ed->IsPlaying();
        const auto& types = PrimitiveMesh::Types();
        if (selected_ >= types.size()) selected_ = 0;
        for (const auto& t : types) if (!specs_.count(t.type)) specs_[t.type] = PrimitiveMesh::MakeDefault(t.type);
        const float time = static_cast<float>(ImGui::GetTime());

        // ---- 左 : 一覧 (今の設定の形と見た目) ----
        const float listWidth = (std::max)(ImGui::GetContentRegionAvail().x * 0.42f, 240.0f);
        ImGui::BeginChild("##PrimitiveList", ImVec2(listWidth, 0.0f), ImGuiChildFlags_Borders);
        const float cell = 104.0f;
        const ImGuiStyle& style = ImGui::GetStyle();
        const int columns = (std::max)(1, static_cast<int>((ImGui::GetContentRegionAvail().x + style.ItemSpacing.x) / (cell + style.ItemSpacing.x)));
        for (size_t i = 0; i < types.size(); ++i) {
            if (i % columns != 0) ImGui::SameLine();
            ImGui::PushID(static_cast<int>(i));
            const PrimitiveMesh::Spec& spec = specs_[types[i].type];
            const ImVec2 size(cell, cell + ImGui::GetTextLineHeight() + 6.0f);
            const bool selected = selected_ == i;
            if (ImGui::Selectable("##cell", selected, ImGuiSelectableFlags_AllowDoubleClick, size)) {
                selected_ = i;
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && canCreate) Create(spec);
            }
            const ImVec2 itemMin = ImGui::GetItemRectMin(), itemMax = ImGui::GetItemRectMax();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 viewMin(itemMin.x + 6.0f, itemMin.y + 4.0f), viewMax(itemMax.x - 6.0f, itemMin.y + cell - 4.0f);
            dl->AddRectFilled(viewMin, viewMax, kViewBackground, 6.0f);
            // 選んでいる / マウスが乗っている形だけ回す (ほかは止まった斜めの向き)
            const bool spin = selected || ImGui::IsItemHovered();
            DrawMesh(dl, CachedPreview(spec), spec, viewMin, viewMax, spin ? 35.0f + time * 50.0f : 35.0f, 25.0f, 0.0f, selected);
            const char* name = types[i].type;
            const float textWidth = ImGui::CalcTextSize(name).x;
            dl->AddText(ImVec2(itemMin.x + (cell - textWidth) * 0.5f, itemMin.y + cell), ImGui::GetColorU32(ImGuiCol_Text), name);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s\n%s\nダブルクリックで置く", types[i].label, types[i].description);
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::SameLine();

        // ---- 右 : プレビュー / UV と設定 ----
        ImGui::BeginChild("##PrimitivePreview", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
        const PrimitiveMesh::TypeDef& type = types[selected_];
        PrimitiveMesh::Spec& spec = specs_[type.type];
        ImGui::TextUnformatted(type.label);
        ImGui::TextWrapped("%s", type.description);

        const float side = (std::clamp)(ImGui::GetContentRegionAvail().x, 120.0f, 300.0f);
        if (ImGui::BeginTabBar("##PreviewTabs")) {
            if (ImGui::BeginTabItem("Preview")) {
                ImGui::InvisibleButton("##view", ImVec2(ImGui::GetContentRegionAvail().x, side));
                if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)) {
                    const ImVec2 delta = ImGui::GetIO().MouseDelta;
                    yaw_ += delta.x * 0.6f;
                    pitch_ = (std::clamp)(pitch_ + delta.y * 0.6f, -89.0f, 89.0f);
                    autoRotate_ = false;
                }
                const ImVec2 viewMin = ImGui::GetItemRectMin(), viewMax = ImGui::GetItemRectMax();
                ImDrawList* dl = ImGui::GetWindowDrawList();
                dl->AddRectFilled(viewMin, viewMax, kViewBackground, 8.0f);
                // 1 マス (半径 0.87 = 1 x 1 x 1 の箱) より小さい形は小さく見えるように、大きさの基準をそろえる
                const MeshPreview& preview = CachedPreview(spec);
                DrawMesh(dl, preview, spec, viewMin, viewMax, yaw_, pitch_, (std::max)(preview.radius, 0.87f));
                dl->AddText(ImVec2(viewMin.x + 8.0f, viewMax.y - ImGui::GetTextLineHeight() - 6.0f), IM_COL32(150, 155, 165, 255), "ドラッグで回す");
                ImGui::Checkbox("Auto Rotate", &autoRotate_);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("UV")) {
                ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, side));
                DrawUVLayout(ImGui::GetWindowDrawList(), CachedPreview(spec), spec, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
                ImGui::TextDisabled("黄色の線 = 面の UV (0〜1 の四角が画像 1 枚)");
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        if (autoRotate_) yaw_ += ImGui::GetIO().DeltaTime * 30.0f;

        ImGui::PushItemWidth(-ImGui::GetContentRegionAvail().x * 0.42f);
        ImGui::SeparatorText("形");
        DrawShapeParameters(spec);
        ImGui::SeparatorText("見た目");
        DrawMaterialParameters(spec);
        ImGui::PopItemWidth();

        ImGui::Spacing();
        ImGui::BeginDisabled(!canCreate);
        if (ImGui::Button("Create", ImVec2(-1.0f, 0.0f))) Create(spec);
        ImGui::EndDisabled();
        if (!canCreate) ImGui::TextDisabled(ed->IsPlaying() ? "Play 中は置けません" : "シーンがありません");
        else ImGui::TextDisabled("原点 (0, 0, 0) に置かれます。置いた後も Inspector で設定を変えられます");
        ImGui::EndChild();

        ImGui::End();
    }

} // namespace EGGEngine
#endif
