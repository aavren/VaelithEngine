#pragma once
#include "engine/core/Core.hpp"
#include "engine/scene/Scene.hpp"
#include <memory>
namespace vae {
// Shared height sampling for Bullet and visual meshes. Local x/z units.
class HeightField {
  public:
    HeightField(const Terrain&, const fs::path& assets);
    float sample(float x, float z) const;

  private:
    Terrain settings;
    int width = 0, height = 0;
    std::vector<unsigned char> data;
};
struct TerrainVertex {
    glm::vec3 position, normal;
    glm::vec2 uv;
};
struct Chunk {
    std::uint64_t id;
    std::vector<TerrainVertex> vertices;
    std::vector<unsigned> indices;
    glm::vec3 min, max;
};
// One stream per terrain. Local eye coordinates. Retire GPU buffers absent from the returned set.
class TerrainStream {
  public:
    TerrainStream();
    ~TerrainStream();
    std::vector<std::shared_ptr<const Chunk>> update(const Terrain&, const fs::path& assets, glm::vec3 eye);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace vae
