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
	static Vector3 Normalize(const Vector3& v);
	static Vector3 Cross(const Vector3& v1, const Vector3& v2);

	static void VectorScreenPrintf(int x, int y, const Vector3& vector, const char* label);

	static Vector3 Project(const Vector3& v1, const Vector3& v2);

	static Vector3 Perpendicular(const Vector3& vector);
};

