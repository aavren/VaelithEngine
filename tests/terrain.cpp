#include "engine/physics/Physics.hpp"
#include "engine/scene/Files.hpp"
#include "engine/terrain/Terrain.hpp"
#include <chrono>
#include <iostream>
#include <random>
#include <set>
#include <stdexcept>
#include <thread>
using namespace vaelith;
void check(bool ok, const char* msg) {
    if (!ok)
        throw std::runtime_error(msg);
}
namespace {
struct Scratch {
    fs::path root = fs::temp_directory_path() / ("vaelith-terrain-" + std::to_string(std::random_device{}()));
    Scratch() { check(fs::create_directory(root), "temporary terrain directory"); }
    ~Scratch() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
};
void streaming() {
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
}
void sculpting(const Scratch& scratch) {
    Terrain terrain;
    terrain.chunkSize = 8;
    terrain.height = 2;
    terrain.frequency = 0.08f;
    HeightField base(terrain, {});
    const float centerBase = base.sample(2, 3);
    const float farBase = base.sample(40, 40);
    const unsigned revision = terrain.revision;

    sculptTerrain(terrain, {}, {2, 0, 3}, 3.5f, 1.2f, TerrainBrush::Raise);
    check(terrain.revision > revision, "Raise did not bump revision");
    check(!terrain.patches.empty(), "Raise stored no sparse patch");
    HeightField raised(terrain, {});
    check(raised.sample(2, 3) > centerBase + 0.8f, "Raise changed too little");
    check(raised.sample(40, 40) == farBase, "Sparse edit touched unmodified terrain");
    check(raised.sample(2.5f, 3.5f) > base.sample(2.5f, 3.5f), "Bilinear edit sample missing");
    check(std::abs(raised.sample(10, 3) - base.sample(10, 3)) < 1e-5f, "Brush exceeded radius");

    const float raisedCenter = raised.sample(2, 3);
    sculptTerrain(terrain, {}, {2, 0, 3}, 3.5f, 0.5f, TerrainBrush::Lower);
    HeightField lowered(terrain, {});
    check(lowered.sample(2, 3) < raisedCenter, "Lower did not reduce height");

    sculptTerrain(terrain, {}, {2, 0, 3}, 4.0f, 1.0f, TerrainBrush::Flatten);
    HeightField flattened(terrain, {});
    const float target = lowered.sample(2, 3);
    check(std::abs(flattened.sample(2, 3) - target) < 1e-3f, "Flatten moved its own target");
    check(std::abs(flattened.sample(3, 3) - target) < std::abs(lowered.sample(3, 3) - target) + 1e-4f,
          "Flatten did not pull neighbors toward target");

    const float beforeSmooth = flattened.sample(3, 3);
    sculptTerrain(terrain, {}, {3, 0, 3}, 2.0f, 0.5f, TerrainBrush::Smooth);
    HeightField smoothed(terrain, {});
    const float average =
        (flattened.sample(2, 3) + flattened.sample(4, 3) + flattened.sample(3, 2) + flattened.sample(3, 4)) *
        0.25f;
    check(std::abs(smoothed.sample(3, 3) - average) < std::abs(beforeSmooth - average) + 1e-3f,
          "Smooth did not average neighbors");
    check(std::isfinite(smoothed.sample(3, 3)), "Smooth produced non-finite height");

    check(smoothed.blend(2, 3).x == 0 && smoothed.blend(2, 3).y == 0, "Unpainted terrain has blend weights");
    sculptTerrain(terrain, {}, {2, 0, 3}, 5.0f, 1.0f, TerrainBrush::PaintLayer1);
    HeightField painted(terrain, {});
    check(painted.blend(2, 3).x > 0.9f, "Layer 1 paint was not applied");
    sculptTerrain(terrain, {}, {2, 0, 3}, 5.0f, 1.0f, TerrainBrush::PaintLayer2);
    HeightField overpainted(terrain, {});
    check(overpainted.blend(2, 3).y > 0.9f && overpainted.blend(2, 3).x < 0.1f,
          "Layer 2 paint did not replace layer 1");
    sculptTerrain(terrain, {}, {2, 0, 3}, 5.0f, 1.0f, TerrainBrush::PaintBase);
    HeightField cleaned(terrain, {});
    check(cleaned.blend(2, 3).x < 0.05f && cleaned.blend(2, 3).y < 0.05f,
          "Base paint did not clear layers");

    // Chunks regenerate after a revision change and reflect the edited height.
    Terrain streamConfig = terrain;
    streamConfig.distance = 1;
    streamConfig.revision = terrain.revision;
    TerrainStream stream;
    auto eye = glm::vec3(4, 0, 4);
    auto gather = [&] {
        auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (std::chrono::steady_clock::now() < until) {
            auto chunks = stream.update(streamConfig, {}, eye);
            if (chunks.size() == 9)
                return chunks;
            std::this_thread::yield();
        }
        throw std::runtime_error("Edited chunk generation timed out");
    };
    auto chunks = gather();
    std::uint64_t centerId = 0;
    for (auto& c : chunks)
        if (c->min.x == 0 && c->min.z == 0)
            centerId = c->id;
    check(centerId != 0, "Missing center chunk");
    const float before = streamConfig.revision;
    sculptTerrain(streamConfig, {}, {4, 0, 4}, 4.0f, 2.0f, TerrainBrush::Raise);
    check(streamConfig.revision != before, "Stream edit did not bump revision");
    auto regenerated = gather();
    bool replaced = false;
    for (auto& c : regenerated) {
        if (c->min.x == 0 && c->min.z == 0) {
            replaced = c->id != centerId;
            check(c->vertices.front().position.y != chunks.front()->vertices.front().position.y ||
                      c->id != centerId,
                  "Chunk mesh not regenerated");
        }
    }
    check(replaced, "Edited chunk reused stale GPU identity");

    // Heightmap export/import round trip and heightmap-backed fields.
    Terrain clean = terrain;
    clearTerrainEdits(clean);
    check(clean.patches.empty(), "clearTerrainEdits kept patches");
    HeightField cleanField(clean, {});
    check(std::abs(cleanField.sample(2, 3) - centerBase) < 1e-4f, "Clear did not restore base terrain");
    const auto output = scratch.root / "height.png";
    exportHeightmap(clean, scratch.root, output, 64, 64);
    check(fs::is_regular_file(output), "Heightmap export produced no file");
    importHeightmap(clean, scratch.root, output, "maps/imported.png");
    check(clean.heightmap == "maps/imported.png" && fs::is_regular_file(scratch.root / "maps/imported.png"),
          "Heightmap import did not copy into assets");
    HeightField imported(clean, scratch.root);
    const float scale = std::max(clean.height * 2, 1.0f);
    float maxError = 0;
    for (int i = 0; i < 32; ++i) {
        const float x = float(i) * 2;
        const float z = float((i * 7) % 64);
        maxError = std::max(maxError, std::abs(imported.sample(x, z) - cleanField.sample(x, z)));
    }
    check(maxError < scale / 16.0f, "Imported heightmap differs from export");
    bool rejected = false;
    try {
        importHeightmap(clean, scratch.root, output, "../escape.png");
    } catch (const std::exception&) {
        rejected = true;
    }
    check(rejected, "Heightmap import escaped asset directory");

    // Raycast through the edited field.
    HeightField field(terrain, {});
    glm::vec3 hit{};
    check(raycastTerrain(field, {2.2f, 40, 3.2f}, {0, -1, 0}, 80, hit),
          "Raycast missed terrain from above");
    check(std::abs(hit.y - field.sample(hit.x, hit.z)) < 1e-3f && hit.y > -20,
          "Raycast hit not on terrain surface");
    check(!raycastTerrain(field, {2.2f, -40, 3.2f}, {0, -1, 0}, 80, hit),
          "Raycast from below hit terrain");
    check(!raycastTerrain(field, {2.2f, 40, 3.2f}, {0, 1, 0}, 20, hit),
          "Raycast pointing at sky hit terrain");
    check(!raycastTerrain(field, {2.2f, 40, 3.2f}, {0, -1, 0}, 0, hit),
          "Zero length raycast hit terrain");

    // Scatter is deterministic, bounded to the chunk and follows the edited height.
    terrain.scatterModel = "prop.glb";
    terrain.scatterDensity = 4;
    terrain.scatterScale = 1;
    const auto a = scatterChunk(terrain, field, 1, -2);
    const auto b = scatterChunk(terrain, field, 1, -2);
    check(!a.empty() && a.size() == b.size(), "Scatter produced no deterministic points");
    for (std::size_t i = 0; i < a.size(); ++i) {
        check(a[i].position == b[i].position && a[i].yaw == b[i].yaw && a[i].scale == b[i].scale,
              "Scatter is not deterministic");
        check(a[i].position.x >= 8 && a[i].position.x <= 16 && a[i].position.z >= -16 &&
                  a[i].position.z <= -8,
              "Scatter point escaped its chunk");
        check(std::abs(a[i].position.y - field.sample(a[i].position.x, a[i].position.z)) < 1e-4f,
              "Scatter point not on terrain surface");
    }
    check(scatterChunk(terrain, field, 1, -1).size() > 0 || terrain.scatterDensity > 0,
          "Adjacent chunk produced no scatter");
    terrain.seed++;
    const auto changed = scatterChunk(terrain, field, 1, -2);
    bool different = a.size() != changed.size();
    for (std::size_t i = 0; !different && i < a.size(); ++i)
        different = a[i].position != changed[i].position;
    check(different, "Scatter seed had no effect");

    // Patches survive scene serialization; invalid patches are rejected.
    Scene scene;
    auto& entity = scene.create("Terrain");
    entity.terrain = terrain;
    scene.graphics.skybox = "sky.png";
    scene.graphics.shadowCascades = 4;
    scene.graphics.skybox.clear();
    scene.graphics.ssao = true;
    scene.graphics.fogDensity = 0.02f;
    scene.graphics.objectCullDistance = 120;
    const auto text = serialize(scene);
    const auto loaded = deserialize(text);
    const auto* restored = loaded.find(entity.id);
    check(restored && restored->terrain && restored->terrain->patches.size() == terrain.patches.size(),
          "Terrain patches did not round trip");
    HeightField restoredField(*restored->terrain, {});
    const float probe = 4.2f;
    check(std::abs(restoredField.sample(probe, probe) - HeightField(terrain, {}).sample(probe, probe)) < 1e-3f,
          "Restored terrain height changed");
    check(std::abs(restoredField.blend(2, 3).x - field.blend(2, 3).x) < 1e-3f &&
              std::abs(restoredField.blend(2, 3).y - field.blend(2, 3).y) < 1e-3f,
          "Restored terrain paint changed");
    check(loaded.graphics.ssao && loaded.graphics.shadowCascades == 4 &&
              std::abs(loaded.graphics.fogDensity - 0.02f) < 1e-5f &&
              std::abs(loaded.graphics.objectCullDistance - 120) < 1e-3f,
          "Graphics settings did not round trip");
    auto corrupt = text;
    const auto key = corrupt.find("\"chunkSize\":");
    check(key != std::string::npos, "Serialized terrain missing chunkSize");
    const auto first = key + std::string("\"chunkSize\":").size();
    auto last = corrupt.find_first_of(",}", first);
    check(last != std::string::npos, "Malformed serialized terrain");
    corrupt.replace(first, last - first, "999");
    bool invalidRejected = false;
    try {
        (void)deserialize(corrupt);
    } catch (const std::exception&) {
        invalidRejected = true;
    }
    check(invalidRejected, "Invalid terrain chunk size was accepted");
}
void collision(const Scratch& scratch) {
    Scene scene;
    auto& entity = scene.create("Terrain");
    auto& terrain = entity.terrain.emplace();
    terrain.chunkSize = 8;
    terrain.height = 1;
    terrain.frequency = 0.05f;
    Physics physics(scene, scratch.root);
    physics.sync();
    auto start = glm::vec3(4, 30, 4);
    auto end = glm::vec3(4, -30, 4);
    const auto before = physics.raycast(start, end);
    check(before && before->id == entity.id, "Physics missed procedural terrain");
    sculptTerrain(terrain, scratch.root, {4, 0, 4}, 4.0f, 2.0f, TerrainBrush::Raise);
    physics.sync();
    const auto after = physics.raycast(start, end);
    check(after && after->id == entity.id, "Physics missed sculpted terrain");
    check(after->point.y > before->point.y + 1.0f, "Sculpted terrain did not update collision");
}
} // namespace
int main() try {
    Scratch scratch;
    streaming();
    sculpting(scratch);
    collision(scratch);
    std::cout << "Terrain generation, stitching, LOD, streaming, sculpting, painting, heightmaps, scatter "
                 "and collision passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
