#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <wrl.h>
#include <d3d12.h>
#include "EGGEngine/Core/MyEngineTypes.h"
#include "EGGEngine/WorldTransform/WorldTransform.h"

/// <summary>
/// 3D オブジェクト
/// 「どのモデルを (Model)」「どこに・どの向き・大きさで (WorldTransform)」描くかをまとめたクラス。
///   ・モデルデータ (頂点・マテリアル・テクスチャ) は ModelManager が一括で持っていて、
///     Object3d はそれをポインタで借りるだけ。同じモデルを何個のオブジェクトで使っても読み込みは 1 回。
///   ・ワールド行列 (WorldTransform) はオブジェクトごとに 1 つずつ持つので、座標は個別に指定できる。
///   ・色・UV 変換もオブジェクトごとに持てるので、同じモデルでもオブジェクトごとに色を変えられる
///     (設定していない項目は、モデル側の値 (MTL の色や Model::SetColor) がそのまま使われる)。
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
///
///   // 同じモデルを使う別オブジェクトだけ赤くする (ファイルは読み直さない)
///   std::unique_ptr<Object3d> enemy = Object3d::Create("teapot.obj");
///   enemy->SetColor({ 1.0f, 0.2f, 0.2f, 1.0f });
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
		~Object3d();

		// WorldTransform が GPU バッファを持つのでコピーはできない
		Object3d(const Object3d&) = delete;
		Object3d& operator=(const Object3d&) = delete;

		/// <summary>ワールド行列・マテリアル用の定数バッファを作る (Create を使う場合は呼ばなくてよい)</summary>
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
		// マテリアル (このオブジェクトだけの色・UV 変換)
		// -----------------------------------------------

		/// <summary>このオブジェクトだけの色 (RGBA 0～1、テクスチャに掛け算される) を設定する</summary>
		void SetColor(const Vector4& color) { color_ = color; hasColor_ = true; }

		/// <summary>色の設定をやめて、モデルの色に戻す</summary>
		void ResetColor() { hasColor_ = false; }

		/// <summary>実際に使われる色 (未設定ならモデルの色)</summary>
		Vector4 GetColor() const;
		bool HasColor() const { return hasColor_; }

		/// <summary>このオブジェクトだけの UV 変換 (テクスチャのスクロールなど) を設定する</summary>
		void SetUVTransform(const Vector2& scale, float rotate, const Vector2& translate);

		/// <summary>UV 変換の設定をやめて、モデルの UV 変換に戻す</summary>
		void ResetUVTransform() { hasUVTransform_ = false; }

		// -----------------------------------------------
		// トランスフォーム
		// -----------------------------------------------
		void SetTranslate(const Vector3& translate) { worldTransform_.translate_ = translate; }
		void SetRotate(const Vector3& rotate) { worldTransform_.SetRotateEuler(rotate); }     // オイラー角 (ラジアン)
		void SetRotation(const Quaternion& rotation) { worldTransform_.rotation_ = rotation; }
		void SetScale(const Vector3& scale) { worldTransform_.scale_ = scale; }

		const Vector3& GetTranslate() const { return worldTransform_.translate_; }
		Vector3 GetRotate() const { return worldTransform_.GetRotateEuler(); }     // オイラー角 (ラジアン)
		const Quaternion& GetRotation() const { return worldTransform_.rotation_; }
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

		// このオブジェクト専用のマテリアル定数バッファ (色・UV を上書きしたときだけ描画に使う)
		Microsoft::WRL::ComPtr<ID3D12Resource> materialResource_;
		Material* materialData_ = nullptr;

		Vector4   color_ = { 1.0f, 1.0f, 1.0f, 1.0f };
		bool      hasColor_ = false;
		Matrix4x4 uvTransform_ = Matrix4x4::MakeIdentity();
		bool      hasUVTransform_ = false;

		/// <summary>色か UV のどちらかを上書きしているか (false ならモデルのマテリアルで描く)</summary>
		bool HasOwnMaterial() const { return hasColor_ || hasUVTransform_; }

		/// <summary>モデルのマテリアルをもとに、上書きした項目だけ差し替えて定数バッファへ書き込む</summary>
		void UpdateMaterial();
	};

} // namespace EGGEngine
