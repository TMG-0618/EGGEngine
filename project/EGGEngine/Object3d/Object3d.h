#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include "EGGEngine/WorldTransform/WorldTransform.h"

/// <summary>
/// 3D オブジェクト
/// 「どのモデルを (Model)」「どこに・どの向き・大きさで (WorldTransform)」描くかをまとめたクラス。
///   ・モデルデータ (頂点・マテリアル・テクスチャ) は ModelManager が一括で持っていて、
///     Object3d はそれをポインタで借りるだけ。同じモデルを何個のオブジェクトで使っても読み込みは 1 回。
///   ・ワールド行列 (WorldTransform) はオブジェクトごとに 1 つずつ持つので、座標は個別に指定できる。
///   ・SetModel でいつでも別のモデルに切り替えられる。
///
/// 使い方:
///   // 生成 (ModelManager 経由で読み込み。既に読み込み済みならファイルは読まない)
///   std::unique_ptr<Object3d> player = Object3d::Create("teapot.obj");
///   player->SetTranslate({ 0.0f, 1.0f, 0.0f });
///
///   // 毎フレーム
///   player->Update();                  // ワールド行列を計算して GPU に送る
///   player->Draw(*camera, *light);
///
///   // モデルの切り替え
///   player->SetModel("bunny.obj");
/// </summary>
namespace EGGEngine {

	class Model;
	class Camera;
	class Light;

	class Object3d {
	public:
		// -----------------------------------------------
		// 生成
		// -----------------------------------------------

		/// <summary>モデルを指定して生成する (nullptr なら何も描かないオブジェクト)。Initialize 済みで返す</summary>
		static std::unique_ptr<Object3d> Create(Model* model = nullptr);

		/// <summary>OBJ ファイル名を指定して生成する (ModelManager::Load を使う)。Initialize 済みで返す</summary>
		static std::unique_ptr<Object3d> Create(const std::string& filename, const std::string& directoryPath = "resources");

		Object3d() = default;
		~Object3d() = default;

		// WorldTransform が GPU バッファを持つのでコピーはできない
		Object3d(const Object3d&) = delete;
		Object3d& operator=(const Object3d&) = delete;

		/// <summary>ワールド行列用の定数バッファを作る (Create を使う場合は呼ばなくてよい)</summary>
		void Initialize();

		/// <summary>ワールド行列を計算して GPU に送る。座標などを変えたら Draw の前に呼ぶ</summary>
		void Update();

		/// <summary>モデルに設定されているテクスチャで描画する (モデル未設定なら何もしない)</summary>
		void Draw(const Camera& camera, const Light& light);

		/// <summary>テクスチャを差し替えて描画する (TextureManager::Load のハンドルを渡す)</summary>
		void Draw(const Camera& camera, const Light& light, uint32_t textureHandle);

		// -----------------------------------------------
		// モデル
		// -----------------------------------------------

		/// <summary>使うモデルを切り替える (Model は ModelManager が持っているものを渡す)</summary>
		void SetModel(Model* model) { model_ = model; }

		/// <summary>OBJ ファイル名でモデルを切り替える (ModelManager::Load を使う)</summary>
		void SetModel(const std::string& filename, const std::string& directoryPath = "resources");

		Model* GetModel() const { return model_; }

		// -----------------------------------------------
		// トランスフォーム
		// -----------------------------------------------
		void SetTranslate(const Vector3& translate) { worldTransform_.translate_ = translate; }
		void SetRotate(const Vector3& rotate) { worldTransform_.rotate_ = rotate; }     // ラジアン
		void SetScale(const Vector3& scale) { worldTransform_.scale_ = scale; }

		const Vector3& GetTranslate() const { return worldTransform_.translate_; }
		const Vector3& GetRotate() const { return worldTransform_.rotate_; }
		const Vector3& GetScale() const { return worldTransform_.scale_; }

		/// <summary>親オブジェクトを設定する (親が動くと一緒に動く。nullptr で解除)</summary>
		void SetParent(const Object3d* parent) { worldTransform_.parent_ = parent ? &parent->worldTransform_ : nullptr; }

		/// <summary>このオブジェクトのワールド行列 (最後に Update したときの値)</summary>
		const Matrix4x4& GetWorldMatrix() const { return worldTransform_.matWorld_; }

		/// <summary>ワールド座標 (ワールド行列の平行移動成分)</summary>
		Vector3 GetWorldPosition() const;

		/// <summary>WorldTransform を直接触りたいとき用 (ImGui で値をいじるなど)</summary>
		WorldTransform& GetWorldTransform() { return worldTransform_; }
		const WorldTransform& GetWorldTransform() const { return worldTransform_; }

	private:
		// 借りているモデル (実体は ModelManager が持つので、ここでは解放しない)
		Model* model_ = nullptr;

		// このオブジェクト専用のワールド変換 (スケール・回転・平行移動とワールド行列)
		WorldTransform worldTransform_;
	};

} // namespace EGGEngine
