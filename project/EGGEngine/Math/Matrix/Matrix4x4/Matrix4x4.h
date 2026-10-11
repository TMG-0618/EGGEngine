#pragma once
#include"EGGEngine/Math/Vector/Vector3/Vector3.h"
#include <cstdint>

class Matrix4x4 {

public:

	float m[4][4]{};

	static const int kRowHeight = 20;
	static const int kColumnWidth = 60;

public:

	static Matrix4x4 Add(const Matrix4x4& m1, const Matrix4x4& m2);
	static Matrix4x4 Subtract(const Matrix4x4& m1, const Matrix4x4& m2);
	static Matrix4x4 Multiply(const Matrix4x4& m1, const Matrix4x4& m2);
	static Matrix4x4 Inverse(const Matrix4x4& m);
	static Matrix4x4 Transpose(const Matrix4x4& m);
	static Matrix4x4 MakeIdentity();

	static Matrix4x4 MakeTranslateMatrix(const Vector3& translate);
	static Matrix4x4 MakeScaleMatrix(const Vector3& scale);
	static Vector3 Transform(const Vector3& vector, const Matrix4x4& matrix);

	static Matrix4x4 MakeRotateXMatrix(float radian);
	static Matrix4x4 MakeRotateYMatrix(float radian);
	static Matrix4x4 MakeRotateZMatrix(float radian);

	static Matrix4x4 MakeAffinMatrix(const Vector3& scale, const Vector3& rotate, const Vector3& translate);

	//カメラ
	static Matrix4x4 MakePerspectiveFovMatrix(float fovY, float aspectRatio, float nearClip, float farClip);
	static Matrix4x4 MakeOrthographicMatrix(float left, float top, float right, float bottom, float nearClip, float farClip);
	static Matrix4x4 MakeViewportMatrix(float left, float top, float width, float height, float minDepth, float maxDepth);

	/// <summary>
	/// OBBのWorldMatrix生成以外で使わないこと
	/// </summary>
	/// <param name="obbCenter">OBBの中心</param>
	/// <param name="obbOrientations">OBBの軸</param>
	/// <returns></returns>
	static Matrix4x4 MakeOBBWorldMatrix(const Vector3& obbCenter, const Vector3 obbOrientations[3]);

	static Vector3 TransformNormal(const Vector3& v, const Matrix4x4& m);
};


Matrix4x4 operator+(const Matrix4x4& m1, const Matrix4x4& m2);
Matrix4x4 operator-(const Matrix4x4& m1, const Matrix4x4& m2);
Matrix4x4 operator*(const Matrix4x4& m1, const Matrix4x4& m2);
