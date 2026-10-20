#include "EGGEngine/Editor/PrimitiveWindow.h"
#ifdef EGG_EDITOR

#include <algorithm>
#include <cmath>

#include "EGGEngine/Editor/SceneEditor.h"

namespace EGGEngine {

    namespace {
        constexpr float kDegToRad = 3.14159265358979f / 180.0f;
    }

    PrimitiveWindow* PrimitiveWindow::GetInstance() {
        static PrimitiveWindow instance;
        return &instance;
    }

    // ============================================================
    // 設定の編集欄
    // ============================================================
    bool PrimitiveWindow::DrawParameters(PrimitiveMesh::Spec& spec) {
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
        if (ImGui::SmallButton("Reset (初期値に戻す)")) {
            spec = PrimitiveMesh::MakeDefault(spec.type);
            changed = true;
        }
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
        for (size_t i = 0; i + 2 < raw.triangles.size(); i += 3) {
            mesh.triangles.push_back({ raw.triangles[i], raw.triangles[i + 1], raw.triangles[i + 2] });
        }
        float radius = 0.0f;
        for (const Vector3& p : mesh.positions) radius = (std::max)(radius, std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z));
        mesh.radius = radius > 1e-4f ? radius : 1.0f;
        mesh.ok = !mesh.triangles.empty();
        return mesh;
    }

    const PrimitiveWindow::MeshPreview& PrimitiveWindow::CachedPreview(const PrimitiveMesh::Spec& spec) {
        const std::string key = PrimitiveMesh::ToPath(spec);
        auto it = previews_.find(key);
        if (it == previews_.end()) {
            if (previews_.size() > 64) previews_.clear();       // 設定をいじり続けても増えすぎないように
            it = previews_.emplace(key, MakePreview(spec)).first;
        }
        return it->second;
    }

    // 回して正射影し、奥の面から順に塗る (面の向きで明るさを付ける)。座標は右手系・Y が上 (手前が +Z)
    void PrimitiveWindow::DrawMesh(ImDrawList* dl, const MeshPreview& mesh, const ImVec2& min, const ImVec2& max,
        float yaw, float pitch, ImU32 baseColor, float fitRadius) {
        if (!mesh.ok) return;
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
            if (n.z <= 0.0f) continue;      // 裏向きの面は描かない (左回りが表)
            const float diffuse = (std::max)(0.0f, (n.x * lx + n.y * ly + n.z * lz) / ll);
            faces.push_back({ (a.z + b.z + c.z) / 3.0f, static_cast<uint32_t>(i), 0.28f + 0.72f * diffuse });
        }
        std::sort(faces.begin(), faces.end(), [](const Face& l, const Face& r) { return l.depth < r.depth; });

        const ImVec4 base = ImGui::ColorConvertU32ToFloat4(baseColor);
        auto toScreen = [&](const Vector3& p) { return ImVec2(center.x + p.x * scale, center.y - p.y * scale); };
        dl->PushClipRect(min, max, true);
        for (const Face& f : faces) {
            const auto& t = mesh.triangles[f.index];
            const ImU32 color = ImGui::ColorConvertFloat4ToU32(ImVec4(base.x * f.light, base.y * f.light, base.z * f.light, 1.0f));
            dl->AddTriangleFilled(toScreen(view[t[0]]), toScreen(view[t[1]]), toScreen(view[t[2]]), color);
        }
        dl->PopClipRect();
    }

    void PrimitiveWindow::Create(const PrimitiveMesh::Spec& spec) {
        SceneEditor::GetInstance()->AddPrimitiveModel(spec.type, PrimitiveMesh::ToPath(spec));
    }

    // ============================================================
    // ウィンドウ
    // ============================================================
    void PrimitiveWindow::Draw() {
        if (!open_) return;
        ImGui::SetNextWindowSize(ImVec2(760.0f, 500.0f), ImGuiCond_FirstUseEver);
        if (focusRequested_) { ImGui::SetNextWindowFocus(); focusRequested_ = false; }
        if (!ImGui::Begin("Primitives", &open_)) { ImGui::End(); return; }

        auto* ed = SceneEditor::GetInstance();
        const bool canCreate = ed->GetData() != nullptr && !ed->IsPlaying();
        const auto& types = PrimitiveMesh::Types();
        if (selected_ >= types.size()) selected_ = 0;
        for (const auto& t : types) if (!specs_.count(t.type)) specs_[t.type] = PrimitiveMesh::MakeDefault(t.type);
        const float time = static_cast<float>(ImGui::GetTime());

        // ---- 左 : 一覧 (今の設定の形) ----
        const float listWidth = (std::max)(ImGui::GetContentRegionAvail().x * 0.5f, 240.0f);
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
            dl->AddRectFilled(viewMin, viewMax, IM_COL32(28, 30, 36, 255), 6.0f);
            // 選んでいる / マウスが乗っている形だけ回す (ほかは止まった斜めの向き)
            const bool spin = selected || ImGui::IsItemHovered();
            const ImU32 color = selected ? IM_COL32(255, 205, 120, 255) : IM_COL32(210, 220, 235, 255);
            DrawMesh(dl, CachedPreview(spec), viewMin, viewMax, spin ? 35.0f + time * 50.0f : 35.0f, 25.0f, color);
            const char* name = types[i].type;
            const float textWidth = ImGui::CalcTextSize(name).x;
            dl->AddText(ImVec2(itemMin.x + (cell - textWidth) * 0.5f, itemMin.y + cell), ImGui::GetColorU32(ImGuiCol_Text), name);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s\nダブルクリックで置く", types[i].label);
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::SameLine();

        // ---- 右 : 大きなプレビューと設定 ----
        ImGui::BeginChild("##PrimitivePreview", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
        const PrimitiveMesh::TypeDef& type = types[selected_];
        PrimitiveMesh::Spec& spec = specs_[type.type];
        ImGui::TextUnformatted(type.label);
        ImGui::TextDisabled("%s", type.description);

        const float paramsHeight = (ImGui::GetFrameHeightWithSpacing()) * (static_cast<float>(type.params.size()) + 3.0f) + ImGui::GetTextLineHeightWithSpacing();
        const float side = (std::max)(90.0f, (std::min)(ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y - paramsHeight));
        ImGui::InvisibleButton("##view", ImVec2(ImGui::GetContentRegionAvail().x, side));
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)) {
            const ImVec2 delta = ImGui::GetIO().MouseDelta;
            yaw_ += delta.x * 0.6f;
            pitch_ = (std::clamp)(pitch_ + delta.y * 0.6f, -89.0f, 89.0f);
            autoRotate_ = false;
        }
        if (autoRotate_) yaw_ += ImGui::GetIO().DeltaTime * 30.0f;
        {
            const ImVec2 viewMin = ImGui::GetItemRectMin(), viewMax = ImGui::GetItemRectMax();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(viewMin, viewMax, IM_COL32(28, 30, 36, 255), 8.0f);
            // 1 マス (半径 0.87 = 1 x 1 x 1 の箱) より小さい形は小さく見えるように、大きさの基準をそろえる
            const MeshPreview& preview = CachedPreview(spec);
            DrawMesh(dl, preview, viewMin, viewMax, yaw_, pitch_, IM_COL32(225, 232, 245, 255), (std::max)(preview.radius, 0.87f));
            dl->AddText(ImVec2(viewMin.x + 8.0f, viewMax.y - ImGui::GetTextLineHeight() - 6.0f), IM_COL32(150, 155, 165, 255),
                "ドラッグで回す");
        }
        ImGui::Checkbox("Auto Rotate", &autoRotate_);

        ImGui::SeparatorText("設定");
        ImGui::PushItemWidth(-ImGui::GetContentRegionAvail().x * 0.45f);
        DrawParameters(spec);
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
