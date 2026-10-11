#pragma once
#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>

/// <summary>
/// モデルマネージャ
/// 3D モデルデータ (Model) の読み込みと保持をまとめて受け持つシングルトンクラス。
/// 同じファイルを何回 Load しても、ファイルを読むのは最初の 1 回だけで、
/// 2 回目以降は読み込み済みの Model を返す (3D オブジェクトの数だけファイルを読まない)。
///
/// 使い方:
///   // 読み込み (同じパスなら同じ Model* が返る)
///   EGGEngine::Model* teapot = ModelManager::Load("teapot.obj");
///
///   // 3D オブジェクトに渡して使う (Model はここが持っているので delete しない)
///   auto object = Object3d::Create(teapot);
///   object->SetModel("bunny.obj");   // 別のモデルに切り替え
///
/// Model の寿命:
///   EGGEngine::Finalize() で Finalize() が呼ばれるまで保持する。
///   Object3d は Model をポインタで借りているだけなので、途中で解放はしない。
/// </summary>
namespace EGGEngine {

	class Model;

	class ModelManager {
	public:
		// -----------------------------------------------
		// シングルトン
		// -----------------------------------------------
		static ModelManager* GetInstance();
		ModelManager(const ModelManager&) = delete;
		ModelManager& operator=(const ModelManager&) = delete;

		// -----------------------------------------------
		// 静的ヘルパー (内部で GetInstance() を呼ぶ)
		// -----------------------------------------------

		/// <summary>
		/// OBJ ファイルを読み込み、Model を返す。読み込み済みならファイルは読まずにそれを返す。
		/// 戻り値の Model は ModelManager が持っているので、呼び出し側で delete しないこと。
		/// </summary>
		/// <param name="filename">OBJ ファイル名 (例: "teapot.obj")</param>
		/// <param name="directoryPath">OBJ のあるフォルダ (既定: "resources")</param>
		static Model* Load(const std::string& filename, const std::string& directoryPath = "resources");

		/// <summary>読み込み済みの Model を探す。まだ読み込んでいなければ nullptr (ファイルは読まない)</summary>
		static Model* Find(const std::string& filename, const std::string& directoryPath = "resources");

		// -----------------------------------------------
		// インスタンスメソッド
		// -----------------------------------------------

		/// <summary>全モデルを解放する。DirectXCommon::Finalize() より前に呼ぶこと</summary>
		void Finalize();

		/// <summary>読み込み済みのモデル数</summary>
		size_t GetLoadedCount() const { return models_.size(); }

	private:
		ModelManager() = default;
		~ModelManager() = default;

		/// <summary>"resources" + "teapot.obj" → "resources/teapot.obj" (区切り文字は / にそろえる)</summary>
		static std::string MakeKey(const std::string& filename, const std::string& directoryPath);

		// キー = フォルダ + ファイル名、値 = 読み込んだ Model
		std::unordered_map<std::string, std::unique_ptr<Model>> models_;
	};

} // namespace EGGEngine
