#include "Vector2.h"
#include<math.h>

// 加算
Vector2 Vector2::operator+(const Vector2& other) const {
	return Vector2(x + other.x, y + other.y);
}

Vector2 Vector2::operator+(float scalar) const {
	return Vector2(x + scalar, y + scalar);
}

Vector2& Vector2::operator+=(const Vector2& other) {
	x += other.x;
	y += other.y;
	return *this;
}

Vector2& Vector2::operator+=(float scalar) {
	x += scalar;
	y += scalar;
	return *this;
}
// 減算
Vector2 Vector2::operator-(const Vector2& other) const {
	return Vector2(x - other.x, y - other.y);
}

Vector2 Vector2::operator-(float scalar) const {
	return Vector2(x - scalar, y - scalar);
}

Vector2& Vector2::operator-=(const Vector2& other) {
	x -= other.x;
	y -= other.y;
	return *this;
}
Vector2& Vector2::operator-=(float scalar) {
	x -= scalar;
	y -= scalar;
	return *this;
}
// スカラー倍
Vector2 Vector2::operator*(const Vector2& other)const {
	return Vector2(x * other.x, y * other.y);
}

Vector2 Vector2::operator*(float scalar) const {
	return Vector2(x * scalar, y * scalar);
}

Vector2& Vector2::operator*=(const Vector2& other) {
	x *= other.x;
	y *= other.y;
	return *this;
}
Vector2& Vector2::operator*=(float scalar) {
	x *= scalar;
	y *= scalar;
	return *this;
}
// スカラー除算
Vector2 Vector2::operator/(const Vector2& other)const {
	return Vector2(x / other.x, y / other.y);
}

Vector2 Vector2::operator/(float scalar) const {
	return Vector2(x / scalar, y / scalar);
}

Vector2& Vector2::operator/=(const Vector2& other) {
	x /= other.x;
	y /= other.y;
	return *this;
}
Vector2& Vector2::operator/=(float scalar) {
	x /= scalar;
	y /= scalar;
	return *this;
}

//イコール
bool Vector2::operator==(const Vector2& other) const {
	return x == other.x && y == other.y;
}

//ノットイコール
bool Vector2::operator!=(const Vector2& other) const {
	return !(*this == other);
}

// ベクトルの長さ
float Vector2::Length() const {
	return sqrtf(x * x + y * y);
}

// 正規化
Vector2 Vector2::Normalize() const {
	float len = Length();
	if (len == 0.0f) return Vector2(0.0f, 0.0f);
	return Vector2(x / len, y / len);
}

// 内積
float Vector2::Dot(const Vector2& a, const Vector2& b) {
	return a.x * b.x + a.y * b.y;
}

//外積
float Vector2::Cross(const Vector2& a, const Vector2& b) {
	return a.x * b.y - a.y * b.x;
}

//距離
float Vector2::Distance(const Vector2& a, const Vector2& b) {
	return (b - a).Length();
}

//距離の二乗
float Vector2::DistanceSquared(const Vector2& a, const Vector2& b) {
	Vector2 diff = b - a;
	return diff.x * diff.x + diff.y * diff.y;
}

//回転
Vector2 Vector2::Rotate(float radians) const {
	float cosTheta = cosf(radians);
	float sinTheta = sinf(radians);
	return Vector2(x * cosTheta - y * sinTheta, x * sinTheta + y * cosTheta);
}

//線形補完
Vector2 Vector2::Lerp(const Vector2& a, const Vector2& b, float t) {
	return a + (b - a) * t;
}