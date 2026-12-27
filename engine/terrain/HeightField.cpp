#include "engine/terrain/Terrain.hpp"
#include <algorithm>
#include <cmath>
#include <stb_image.h>

namespace vae {
namespace {
// Integer hashing makes each lattice point reproducible, including negative world coordinates.
float noisePoint(int x, int z, unsigned seed) {
    unsigned hash = unsigned(x) * 0x9e3779b9u ^ unsigned(z) * 0x85ebca6bu ^ seed;
    hash = (hash ^ (hash >> 16)) * 0x7feb352du;
    hash = (hash ^ (hash >> 15)) * 0x846ca68bu;
    hash ^= hash >> 16;
    return float(hash >> 8) * (2.0f / 16777215.0f) - 1;
}
float smooth(float t) {
    return t * t * (3 - 2 * t);
}
float noise(float x, float z, unsigned seed) {
    int ix = int(std::floor(x)), iz = int(std::floor(z));
    float u = smooth(x - ix), v = smooth(z - iz);
    return std::lerp(std::lerp(noisePoint(ix, iz, seed), noisePoint(ix + 1, iz, seed), u),
                     std::lerp(noisePoint(ix, iz + 1, seed), noisePoint(ix + 1, iz + 1, seed), u), v);
}
} // namespace
HeightField::HeightField(const Terrain& config, const fs::path& assets) : settings(config) {
    if (config.heightmap.empty())
        return;
    auto path = assetPath(assets, config.heightmap);
    int w, h, n;
    if (!path.empty() && stbi_info(path.c_str(), &w, &h, &n) && w <= 8192 && h <= 8192) {
        using Image = std::unique_ptr<unsigned char, decltype(&stbi_image_free)>;
        Image buffer(stbi_load(path.c_str(), &w, &h, &n, 1), stbi_image_free);
        if (buffer) {
            width = w;
            height = h;
            data.assign(buffer.get(), buffer.get() + size_t(w) * h);
            return;
        }
    }
    warn("Cannot open heightmap " + config.heightmap + " (maximum 8192 x 8192). Using seeded terrain.");
}
float HeightField::sample(float x, float z) const {
    // Limit coordinates before converting to integers in noise() and the heightmap sampler.
    if (!std::isfinite(x) || !std::isfinite(z))
        return 0;
    x = std::clamp(x, -1e7f, 1e7f);
    z = std::clamp(z, -1e7f, 1e7f);
    if (!data.empty()) {
        auto pixel = [&](int i, int j) {
            i = (i % width + width) % width;
            j = (j % height + height) % height;
            return data[size_t(j) * width + i] * (2.f / 255.f) - 1;
        };
        int i = int(std::floor(x)), j = int(std::floor(z));
        return settings.height * std::lerp(std::lerp(pixel(i, j), pixel(i + 1, j), x - i),
                                           std::lerp(pixel(i, j + 1), pixel(i + 1, j + 1), x - i), z - j);
    }
    float f = std::clamp(settings.frequency, 0.00001f, 4.f);
    float total = 0, amplitude = 0.57f;
    for (unsigned octave = 0; octave < 4; ++octave) {
        total += noise(x * f, z * f, unsigned(settings.seed) + octave * 7919u) * amplitude;
        amplitude *= 0.5f;
        f *= 2;
    }
    return settings.height * total;
}
} // namespace vae
