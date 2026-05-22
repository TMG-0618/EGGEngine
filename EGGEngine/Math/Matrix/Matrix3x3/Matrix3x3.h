#pragma once
#include"EGGEngine/Math/Vector/Vector2/Vector2.h"

class Matrix3x3{

public:

	float m[3][3];

	Matrix3x3();

	static Matrix3x3 Multiply(Matrix3x3 matrix1, Matrix3x3 matrix2);

	static Matrix3x3 MakeRotateMatrix(float theta);

	static Matrix3x3 MakeScaleMatrix(Vector2 scale);

	static Matrix3x3 MakeTranslateMatrix(Vector2 translate);

	static Vector2 Transform(Vector2 vector, Matrix3x3 matrix);

	static Matrix3x3 MakeAffineMatrix(Vector2 scale, float rotate, Vector2 translate);

	static Matrix3x3 Inverse(Matrix3x3 matrix);

	static Matrix3x3 MakeOrthographicMatrix(float left, float top, float right, float bottom);

	static Matrix3x3 MakeViewportMatrix(float left, float top, float width, float height);

	static Matrix3x3 Identity();

	static Matrix3x3 Transpose(const Matrix3x3& matrix);

};

