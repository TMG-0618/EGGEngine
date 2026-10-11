#include "Random.h"

std::random_device seedGenerator;
std::mt19937 randomEngine(seedGenerator());

int RandomInt(int min, int max) {
    std::uniform_int_distribution<int> dist(min, max);

    return dist(randomEngine);
}

float RandomFloat(float min, float max) {
    std::uniform_real_distribution<float> dist(min, max);

    return dist(randomEngine);
}

Vector3 RandomVector3(const Vector3& min, const Vector3& max) {
    Vector3 result;
    result.x = RandomFloat(min.x, max.x);
    result.y = RandomFloat(min.y, max.y);
    result.z = RandomFloat(min.z, max.z);

    return result;
}
Vector4 RandomVector4(const Vector4& min, const Vector4& max) {
    Vector4 result;
    result.x = RandomFloat(min.x, max.x);
    result.y = RandomFloat(min.y, max.y);
    result.z = RandomFloat(min.z, max.z);
    result.w = RandomFloat(min.w, max.w);

    return result;
}