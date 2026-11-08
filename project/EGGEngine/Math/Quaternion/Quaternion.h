#pragma once
// ============================================================
// Quaternion : 回転を表すクォータニオン (x, y, z がベクトル部、w がスカラー部)
//   ・エンジンの行列は行ベクトル規約 (v * M)。MakeRotateMatrix はそれに合わせた形 (列ベクトルの式の転置)
//   ・掛け算 Multiply(a, b) は「b で回してから a で回す」(a * b)
//   ・オイラー角は Matrix4x4::MakeAffinMatrix と同じ順 (X → Y → Z の順に、ワールドの軸で回す) = qZ * qY * qX
//   授業で作ったクラスがもと。エンジン用に、オイラー角との変換・行列との変換・LookRotation などを足した
// ============================================================
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"

class Quaternion
{

public:
	float x;
	float y;
	float z;
	float w;

	Quaternion() : x(0), y(0), z(0), w(1) {};
	Quaternion(float x, float y, float z, float w) : x(x), y(y), z(z), w(w) {};

	static Quaternion Multiply(const Quaternion& lhs, const Quaternion& rhs);

	static Quaternion IdentityQuaternion();

	static Quaternion Conjugate(const Quaternion& quaternion);

	static float Norm(const Quaternion& quaternion);

	static Quaternion Normalize(const Quaternion& quaternion);

	static Quaternion Inverse(const Quaternion& quaternion);
	static Quaternion MakeRotateAxisAngleQuaternion(const Vector3& axis, float angle);
	static Vector3 RotateVector(const Vector3& vector, const Quaternion& quaternion);
	static Matrix4x4 MakeRotateMatrix(const Quaternion& quaternion);

	static Quaternion DirectionToDirection(const Vector3& from, const Vector3& to);

	static Quaternion Slerp(Quaternion q0, const Quaternion& q1, float t);

	// ---- ここからエンジン用に足した物 ----

	// 4 次元の内積 (1 か -1 に近いほど同じ向き。q と -q は同じ回転)
	static float Dot(const Quaternion& a, const Quaternion& b);
	// 同じ回転か (q と -q も同じとみなす)
	static bool SameRotation(const Quaternion& a, const Quaternion& b, float epsilon = 1.0e-5f);

	// オイラー角 (ラジアン) → クォータニオン。Matrix4x4::MakeAffinMatrix の rotate と同じ回転
	static Quaternion MakeFromEuler(const Vector3& radians);
	// クォータニオン → オイラー角 (ラジアン)。y は -90°〜90°。y が ±90° (ジンバルロック) のときは z = 0 にする
	static Vector3 ToEuler(const Quaternion& quaternion);
	// オイラー角 (度) 版
	static Quaternion MakeFromEulerDegrees(const Vector3& degrees);
	static Vector3 ToEulerDegrees(const Quaternion& quaternion);

	// 回転行列 (行ベクトル規約。拡大率が入っていてもよい) → クォータニオン
	static Quaternion MakeFromRotationMatrix(const Matrix4x4& matrix);
	// +Z が forward、+Y がなるべく up を向く回転
	static Quaternion LookRotation(const Vector3& forward, const Vector3& up = Vector3{ 0.0f, 1.0f, 0.0f });

	// 拡大 → 回転 → 移動 の行列 (Matrix4x4::MakeAffinMatrix のクォータニオン版)
	static Matrix4x4 MakeAffineMatrix(const Vector3& scale, const Quaternion& rotation, const Vector3& translate);

	Quaternion operator*(const Quaternion& rhs) const { return Multiply(*this, rhs); }
	Vector3 operator*(const Vector3& v) const { return RotateVector(v, *this); }
	bool operator==(const Quaternion& rhs) const { return x == rhs.x && y == rhs.y && z == rhs.z && w == rhs.w; }
	bool operator!=(const Quaternion& rhs) const { return !(*this == rhs); }

};
