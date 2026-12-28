#include "Core/Utility/PerlinNoise.h"
#include <cstdint>
#include <numeric>
#include <random>
#include <algorithm>
#include <cmath>

namespace Irufemi {

PerlinNoise::PerlinNoise(unsigned int seed) {
    p_.resize(256);
    std::iota(p_.begin(), p_.end(), 0);
    std::default_random_engine engine(seed);
    std::shuffle(p_.begin(), p_.end(), engine);
    p_.insert(p_.end(), p_.begin(), p_.end());
}

float PerlinNoise::Fade(float t) const {
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

float PerlinNoise::Lerp(float t, float a, float b) const {
    return a + t * (b - a);
}

float PerlinNoise::Grad(int32_t hash, float x, float y, float z) const {
    int32_t h = hash & 15;
    float u = h < 8 ? x : y;
    float v = h < 4 ? y : h == 12 || h == 14 ? x : z;
    return ((h & 1) == 0 ? u : -u) + ((h & 2) == 0 ? v : -v);
}

float PerlinNoise::Noise(float x, float y, float z) const {
    int32_t X = (int32_t)std::floor(x) & 255;
    int32_t Y = (int32_t)std::floor(y) & 255;
    int32_t Z = (int32_t)std::floor(z) & 255;

    x -= std::floor(x);
    y -= std::floor(y);
    z -= std::floor(z);

    float u = Fade(x);
    float v = Fade(y);
    float w = Fade(z);

    int32_t A = p_[X] + Y;
    int32_t AA = p_[A] + Z;
    int32_t AB = p_[A + 1] + Z;
    int32_t B = p_[X + 1] + Y;
    int32_t BA = p_[B] + Z;
    int32_t BB = p_[B + 1] + Z;

    return Lerp(w,
                Lerp(v, Lerp(u, Grad(p_[AA], x, y, z), Grad(p_[BA], x - 1.0f, y, z)),
                     Lerp(u, Grad(p_[AB], x, y - 1.0f, z), Grad(p_[BB], x - 1.0f, y - 1.0f, z))),
                Lerp(v, Lerp(u, Grad(p_[AA + 1], x, y, z - 1.0f), Grad(p_[BA + 1], x - 1.0f, y, z - 1.0f)),
                     Lerp(u, Grad(p_[AB + 1], x, y - 1.0f, z - 1.0f), Grad(p_[BB + 1], x - 1.0f, y - 1.0f, z - 1.0f))));
}

float PerlinNoise::Noise(float x) const {
    return Noise(x, 0.0f, 0.0f);
}

float PerlinNoise::Noise(float x, float y) const {
    return Noise(x, y, 0.0f);
}

float PerlinNoise::Noise1D(float x) const {
    return Noise(x);
}

float PerlinNoise::Noise2D(float x, float y) const {
    return Noise(x, y, 0.0f);
}

float PerlinNoise::Noise3D(float x, float y, float z) const {
    return Noise(x, y, z);
}

} // namespace Irufemi
