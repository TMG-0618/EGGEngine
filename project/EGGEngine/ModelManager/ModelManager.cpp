#include "ModelManager.h"
#include "EGGEngine/Model/Model.h"
#include <algorithm>

namespace EGGEngine {

	ModelManager* ModelManager::GetInstance() {
		static ModelManager instance;
		return &instance;
	}

	// ============================================================
	// Load ― 読み込み済みなら再利用、無ければ OBJ を読み込んで登録する
	// ============================================================
	Model* ModelManager::Load(const std::string& filename, const std::string& directoryPath) {
		ModelManager* self = GetInstance();
		const std::string key = MakeKey(filename, directoryPath);

		// --- 既に読み込み済みなら再利用 (ファイルは読まない) ---
		auto it = self->models_.find(key);
		if (it != self->models_.end()) {
			return it->second.get();
		}

		// --- 初回だけファイルから読み込む(.fbx なら FBX として読む) ---
		std::unique_ptr<Model> model = Model::CreateFromOBJ(filename, directoryPath);
		Model* raw = model.get();
		self->models_.emplace(key, std::move(model));
		return raw;
	}

	Model* ModelManager::Find(const std::string& filename, const std::string& directoryPath) {
		ModelManager* self = GetInstance();
		auto it = self->models_.find(MakeKey(filename, directoryPath));
		return it != self->models_.end() ? it->second.get() : nullptr;
	}

	void ModelManager::Finalize() {
		models_.clear();
	}

	std::string ModelManager::MakeKey(const std::string& filename, const std::string& directoryPath) {
		std::string key = directoryPath.empty() ? filename : directoryPath + "/" + filename;
		// "resources\\a.obj" と "resources/a.obj" を同じファイルとして扱う
		std::replace(key.begin(), key.end(), '\\', '/');
		return key;
	}

} // namespace EGGEngine
