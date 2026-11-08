#pragma once
#include"EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"
#include"EGGEngine/Math/Vector/Vector3/Vector3.h"
#include"EGGEngine/Math/Quaternion/Quaternion.h"
#include <d3d12.h>
#include <type_traits>
#include <wrl.h>

namespace EGGEngine {

	// 定数バッファ用データ構造体
	struct ConstBufferDataWorldTransform {
		Matrix4x4 matWorld; // ローカル → ワールド変換行列
		Matrix4x4 matWorldInverseTranspose; // ワールド行列の逆転置行列 (法線の変換用)
	};

	/// <summary>
	/// ワールド変換データ
	/// </summary>
	class WorldTransform {
	public:
		// ローカルスケール
		Vector3 scale_ = { 1.0f, 1.0f, 1.0f };
		// ローカルの回転 (クォータニオン)。オイラー角で決めたいときは SetRotateEuler
		Quaternion rotation_ = Quaternion::IdentityQuaternion();
		// ローカル座標
		Vector3 translate_ = { 0.0f, 0.0f, 0.0f };
		// ローカル → ワールド変換行列
		Matrix4x4 matWorld_;
		// 親となるワールド変換へのポインタ
		const WorldTransform* parent_ = nullptr;

		WorldTransform() = default;
		~WorldTransform() { if (constBuffer_) constBuffer_->Unmap(0, nullptr); }

		/// <summary>
		/// 初期化
		/// </summary>
		void Initialize();
		/// <summary>
		/// 定数バッファ生成
		/// </summary>
		void CreateConstBuffer();
		/// <summary>
		/// マッピングする
		/// </summary>
		void Map();
		/// <summary>
		/// 行列を転送する
		/// </summary>
		void TransferMatrix();

		void ComputeLocalToWorld();

		/// <summary>オイラー角 (ラジアン。X → Y → Z の順) で回転を決める</summary>
		void SetRotateEuler(const Vector3& radians) { rotation_ = Quaternion::MakeFromEuler(radians); }
		/// <summary>今の回転をオイラー角 (ラジアン) で</summary>
		Vector3 GetRotateEuler() const { return Quaternion::ToEuler(rotation_); }

		/// <summary>
		/// 外で計算したワールド行列をそのまま使って転送する (関節など、scale / rotate / translate だけでは表せない姿勢用)
		/// </summary>
		void SetWorldMatrix(const Matrix4x4& world);

		/// <summary>
		/// ワールド行列の逆転置行列を求める。法線はこれで変換すると、非均一スケールでも面に垂直なままになる。
		/// 大きさ 0 の軸があって逆行列が作れないときは、ワールド行列をそのまま返す
		/// </summary>
		static Matrix4x4 ComputeInverseTranspose(const Matrix4x4& world);
		/// <summary>
		/// 定数バッファの取得
		/// </summary>
		/// <returns>定数バッファ</returns>
		const Microsoft::WRL::ComPtr<ID3D12Resource>& GetConstBuffer() const { return constBuffer_; }

		void Reset() { constBuffer_.Reset(); constMap = nullptr; }

	private:
		// 定数バッファ
		Microsoft::WRL::ComPtr<ID3D12Resource> constBuffer_;
		// マッピング済みアドレス
		ConstBufferDataWorldTransform* constMap = nullptr;
		// コピー禁止
		WorldTransform(const WorldTransform&) = delete;
		WorldTransform& operator=(const WorldTransform&) = delete;

	};

	static_assert(!std::is_copy_assignable_v<WorldTransform>);

}