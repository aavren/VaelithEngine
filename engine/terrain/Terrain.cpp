#include "engine/terrain/Terrain.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <thread>

namespace vae {
namespace {
struct Key {
    int x, z, step;
    auto operator<=>(const Key&) const = default;
};
std::atomic_uint64_t nextChunkId{1};

std::shared_ptr<Chunk> generate(Key key, int size, const HeightField& field) {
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
        chunk->vertices.push_back({{x, y, z}, normal, {x / 6, z / 6}});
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
    return chunk;
}
} // namespace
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
                auto result = generate(key, settings.chunkSize, *field);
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
        int size = std::clamp(settings.chunkSize, 2, 128), distance = std::clamp(settings.distance, 1, 8);
        auto coord = [size](float a) {
            return std::isfinite(a) ? int(std::floor(std::clamp(a, -1e7f, 1e7f) / size)) : 0;
        };
        int cx = coord(eye.x), cz = coord(eye.z);
        bool changed = !revision || root != assets || config.chunkSize != size ||
                       config.height != settings.height || config.frequency != settings.frequency ||
                       config.heightmap != settings.heightmap || config.seed != settings.seed;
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
} // namespace vae
