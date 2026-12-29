#include "engine/terrain/Terrain.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <limits>
#include <map>
#include <mutex>
#include <set>
#include <stdexcept>
#include <thread>
#include <stb_image.h>
#include <stb_image_write.h>

namespace vaelith {
namespace {
struct Key {
    int x, z, step;
    auto operator<=>(const Key&) const = default;
};
std::atomic_uint64_t nextChunkId{1};

// Integer hashing makes each lattice point reproducible, including negative world coordinates.
float noisePoint(int x, int z, unsigned seed) {
    unsigned hash = unsigned(x) * 0x9e3779b9u ^ unsigned(z) * 0x85ebca6bu ^ seed;
    hash = (hash ^ (hash >> 16)) * 0x7feb352du;
    hash = (hash ^ (hash >> 15)) * 0x846ca68bu;
    hash ^= hash >> 16;
    return float(hash >> 8) * (2.0f / 16777215.0f) - 1;
}
float smoothNoise(float t) {
    return t * t * (3 - 2 * t);
}
float noise(float x, float z, unsigned seed) {
    int ix = int(std::floor(x)), iz = int(std::floor(z));
    float u = smoothNoise(x - ix), v = smoothNoise(z - iz);
    return std::lerp(std::lerp(noisePoint(ix, iz, seed), noisePoint(ix + 1, iz, seed), u),
                     std::lerp(noisePoint(ix, iz + 1, seed), noisePoint(ix + 1, iz + 1, seed), u), v);
}

int floorDiv(int value, int divisor) {
    int quotient = value / divisor;
    if ((value % divisor != 0) && ((value < 0) != (divisor < 0)))
        --quotient;
    return quotient;
}
int chunkSizeOf(const Terrain& terrain) {
    return std::clamp(terrain.chunkSize, 2, 128);
}
std::string patchKey(int x, int z) {
    return std::to_string(x) + "," + std::to_string(z);
}

std::shared_ptr<Chunk> generate(Key key, const Terrain& settings, const HeightField& field) {
    const int size = chunkSizeOf(settings);
    auto chunk = std::make_shared<Chunk>();
    chunk->id = nextChunkId++;
    int x0 = key.x * size, z0 = key.z * size;
    chunk->min = glm::vec3(x0, 1e30f, z0);
    chunk->max = glm::vec3(x0 + size, -1e30f, z0 + size);
    auto vertex = [&](float x, float z) {
        x += x0;
        z += z0;
        float y = field.sample(x, z);
        // Central differences give the same smooth normal on both sides of a chunk edge.
        glm::vec3 normal = glm::normalize(glm::vec3(field.sample(x - 1, z) - field.sample(x + 1, z), 2,
                                                    field.sample(x, z - 1) - field.sample(x, z + 1)));
        const auto layer = field.blend(x, z);
        chunk->vertices.push_back({{x, y, z}, normal, {x / 6, z / 6}, {layer.x, layer.y, 0, 0}});
        chunk->min.y = std::min(chunk->min.y, y);
        chunk->max.y = std::max(chunk->max.y, y);
        return unsigned(chunk->vertices.size() - 1);
    };
    int step = key.step;
    int cells = (size + step - 1) / step;
    int stride = cells + 1;
    chunk->vertices.reserve(stride * stride + size * 8);
    chunk->indices.reserve(cells * cells * 6 + size * 24);
    for (int z = 0; z <= cells; z++)
        for (int x = 0; x <= cells; x++)
            vertex(std::min(x * step, size), std::min(z * step, size));

    for (int j = 0; j < cells; ++j)
        for (int i = 0; i < cells; ++i) {
            unsigned a = j * stride + i, b = a + stride, c = b + 1, d = a + 1;
            if (step == 1 || (i > 0 && j > 0 && i < cells - 1 && j < cells - 1)) {
                chunk->indices.insert(chunk->indices.end(), {a, b, d, d, b, c});
                continue;
            }
            // Keep every outer edge at unit spacing. A triangle fan stitches it to the coarse
            // interior, even when the neighboring chunk has a different level of detail.
            int x = i * step, z = j * step, x1 = std::min(x + step, size), z1 = std::min(z + step, size);
            auto center = vertex((x + x1) * 0.5f, (z + z1) * 0.5f);
            unsigned prev = a;
            auto edge = [&](unsigned next) {
                chunk->indices.insert(chunk->indices.end(), {center, prev, next});
                prev = next;
            };
            if (i == 0)
                for (int k = z + 1; k < z1; ++k)
                    edge(vertex(x, k));
            edge(b);
            if (j == cells - 1)
                for (int k = x + 1; k < x1; ++k)
                    edge(vertex(k, z1));
            edge(c);
            if (i == cells - 1)
                for (int k = z1 - 1; k > z; --k)
                    edge(vertex(x1, k));
            edge(d);
            if (j == 0)
                for (int k = x1 - 1; k > x; --k)
                    edge(vertex(k, z));
            edge(a);
        }
    chunk->scatter = scatterChunk(settings, field, key.x, key.z);
    return chunk;
}

TerrainPatch& editablePatch(Terrain& terrain, int cx, int cz, int size) {
    auto& patch = terrain.patches[patchKey(cx, cz)];
    const size_t points = size_t(size + 1) * size_t(size + 1);
    if (patch.size != size || patch.delta.size() != points || patch.blend.size() != points * 4) {
        patch.x = cx;
        patch.z = cz;
        patch.size = size;
        patch.delta.assign(points, 0);
        patch.blend.assign(points * 4, 0);
    }
    return patch;
}

unsigned hashScatter(unsigned value) {
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    value ^= value >> 16;
    return value;
}
} // namespace

HeightField::HeightField(const Terrain& config, const fs::path& assets) : settings(config) {
    const int size = chunkSizeOf(settings);
    for (const auto& [key, patch] : settings.patches) {
        if (patch.size == size && int64_t(patch.delta.size()) == int64_t(size + 1) * (size + 1) &&
            int64_t(patch.blend.size()) == int64_t(size + 1) * (size + 1) * 4)
            patches[{patch.x, patch.z}] = &patch;
    }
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
const TerrainPatch* HeightField::patch(int x, int z) const {
    auto it = patches.find({x, z});
    return it == patches.end() ? nullptr : it->second;
}
float HeightField::deltaAt(int x, int z) const {
    const int size = chunkSizeOf(settings);
    const int cx = floorDiv(x, size), cz = floorDiv(z, size);
    const auto* p = patch(cx, cz);
    if (!p)
        return 0;
    const int lx = x - cx * size, lz = z - cz * size;
    return p->delta[size_t(lz) * (size + 1) + lx];
}
float HeightField::blendAt(int x, int z, int channel) const {
    const int size = chunkSizeOf(settings);
    const int cx = floorDiv(x, size), cz = floorDiv(z, size);
    const auto* p = patch(cx, cz);
    if (!p)
        return 0;
    const int lx = x - cx * size, lz = z - cz * size;
    return p->blend[(size_t(lz) * (size + 1) + lx) * 4 + channel] / 255.0f;
}
float HeightField::sample(float x, float z) const {
    // Limit coordinates before converting to integers in noise() and the heightmap sampler.
    if (!std::isfinite(x) || !std::isfinite(z))
        return 0;
    x = std::clamp(x, -1e7f, 1e7f);
    z = std::clamp(z, -1e7f, 1e7f);
    float base = 0;
    if (!data.empty()) {
        auto pixel = [&](int i, int j) {
            i = (i % width + width) % width;
            j = (j % height + height) % height;
            return data[size_t(j) * width + i] * (2.f / 255.f) - 1;
        };
        int i = int(std::floor(x)), j = int(std::floor(z));
        base = settings.height * std::lerp(std::lerp(pixel(i, j), pixel(i + 1, j), x - i),
                                           std::lerp(pixel(i, j + 1), pixel(i + 1, j + 1), x - i), z - j);
    } else {
        float f = std::clamp(settings.frequency, 0.00001f, 4.f);
        float total = 0, amplitude = 0.57f;
        for (unsigned octave = 0; octave < 4; ++octave) {
            total += noise(x * f, z * f, unsigned(settings.seed) + octave * 7919u) * amplitude;
            amplitude *= 0.5f;
            f *= 2;
        }
        base = settings.height * total;
    }
    if (patches.empty())
        return base;
    const int ix = int(std::floor(x)), iz = int(std::floor(z));
    const float fx = x - ix, fz = z - iz;
    const float d00 = deltaAt(ix, iz), d10 = deltaAt(ix + 1, iz);
    const float d01 = deltaAt(ix, iz + 1), d11 = deltaAt(ix + 1, iz + 1);
    return base + std::lerp(std::lerp(d00, d10, fx), std::lerp(d01, d11, fx), fz);
}
glm::vec2 HeightField::blend(float x, float z) const {
    if (patches.empty() || !std::isfinite(x) || !std::isfinite(z))
        return {0, 0};
    x = std::clamp(x, -1e7f, 1e7f);
    z = std::clamp(z, -1e7f, 1e7f);
    const int ix = int(std::floor(x)), iz = int(std::floor(z));
    const float fx = x - ix, fz = z - iz;
    glm::vec2 result{0};
    for (int channel = 0; channel < 2; ++channel) {
        const float b00 = blendAt(ix, iz, channel), b10 = blendAt(ix + 1, iz, channel);
        const float b01 = blendAt(ix, iz + 1, channel), b11 = blendAt(ix + 1, iz + 1, channel);
        result[channel] = std::lerp(std::lerp(b00, b10, fx), std::lerp(b01, b11, fx), fz);
    }
    return result;
}

void sculptTerrain(Terrain& terrain, const fs::path& assets, glm::vec3 center, float radius, float strength,
                   TerrainBrush brush) {
    if (!std::isfinite(center.x) || !std::isfinite(center.z) || !std::isfinite(radius) ||
        !std::isfinite(strength) || radius <= 0 || strength <= 0)
        return;
    const int size = chunkSizeOf(terrain);
    if (terrain.patches.size() > 4096)
        return;
    // Snapshot the pre-stamp field so flatten/smooth read consistent neighbors.
    const HeightField field(terrain, assets);
    const float flatTarget = field.sample(center.x, center.z);
    const int minX = int(std::floor(center.x - radius)), maxX = int(std::floor(center.x + radius));
    const int minZ = int(std::floor(center.z - radius)), maxZ = int(std::floor(center.z + radius));
    const int cx0 = floorDiv(minX, size), cx1 = floorDiv(maxX, size);
    const int cz0 = floorDiv(minZ, size), cz1 = floorDiv(maxZ, size);
    bool changed = false;
    for (int cz = cz0; cz <= cz1; ++cz)
        for (int cx = cx0; cx <= cx1; ++cx) {
            TerrainPatch* patch = nullptr;
            auto existing = terrain.patches.find(patchKey(cx, cz));
            if (existing != terrain.patches.end() && existing->second.size == size)
                patch = &existing->second;
            for (int lz = 0; lz <= size; ++lz) {
                const int gz = cz * size + lz;
                if (gz < minZ || gz > maxZ)
                    continue;
                for (int lx = 0; lx <= size; ++lx) {
                    const int gx = cx * size + lx;
                    if (gx < minX || gx > maxX)
                        continue;
                    const float dx = float(gx) - center.x, dz = float(gz) - center.z;
                    const float distance = std::sqrt(dx * dx + dz * dz);
                    if (distance > radius)
                        continue;
                    const float t = 1.0f - distance / radius;
                    const float falloff = t * t * (3 - 2 * t);
                    if (falloff <= 0)
                        continue;
                    if (brush == TerrainBrush::Raise || brush == TerrainBrush::Lower ||
                        brush == TerrainBrush::Flatten || brush == TerrainBrush::Smooth) {
                        float delta = 0;
                        if (brush == TerrainBrush::Raise)
                            delta = strength * falloff;
                        else if (brush == TerrainBrush::Lower)
                            delta = -strength * falloff;
                        else if (brush == TerrainBrush::Flatten) {
                            const float current = field.sample(float(gx), float(gz));
                            delta = (flatTarget - current) * std::clamp(strength * falloff, 0.0f, 1.0f);
                        } else {
                            const float current = field.sample(float(gx), float(gz));
                            const float average =
                                (field.sample(float(gx - 1), float(gz)) + field.sample(float(gx + 1), float(gz)) +
                                 field.sample(float(gx), float(gz - 1)) + field.sample(float(gx), float(gz + 1))) *
                                0.25f;
                            delta = (average - current) * std::clamp(strength * falloff, 0.0f, 1.0f);
                        }
                        if (std::abs(delta) <= 1e-7f)
                            continue;
                        if (!patch)
                            patch = &editablePatch(terrain, cx, cz, size);
                        const size_t index = size_t(lz) * (size + 1) + lx;
                        patch->delta[index] = std::clamp(patch->delta[index] + delta, -100000.0f, 100000.0f);
                        changed = true;
                    } else {
                        if (!patch)
                            patch = &editablePatch(terrain, cx, cz, size);
                        const size_t index = (size_t(lz) * (size + 1) + lx) * 4;
                        float w1 = patch->blend[index] / 255.0f, w2 = patch->blend[index + 1] / 255.0f;
                        const float amount = std::clamp(strength * falloff, 0.0f, 1.0f);
                        if (brush == TerrainBrush::PaintBase) {
                            w1 *= 1 - amount;
                            w2 *= 1 - amount;
                        } else if (brush == TerrainBrush::PaintLayer1) {
                            w1 = std::lerp(w1, 1.0f, amount);
                            w2 = std::min(w2, 1 - w1);
                        } else {
                            w2 = std::lerp(w2, 1.0f, amount);
                            w1 = std::min(w1, 1 - w2);
                        }
                        patch->blend[index] = static_cast<unsigned char>(std::lround(std::clamp(w1, 0.f, 1.f) * 255));
                        patch->blend[index + 1] =
                            static_cast<unsigned char>(std::lround(std::clamp(w2, 0.f, 1.f) * 255));
                        changed = true;
                    }
                }
            }
        }
    if (changed) {
        // Drop chunks that ended up untouched (for example a radius between lattice points).
        std::erase_if(terrain.patches, [](const auto& pair) {
            const auto& patch = pair.second;
            for (float d : patch.delta)
                if (d != 0)
                    return false;
            for (unsigned char b : patch.blend)
                if (b != 0)
                    return false;
            return true;
        });
        ++terrain.revision;
    }
}
void clearTerrainEdits(Terrain& terrain) {
    if (terrain.patches.empty())
        return;
    terrain.patches.clear();
    ++terrain.revision;
}

bool raycastTerrain(const HeightField& field, glm::vec3 origin, glm::vec3 direction, float maxDistance,
                    glm::vec3& hit) {
    if (!std::isfinite(maxDistance) || maxDistance <= 0 || glm::length(direction) < 1e-6f)
        return false;
    direction = glm::normalize(direction);
    const float step = std::clamp(maxDistance / 256.0f, 0.2f, 1.5f);
    float previousT = 0;
    float previous = origin.y - field.sample(origin.x, origin.z);
    if (previous < 0)
        return false;
    for (float t = step; t <= maxDistance + step; t += step) {
        const float clampedT = std::min(t, maxDistance);
        const auto p = origin + direction * clampedT;
        const float difference = p.y - field.sample(p.x, p.z);
        if (difference <= 0) {
            float low = previousT, high = clampedT;
            for (int i = 0; i < 24; ++i) {
                const float mid = (low + high) * 0.5f;
                const auto q = origin + direction * mid;
                if (q.y - field.sample(q.x, q.z) > 0)
                    low = mid;
                else
                    high = mid;
            }
            hit = origin + direction * ((low + high) * 0.5f);
            hit.y = field.sample(hit.x, hit.z);
            return true;
        }
        previousT = clampedT;
        previous = difference;
        if (clampedT >= maxDistance)
            break;
    }
    return false;
}

void exportHeightmap(const Terrain& terrain, const fs::path& assets, const fs::path& output, float worldSize,
                     int resolution) {
    if (!std::isfinite(worldSize) || worldSize <= 0)
        throw std::runtime_error("Heightmap world size must be positive");
    resolution = std::clamp(resolution, 2, 2048);
    const HeightField field(terrain, assets);
    std::vector<unsigned char> pixels(size_t(resolution) * resolution);
    const float scale = terrain.height > 0 ? terrain.height : 0;
    // HeightField samples imported heightmaps with one pixel per world unit
    // (wrapping at the texture edges), so export rows map directly to x/z cells.
    const float cell = worldSize / float(resolution);
    for (int j = 0; j < resolution; ++j)
        for (int i = 0; i < resolution; ++i) {
            const float x = float(i) * cell;
            const float z = float(j) * cell;
            const float y = field.sample(x, z);
            const float normalized = scale > 0 ? std::clamp(y / (2 * scale) + 0.5f, 0.0f, 1.0f) : 0.5f;
            pixels[size_t(j) * resolution + i] = static_cast<unsigned char>(std::lround(normalized * 255));
        }
    if (!stbi_write_png(output.c_str(), resolution, resolution, 1, pixels.data(), resolution))
        throw std::runtime_error("Cannot write heightmap " + output.string());
}
void importHeightmap(Terrain& terrain, const fs::path& assets, const fs::path& source,
                     const std::string& relativeName) {
    const auto target = assetPath(assets, relativeName);
    if (target.empty())
        throw std::runtime_error("Heightmap must be saved inside the project asset directory");
    int w = 0, h = 0, channels = 0;
    if (!stbi_info(source.c_str(), &w, &h, &channels) || w < 1 || h < 1 || w > 8192 || h > 8192)
        throw std::runtime_error("Heightmap must be an image between 1x1 and 8192x8192");
    std::error_code ec;
    fs::create_directories(target.parent_path(), ec);
    if (ec || !fs::copy_file(source, target, fs::copy_options::overwrite_existing, ec) || ec)
        throw std::runtime_error("Cannot copy heightmap into the project assets");
    terrain.heightmap = relativeName;
    ++terrain.revision;
}

std::vector<TerrainScatter> scatterChunk(const Terrain& terrain, const HeightField& field, int chunkX,
                                         int chunkZ) {
    std::vector<TerrainScatter> result;
    if (terrain.scatterModel.empty() || terrain.scatterDensity <= 0 || terrain.scatterScale <= 0)
        return result;
    const int size = chunkSizeOf(terrain);
    const int count = int(std::lround(std::clamp(terrain.scatterDensity, 0.0f, 8.0f) * size * size / 100.0f));
    result.reserve(std::max(0, count));
    for (int i = 0; i < count; ++i) {
        const unsigned base = hashScatter(unsigned(terrain.seed) ^ unsigned(chunkX) * 0x9e3779b9u ^
                                          unsigned(chunkZ) * 0x85ebca6bu ^ unsigned(i) * 0xc2b2ae35u);
        const float u = float(base & 0xFFFF) / 65535.0f;
        const float v = float((base >> 16) & 0xFFFF) / 65535.0f;
        const float x = chunkX * size + u * size;
        const float z = chunkZ * size + v * size;
        // Keep props off very steep slopes so they do not float from the mesh.
        const float dx = field.sample(x + 1, z) - field.sample(x - 1, z);
        const float dz = field.sample(x, z + 1) - field.sample(x, z - 1);
        if (std::sqrt(dx * dx + dz * dz) > 3.0f)
            continue;
        const unsigned extra = hashScatter(base + 17u);
        const float yaw = float(extra & 0xFFFF) / 65535.0f * 6.2831853f;
        const float variation = 0.7f + float((extra >> 16) & 0xFFFF) / 65535.0f * 0.6f;
        result.push_back({{x, field.sample(x, z), z}, yaw, terrain.scatterScale * variation});
    }
    return result;
}

struct TerrainStream::Impl {
    std::mutex mutex;
    std::condition_variable_any work;
    std::deque<Key> pending;
    std::map<Key, std::shared_ptr<const Chunk>> ready;
    std::set<Key> desired;
    std::optional<Key> active;
    Terrain config;
    fs::path root;
    int centerX = 0, centerZ = 0, radius = 0;
    unsigned revision = 0;
    // Declare last so destruction requests stop and joins before freeing shared data.
    std::jthread thread{[this](std::stop_token token) { run(token); }};

    void run(std::stop_token token) {
        std::optional<HeightField> field;
        unsigned loaded = 0;
        while (!token.stop_requested()) {
            std::unique_lock lock(mutex);
            if (!work.wait(lock, token, [this] { return !pending.empty(); }))
                return;
            Key key = pending.front();
            pending.pop_front();
            active = key;
            auto current = revision;
            auto settings = config;
            auto assets = root;
            lock.unlock();
            try {
                if (current != loaded) {
                    field.emplace(settings, assets);
                    loaded = current;
                }
                auto result = generate(key, settings, *field);
                lock.lock();
                if (current == revision && desired.contains(key))
                    ready[key] = std::move(result);
            } catch (const std::exception& e) {
                warn(std::string("Terrain generation failed: ") + e.what());
                if (!lock.owns_lock())
                    lock.lock();
            }
            active.reset();
        }
    }

    void request(const Terrain& settings, const fs::path& assets, glm::vec3 eye) {
        int size = chunkSizeOf(settings), distance = std::clamp(settings.distance, 1, 12);
        auto coord = [size](float a) {
            return std::isfinite(a) ? int(std::floor(std::clamp(a, -1e7f, 1e7f) / size)) : 0;
        };
        int cx = coord(eye.x), cz = coord(eye.z);
        bool changed = !revision || root != assets || config.chunkSize != size ||
                       config.height != settings.height || config.frequency != settings.frequency ||
                       config.heightmap != settings.heightmap || config.seed != settings.seed ||
                       config.revision != settings.revision ||
                       config.scatterModel != settings.scatterModel ||
                       config.scatterDensity != settings.scatterDensity ||
                       config.scatterScale != settings.scatterScale;
        if (!changed && cx == centerX && cz == centerZ && radius == distance)
            return;
        if (changed) {
            ++revision;
            config = settings;
            config.chunkSize = size;
            root = assets;
            ready.clear();
        }
        centerX = cx;
        centerZ = cz;
        radius = distance;
        desired.clear();
        pending.clear();
        // Queue nearer rings first so the first completed meshes are under the camera.
        for (int r = 0; r <= radius; r++)
            for (int z = -r; z <= r; z++)
                for (int x = -r; x <= r; x++) {
                    if (std::max(std::abs(x), std::abs(z)) != r)
                        continue;
                    Key key{cx + x, cz + z, r < 2 ? 1 : r < 4 ? 2 : 4};
                    desired.insert(key);
                    if (!ready.contains(key) && (changed || active != key))
                        pending.push_back(key);
                }
        // Retain a previous LOD while a replacement for the same coordinates is in flight.
        std::erase_if(ready, [&](const auto& pair) {
            const auto& key = pair.first;
            return std::abs(key.x - cx) > radius || std::abs(key.z - cz) > radius;
        });
        work.notify_one();
    }
};
TerrainStream::TerrainStream() : impl(std::make_unique<Impl>()) {}
TerrainStream::~TerrainStream() = default;
std::vector<std::shared_ptr<const Chunk>> TerrainStream::update(const Terrain& config, const fs::path& root,
                                                                glm::vec3 eye) {
    std::lock_guard lock(impl->mutex);
    impl->request(config, root, eye);
    std::vector<std::shared_ptr<const Chunk>> result;
    result.reserve(impl->desired.size());
    for (const auto& key : impl->desired) {
        auto it = impl->ready.find(key);
        if (it != impl->ready.end()) {
            for (int step : {1, 2, 4})
                if (step != key.step)
                    impl->ready.erase({key.x, key.z, step});
        } else {
            it = impl->ready.lower_bound({key.x, key.z, 0});
            if (it == impl->ready.end() || it->first.x != key.x || it->first.z != key.z)
                continue;
        }
        result.push_back(it->second);
    }
    return result;
}
} // namespace vaelith
