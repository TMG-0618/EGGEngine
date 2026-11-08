#include "Quaternion.h"
#include<cmath>

Quaternion Quaternion::Multiply(const Quaternion& lhs, const Quaternion& rhs) {
	
	Vector3 v1{ lhs.x, lhs.y, lhs.z };
	Vector3 v2{ rhs.x, rhs.y, rhs.z };

	Quaternion result;

	result.w = lhs.w * rhs.w - Vector3::Dot(v1, v2);

	Vector3 VectorPart = Vector3::Add(Vector3::Add(Vector3::Multiply(lhs.w, v2), Vector3::Multiply(rhs.w, v1)), Vector3::Cross(v1, v2));

	result.x = VectorPart.x;
	result.y = VectorPart.y;
	result.z = VectorPart.z;

	return result;
}

Quaternion Quaternion::IdentityQuaternion() {
	return Quaternion(0.0f, 0.0f, 0.0f, 1.0f);
}

Quaternion Quaternion::Conjugate(const Quaternion& quaternion) {
	return Quaternion(-quaternion.x, -quaternion.y, -quaternion.z, quaternion.w);
}

float Quaternion::Norm(const Quaternion& quaternion) {
	return sqrtf(quaternion.w * quaternion.w + quaternion.x * quaternion.x + quaternion.y * quaternion.y + quaternion.z * quaternion.z);
}

Quaternion Quaternion::Normalize(const Quaternion& quaternion) {
	float n = Norm(quaternion);
	if (n == 0.0f) {
		return IdentityQuaternion();
	}

	return Quaternion(quaternion.x / n, quaternion.y / n, quaternion.z / n, quaternion.w / n);
}

Quaternion Quaternion::Inverse(const Quaternion& quaternion) {

	Quaternion conj = Conjugate(quaternion);

	float norm_sq = Norm(quaternion) * Norm(quaternion);
	if (norm_sq == 0.0f) {
		return IdentityQuaternion();
	}

	return Quaternion(conj.x / norm_sq, conj.y / norm_sq, conj.z / norm_sq, conj.w / norm_sq);
}

Quaternion Quaternion::MakeRotateAxisAngleQuaternion(const Vector3& axis, float angle) {
	const float length = Vector3::Length(axis);
	if (length == 0.0f) {
		return IdentityQuaternion();
	}

	const float halfAngle = angle * 0.5f;
	const float scale = std::sin(halfAngle) / length;
	return Quaternion(axis.x * scale, axis.y * scale, axis.z * scale, std::cos(halfAngle));
}

Vector3 Quaternion::RotateVector(const Vector3& vector, const Quaternion& quaternion) {
	const Quaternion q = Normalize(quaternion);
	const Vector3 qv{ q.x, q.y, q.z };
	const Vector3 t = Vector3::Multiply(2.0f, Vector3::Cross(qv, vector));
	return Vector3::Add(vector, Vector3::Add(Vector3::Multiply(q.w, t), Vector3::Cross(qv, t)));
}

Matrix4x4 Quaternion::MakeRotateMatrix(const Quaternion& quaternion) {
	const Quaternion q = Normalize(quaternion);
	const float xx = q.x * q.x;
	const float yy = q.y * q.y;
	const float zz = q.z * q.z;
	const float xy = q.x * q.y;
	const float xz = q.x * q.z;
	const float yz = q.y * q.z;
	const float xw = q.x * q.w;
	const float yw = q.y * q.w;
	const float zw = q.z * q.w;

	Matrix4x4 result = Matrix4x4::MakeIdentity();
	// The project uses row vectors, so this is the transpose of the usual column-vector form.
	result.m[0][0] = 1.0f - 2.0f * (yy + zz);
	result.m[0][1] = 2.0f * (xy + zw);
	result.m[0][2] = 2.0f * (xz - yw);
	result.m[1][0] = 2.0f * (xy - zw);
	result.m[1][1] = 1.0f - 2.0f * (xx + zz);
	result.m[1][2] = 2.0f * (yz + xw);
	result.m[2][0] = 2.0f * (xz + yw);
	result.m[2][1] = 2.0f * (yz - xw);
	result.m[2][2] = 1.0f - 2.0f * (xx + yy);
	return result;
}


