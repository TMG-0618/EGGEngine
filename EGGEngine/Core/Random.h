#pragma once
#include <random>

extern std::random_device seedGenerator;
extern std::mt19937 randomEngine;

int RandomInt(int min, int max);
float RandomFloat(float min, float max);