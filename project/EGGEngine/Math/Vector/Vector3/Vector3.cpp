#include "Vector3.h"
#include <cmath>

Vector3::Vector3(float x, float y, float z)
	: x(x), y(y), z(z) {

}

Vector3 Vector3::Add(const Vector3& v1, const Vector3& v2) {
	Vector3 result;

	result.x = v1.x + v2.x;
	result.y = v1.y + v2.y;
	result.z = v1.z + v2.z;

	return result;
}

Vector3 Vector3::Subtract(const Vector3& v1, const Vector3& v2) {
	Vector3 result;

	result.x = v1.x - v2.x;
	result.y = v1.y - v2.y;
	result.z = v1.z - v2.z;

	return result;
}

Vector3 Vector3::Multiply(float scalar, const Vector3& v) {
	Vector3 result;

	result.x = v.x * scalar;
	result.y = v.y * scalar;
	result.z = v.z * scalar;
	return result;
}

float Vector3::Dot(const Vector3& v1, const Vector3& v2) {

	float result;

	Vector3 v;
	v.x = v1.x * v2.x;
	v.y = v1.y * v2.y;
	v.z = v1.z * v2.z;

	result = v.x + v.y + v.z;

	return result;
}

float Vector3::Length(const Vector3& v) {

	float result;

	result = std::sqrt(Dot(v, v));

	return result;
}

float Vector3::Distance(const Vector3& v1, const Vector3& v2) {
	Vector3 diff = Subtract(v1, v2);
	return Length(diff);
}

Vector3 Vector3::Normalize(const Vector3& v) {

	Vector3 result;

	float length = Length(v);

	if (length == 0.0f)return { 0.0f,0.0f,0.0f };

	result.x = v.x / length;
	result.y = v.y / length;
	result.z = v.z / length;

	return result;
}


Vector3 Vector3::Cross(const Vector3& v1, const Vector3& v2) {

	Vector3 result;

	result = {
		v1.y * v2.z - v1.z * v2.y,
		v1.z * v2.x - v1.x * v2.z,
		v1.x * v2.y - v1.y * v2.x
	};

	return result;
}

Vector3 Vector3::Project(const Vector3& v1, const Vector3& v2) {

	float denom = Dot(v2, v2);
	if (denom == 0.0f) return Vector3(0, 0, 0);

	float t = Dot(v1, v2) / denom;
	return Multiply(t, v2);
}

Vector3 Vector3::Perpendicular(const Vector3& vector) {

	if (vector.x != 0.0f || vector.y != 0.0f) {
		return { -vector.y,vector.x,0.0f };
	}

	return{ 0.0f, -vector.x, vector.y };

}

Vector3 Vector3::Lerp(const Vector3& v1, const Vector3& v2, float t) {
	return Add(Multiply(1 - t, v1), Multiply(t, v2));
}

Vector3 operator+(const Vector3& v1, const Vector3& v2) { return Vector3::Add(v1, v2); }
Vector3 operator-(const Vector3& v1, const Vector3& v2) { return Vector3::Subtract(v1, v2); }
Vector3 operator*(const float& s, const Vector3& v) { return Vector3::Multiply(s, v); }
Vector3 operator*(const Vector3& v, const float& s) { return s * v; }
Vector3 operator/(const Vector3& v, const float& s) { return Vector3::Multiply(1.0f / s, v); }

Vector3 operator-(const Vector3& v) { return { -v.x,-v.y,-v.z }; }
Vector3 operator+(const Vector3& v) { return v; }