Quaternion Quaternion::DirectionToDirection(const Vector3& from, const Vector3& to) {

	const float tolerance = 1.0e-6f;

	float dot = Vector3::Dot(from, to);
	if (dot <= -1.0f + tolerance) {

		Vector3 axis;

		if (from.x != 0.0f || from.y != 0.0f) {
			axis = Vector3::Normalize({ from.y, -from.x, 0.0f });
		} else {
			axis = Vector3::Normalize({ from.z, 0.0f, -from.x });
		}

		return Quaternion{ axis.x, axis.y, axis.z, 0.0f };
		
	}

	Vector3 cross = Vector3::Cross(from, to);

	Quaternion rotation{
		cross.x,cross.y,cross.z,
		1.0f + dot
	};

	return Quaternion::Normalize(rotation);

}

Quaternion Quaternion::Slerp(Quaternion q0, const Quaternion& q1, float t) {

	// 内積は w も入れた 4 次元で取る (xyz だけだと、角度を正しく測れない)
	float dot = Dot(q0, q1);

	if (dot < 0.0f) {
		q0 = {-q0.x, -q0.y, -q0.z, -q0.w};
		dot = -dot;
	}

	// ほとんど同じ向きなら sin(theta) が 0 に近くて割れないので、線形補間して正規化する
	if (dot > 0.9995f) {
		return Normalize(Quaternion(
			q0.x + (q1.x - q0.x) * t,
			q0.y + (q1.y - q0.y) * t,
			q0.z + (q1.z - q0.z) * t,
			q0.w + (q1.w - q0.w) * t));
	}

	float theta = std::acos(dot);

	float scale0;
	float scale1;

	scale0 = std::sin((1.0f - t) * theta) / std::sin(theta);
	scale1 = std::sin(t * theta) / std::sin(theta);

	return Quaternion(
		scale0 * q0.x + scale1 * q1.x,
		scale0 * q0.y + scale1 * q1.y,
		scale0 * q0.z + scale1 * q1.z,
		scale0 * q0.w + scale1 * q1.w
	);
}

// ============================================================
// エンジン用に足した物
// ============================================================
namespace {
	constexpr float kPi = 3.14159265358979f;
	constexpr float kDegToRad = kPi / 180.0f;
	constexpr float kRadToDeg = 180.0f / kPi;
}

float Quaternion::Dot(const Quaternion& a, const Quaternion& b) {
	return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}

bool Quaternion::SameRotation(const Quaternion& a, const Quaternion& b, float epsilon) {
	const float na = Norm(a), nb = Norm(b);
	if (na == 0.0f || nb == 0.0f) return na == nb;
	return std::fabs(Dot(a, b) / (na * nb)) >= 1.0f - epsilon;
}

Quaternion Quaternion::MakeFromEuler(const Vector3& radians) {
	// 行ベクトルの Rx * Ry * Rz は「X で回す → Y で回す → Z で回す」なので、クォータニオンは qZ * qY * qX
	const Quaternion qx = MakeRotateAxisAngleQuaternion(Vector3{ 1.0f, 0.0f, 0.0f }, radians.x);
	const Quaternion qy = MakeRotateAxisAngleQuaternion(Vector3{ 0.0f, 1.0f, 0.0f }, radians.y);
	const Quaternion qz = MakeRotateAxisAngleQuaternion(Vector3{ 0.0f, 0.0f, 1.0f }, radians.z);
	return Multiply(qz, Multiply(qy, qx));
}

Vector3 Quaternion::ToEuler(const Quaternion& quaternion) {
	// M = Rx * Ry * Rz (行ベクトル) の成分 :
	//   M[0][2] = -sin(y)、M[0][0] = cos(y)cos(z)、M[0][1] = cos(y)sin(z)、M[1][2] = sin(x)cos(y)、M[2][2] = cos(x)cos(y)
	const Matrix4x4 m = MakeRotateMatrix(quaternion);
	const float sy = -m.m[0][2];
	Vector3 result;
	if (std::fabs(sy) < 0.99999f) {
		result.y = std::asin(sy);
		result.x = std::atan2(m.m[1][2], m.m[2][2]);
		result.z = std::atan2(m.m[0][1], m.m[0][0]);
	} else {
		// ジンバルロック (y = ±90°) : x と z の区別が付かないので z = 0 にして、残りを x に入れる
		//   z = 0 のとき M[1][0] = sin(x)sin(y)、M[1][1] = cos(x)
		result.y = sy > 0.0f ? kPi * 0.5f : -kPi * 0.5f;
		result.x = std::atan2(m.m[1][0] * (sy > 0.0f ? 1.0f : -1.0f), m.m[1][1]);
		result.z = 0.0f;
	}
	return result;
}

Quaternion Quaternion::MakeFromEulerDegrees(const Vector3& degrees) {
	return MakeFromEuler(Vector3{ degrees.x * kDegToRad, degrees.y * kDegToRad, degrees.z * kDegToRad });
}

