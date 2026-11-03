#include "EGGEngine/Component/PropertyVisitor.h"

#ifdef EGG_EDITOR
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include "externals/imgui/imgui.h"
#endif

namespace EGGEngine {

    void JsonReadVisitor::Vec3(const char* n, Vector3& v, float) {
        if (json_.contains(n) && json_.at(n).is_array() && json_.at(n).size() == 3) {
            const auto& a = json_.at(n);
            v = Vector3{ a[0].get<float>(), a[1].get<float>(), a[2].get<float>() };
        }
    }

    void JsonReadVisitor::Key(const char* n, uint8_t& k) {
        if (!json_.contains(n) || !json_.at(n).is_string()) return;
        const std::string s = json_.at(n).get<std::string>();
        for (const auto& e : KeyTable()) if (s == e.name) { k = e.code; return; }
    }

    void JsonReadVisitor::Color(const char* n, Vector4& v) {
        if (!json_.contains(n) || !json_.at(n).is_array() || json_.at(n).size() != 4) return;
        const auto& a = json_.at(n);
        for (const auto& e : a) if (!e.is_number()) return;
        v = Vector4{ a[0].get<float>(), a[1].get<float>(), a[2].get<float>(), a[3].get<float>() };
    }

#ifdef EGG_EDITOR
    void ImGuiPropertyVisitor::Float(const char* n, float& v, float speed) { changed_ |= ImGui::DragFloat(n, &v, speed); }

    void ImGuiPropertyVisitor::Bool(const char* n, bool& v) { changed_ |= ImGui::Checkbox(n, &v); }

    void ImGuiPropertyVisitor::Vec3(const char* n, Vector3& v, float speed) { changed_ |= ImGui::DragFloat3(n, &v.x, speed); }

    void ImGuiPropertyVisitor::Key(const char* n, uint8_t& k) {
        const char* current = "?";
        for (const auto& e : KeyTable()) if (e.code == k) current = e.name;
        if (ImGui::BeginCombo(n, current)) {
            for (const auto& e : KeyTable()) {
                if (ImGui::Selectable(e.name, e.code == k)) { k = e.code; changed_ = true; }
            }
            ImGui::EndCombo();
        }
    }

    void ImGuiPropertyVisitor::Choice(const char* n, std::string& v, const std::vector<std::string>& options) {
        if (ImGui::BeginCombo(n, v.empty() ? "(none)" : v.c_str())) {
            if (ImGui::Selectable("(none)", v.empty())) { v.clear(); changed_ = true; }
            for (const auto& o : options) {
                if (ImGui::Selectable(o.c_str(), o == v)) { v = o; changed_ = true; }
            }
            ImGui::EndCombo();
        }
    }

    void ImGuiPropertyVisitor::Int(const char* n, int& v) { changed_ |= ImGui::DragInt(n, &v, 0.1f); }

    void ImGuiPropertyVisitor::ObjectRef(const char* n, uint32_t& id) {
        const SceneObjectData* cur = scene_ ? scene_->Find(id) : nullptr;
        char preview[160];
        if (cur)          std::snprintf(preview, sizeof(preview), "%s", cur->name.c_str());
        else if (id == 0) std::snprintf(preview, sizeof(preview), "(none)");
        else              std::snprintf(preview, sizeof(preview), "(missing #%u)", id);

        if (ImGui::BeginCombo(n, preview)) {
            if (ImGui::Selectable("(none)", id == 0)) { id = 0; changed_ = true; }
            if (scene_) {
                for (const auto& o : scene_->objects) {
                    if (o.id == selfId_) continue;
                    char label[160];
                    std::snprintf(label, sizeof(label), "%s##ref%u", o.name.c_str(), o.id);
                    if (ImGui::Selectable(label, o.id == id)) { id = o.id; changed_ = true; }
                }
            }
            ImGui::EndCombo();
        }
    }

    void ImGuiPropertyVisitor::String(const char* n, std::string& v) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "%s", v.c_str());
        if (ImGui::InputText(n, buf, sizeof(buf))) { v = buf; changed_ = true; }
    }

    void ImGuiPropertyVisitor::Json(const char*, nlohmann::json&) {}

    void ImGuiPropertyVisitor::Color(const char* n, Vector4& v) { changed_ |= ImGui::ColorEdit4(n, &v.x); }

    void ImGuiPropertyVisitor::Text(const char* n, std::string& v) {
        char buf[1024];
        std::snprintf(buf, sizeof(buf), "%s", v.c_str());
        const ImVec2 size(0.0f, ImGui::GetTextLineHeight() * 4.0f);
        if (ImGui::InputTextMultiline(n, buf, sizeof(buf), size)) { v = buf; changed_ = true; }
    }

    void ImGuiPropertyVisitor::Label(const char* text) {
        ImGui::TextDisabled("%s", text ? text : "");
    }

    void ImGuiPropertyVisitor::Asset(const char* n, std::string& path, const char* extensions) {
        const std::string preview = path.empty() ? std::string("(none)") : std::filesystem::path(path).filename().string();
        if (ImGui::BeginCombo(n, preview.c_str())) {
            // 一覧は、コンボを開いた瞬間に作り直す(ファイルの追加・削除を反映するため)
            std::vector<std::string>& files = AssetList(extensions);
            if (ImGui::IsWindowAppearing()) files = ScanAssets(extensions);
            if (ImGui::Selectable("(none)", path.empty())) { path.clear(); changed_ = true; }
            for (const auto& file : files) {
                if (ImGui::Selectable(file.c_str(), file == path)) { path = file; changed_ = true; }
            }
            ImGui::EndCombo();
        }
        if (ImGui::BeginDragDropTarget()) {
            for (const char* type : { kTexturePayload, kAssetPayload }) {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(type)) {
                    const std::string dropped(static_cast<const char*>(payload->Data));
                    if (MatchesExtension(dropped, extensions)) { path = dropped; changed_ = true; }
                }
            }
            ImGui::EndDragDropTarget();
        }
    }

    bool ImGuiPropertyVisitor::MatchesExtension(const std::string& path, const char* extensions) {
        // ファイル名の終わりが、";" で区切ったどれかと同じか (".matgraph.json" のような「.」が 2 つの物も選べるように)
        std::string lower = path;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const std::string list = extensions ? extensions : "";
        size_t start = 0;
        while (start <= list.size()) {
            size_t end = list.find(';', start);
            if (end == std::string::npos) end = list.size();
            std::string ext = list.substr(start, end - start);
            start = end + 1;
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext.empty() || lower.size() <= ext.size()) continue;
            if (lower.compare(lower.size() - ext.size(), ext.size(), ext) == 0) return true;
        }
        return false;
    }


    std::vector<std::string>& ImGuiPropertyVisitor::AssetList(const char* extensions) {
        static std::map<std::string, std::vector<std::string>> lists;
        return lists[extensions ? extensions : ""];
    }

    std::vector<std::string> ImGuiPropertyVisitor::ScanAssets(const char* extensions) {
        std::vector<std::string> files;
        std::error_code ec;
        for (std::filesystem::recursive_directory_iterator it("resources", ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::string file = it->path().generic_string();
            if (MatchesExtension(file, extensions)) files.push_back(file);
        }
        std::sort(files.begin(), files.end());
        return files;
    }
#endif

} // namespace EGGEngine
