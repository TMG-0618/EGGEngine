#pragma once
#include <random>
#include"EGGEngine/Math/Vector/VectorIncludeFile.h"

extern std::random_device seedGenerator;
extern std::mt19937 randomEngine;

int RandomInt(int min, int max);
float RandomFloat(float min, float max);
Vector3 RandomVector3(const Vector3& min, const Vector3& max);
Vector4 RandomVector4(const Vector4& min, const Vector4& max);
