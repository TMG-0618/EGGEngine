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