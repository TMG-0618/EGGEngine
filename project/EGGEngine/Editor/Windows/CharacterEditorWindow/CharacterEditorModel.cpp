#include "CharacterEditorModel.h"

#include <filesystem>

#include "EGGEngine/Core/ProjectPaths.h"
#include "EGGEngine/Model/Model.h"
#include "EGGEngine/ModelManager/ModelManager.h"

namespace EGGEngine::CharacterEditorModel {

    bool Load(const std::string& path, Loaded& out, std::string& error) {
        out = Loaded{};
        if (path.empty()) {
            error = "モデルのパスが空です";
            return false;
        }
        std::error_code ec;
        const std::filesystem::path file = ProjectPaths::FromUtf8(path);
        if (!std::filesystem::is_regular_file(file, ec)) {
            error = "ファイルがありません : " + path;
            return false;
        }
        // ModelManager はフォルダとファイル名を分けて受け取る (同じファイルは 1 回だけ読む)
        const std::string directory = ProjectPaths::ToUtf8(file.parent_path());
        const std::string filename = ProjectPaths::ToUtf8(file.filename());
        Model* model = ModelManager::Load(filename, directory.empty() ? std::string(".") : directory);
        if (!model) {
            error = "読み込めませんでした : " + path;
            return false;
        }
        out.data = &model->GetModelData();
        out.skin = model->GetSkin();
        if (!out.skin) {
            error = "ボーンが無いモデルです (ボーン付きの FBX にしてください)";
            return false;
        }
        return true;
    }

} // namespace EGGEngine::CharacterEditorModel
