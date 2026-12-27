#include "engine/terrain/Terrain.hpp"
#include <chrono>
#include <iostream>
#include <set>
#include <stdexcept>
#include <thread>
using namespace vae;
void check(bool ok, const char* msg) {
    if (!ok)
        throw std::runtime_error(msg);
}
int main() try {
    Terrain config;
    config.chunkSize = 9;
    config.distance = 2;
    glm::vec3 eye(0);
    HeightField first(config, {});
    ++config.seed;
    HeightField second(config, {});
    check(first.sample(-12, 10) != second.sample(-12, 10), "Seed had no effect");
    TerrainStream stream;
    auto gather = [&] {
        auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (std::chrono::steady_clock::now() < until) {
            auto chunks = stream.update(config, {}, eye);
            if (chunks.size() == 25)
                return chunks;
            std::this_thread::yield();
        }
        throw std::runtime_error("Chunk generation timed out");
    };
    auto chunks = gather();
    std::set<std::uint64_t> seen;
    bool coarse = false;
    for (auto& c : chunks) {
        check(seen.insert(c->id).second, "Duplicate chunk ID");
        check(c->indices.size() % 3 == 0, "Invalid triangle count");
        for (size_t i = 0; i < c->indices.size(); i += 3) {
            auto a = c->vertices.at(c->indices.at(i)).position;
            auto b = c->vertices.at(c->indices.at(i + 1)).position;
            auto d = c->vertices.at(c->indices.at(i + 2)).position;
            check(glm::cross(b - a, d - a).y > 0, "Invalid terrain winding");
        }
        std::set<std::pair<int, int>> border;
        for (auto& v : c->vertices) {
            auto p = v.position;
            check(second.sample(p.x, p.z) == p.y && std::abs(glm::length(v.normal) - 1) < 1e-4,
                  "Invalid terrain sample");
            if (p.x == c->min.x || p.x == c->max.x || p.z == c->min.z || p.z == c->max.z)
                border.emplace(int(p.x), int(p.z));
        }
        check(border.size() == 36, "LOD boundary missing samples");
        if (c->indices.size() < 9 * 9 * 6)
            coarse = true;
    }
    check(coarse, "No coarse LOD");
    eye = {120, 0, -332};
    for (auto& c : gather())
        check(!seen.contains(c->id), "Stale chunks after travel");
    for (int i = 0; i < 60; ++i) {
        config.seed++;
        stream.update(config, {}, eye);
    }
    check(gather().size() == 25, "Stream did not recover from rapid edits");
    std::cout << "Terrain generation, stitching, LOD and streaming passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