Vector3 Quaternion::ToEulerDegrees(const Quaternion& quaternion) {
	const Vector3 r = ToEuler(quaternion);
	return Vector3{ r.x * kRadToDeg, r.y * kRadToDeg, r.z * kRadToDeg };
}

Quaternion Quaternion::MakeFromRotationMatrix(const Matrix4x4& matrix) {
	// 行の長さ (拡大率) で割って、回転だけにする
	float r[3][3];
	for (int i = 0; i < 3; ++i) {
		const float length = std::sqrt(matrix.m[i][0] * matrix.m[i][0] + matrix.m[i][1] * matrix.m[i][1] + matrix.m[i][2] * matrix.m[i][2]);
		const float inv = length > 1.0e-8f ? 1.0f / length : 0.0f;
		for (int j = 0; j < 3; ++j) r[i][j] = matrix.m[i][j] * inv;
	}
	// MakeRotateMatrix の逆 (r は列ベクトルの回転行列の転置)。対角の大きい所から求めると誤差が少ない
	Quaternion q;
	const float trace = r[0][0] + r[1][1] + r[2][2];
	if (trace > 0.0f) {
		const float s = std::sqrt(trace + 1.0f) * 2.0f;     // 4w
		q.w = 0.25f * s;
		q.x = (r[1][2] - r[2][1]) / s;
		q.y = (r[2][0] - r[0][2]) / s;
		q.z = (r[0][1] - r[1][0]) / s;
	} else if (r[0][0] > r[1][1] && r[0][0] > r[2][2]) {
		const float s = std::sqrt(1.0f + r[0][0] - r[1][1] - r[2][2]) * 2.0f;     // 4x
		q.w = (r[1][2] - r[2][1]) / s;
		q.x = 0.25f * s;
		q.y = (r[0][1] + r[1][0]) / s;
		q.z = (r[2][0] + r[0][2]) / s;
	} else if (r[1][1] > r[2][2]) {
		const float s = std::sqrt(1.0f + r[1][1] - r[0][0] - r[2][2]) * 2.0f;     // 4y
		q.w = (r[2][0] - r[0][2]) / s;
		q.x = (r[0][1] + r[1][0]) / s;
		q.y = 0.25f * s;
		q.z = (r[1][2] + r[2][1]) / s;
	} else {
		const float s = std::sqrt(1.0f + r[2][2] - r[0][0] - r[1][1]) * 2.0f;     // 4z
		q.w = (r[0][1] - r[1][0]) / s;
		q.x = (r[2][0] + r[0][2]) / s;
		q.y = (r[1][2] + r[2][1]) / s;
		q.z = 0.25f * s;
	}
	return Normalize(q);
}

Quaternion Quaternion::LookRotation(const Vector3& forward, const Vector3& up) {
	const float length = Vector3::Length(forward);
	if (length < 1.0e-8f) return IdentityQuaternion();
	const Vector3 f = Vector3::Multiply(1.0f / length, forward);
	Vector3 right = Vector3::Cross(up, f);
	if (Vector3::Length(right) < 1.0e-6f) {
		// up と forward が平行 (真上・真下を向く) : 別の軸を up の代わりにする
		right = Vector3::Cross(std::fabs(f.z) < 0.9f ? Vector3{ 0.0f, 0.0f, 1.0f } : Vector3{ 1.0f, 0.0f, 0.0f }, f);
	}
	right = Vector3::Normalize(right);
	const Vector3 u = Vector3::Cross(f, right);
	// 行ベクトル規約 : 行 0 = +X の行き先 (right)、行 1 = +Y (up)、行 2 = +Z (forward)
	Matrix4x4 m = Matrix4x4::MakeIdentity();
	m.m[0][0] = right.x; m.m[0][1] = right.y; m.m[0][2] = right.z;
	m.m[1][0] = u.x;     m.m[1][1] = u.y;     m.m[1][2] = u.z;
	m.m[2][0] = f.x;     m.m[2][1] = f.y;     m.m[2][2] = f.z;
	return MakeFromRotationMatrix(m);
}

Matrix4x4 Quaternion::MakeAffineMatrix(const Vector3& scale, const Quaternion& rotation, const Vector3& translate) {
	Matrix4x4 result = Matrix4x4::Multiply(Matrix4x4::MakeScaleMatrix(scale), MakeRotateMatrix(rotation));
	result.m[3][0] = translate.x;
	result.m[3][1] = translate.y;
	result.m[3][2] = translate.z;
	return result;
}
