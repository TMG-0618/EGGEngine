#pragma once

class Vector3 {

public:

	float x;
	float y;
	float z;

	static const int kColumnWidth = 60;

public:

	Vector3(float x = 0.0f, float y = 0.0f, float z = 0.0f);

	static Vector3 Add(const Vector3& v1, const Vector3& v2);
	static Vector3 Subtract(const Vector3& v1, const Vector3& v2);
	static Vector3 Multiply(float scalar, const Vector3& v);
	static float Dot(const Vector3& v1, const Vector3& v2);
	static float Length(const Vector3& v);
	static float Distance(const Vector3& v1, const Vector3& v2);
	static Vector3 Normalize(const Vector3& v);
	static Vector3 Cross(const Vector3& v1, const Vector3& v2);

	static Vector3 Project(const Vector3& v1, const Vector3& v2);

	static Vector3 Perpendicular(const Vector3& vector);

	static Vector3 Lerp(const Vector3& v1, const Vector3& v2, float t);


	Vector3& operator*=(float s) { x *= s; y *= s, z *= s; return *this; }
	Vector3& operator-=(const Vector3& v) { x -= v.x; y -= v.y, z -= v.z; return *this; }
	Vector3& operator+=(const Vector3& v) { x += v.x; y += v.y, z += v.z; return *this; }
	Vector3& operator/=(float s) { x /= s; y /= s, z /= s; return *this; }

};

Vector3 operator+(const Vector3& v1, const Vector3& v2);
Vector3 operator-(const Vector3& v1, const Vector3& v2);
Vector3 operator*(const float& s, const Vector3& v);
Vector3 operator*(const Vector3& v, const float& s);
Vector3 operator/(const Vector3& v, const float& s);
Vector3 operator-(const Vector3& v);
Vector3 operator+(const Vector3& v);