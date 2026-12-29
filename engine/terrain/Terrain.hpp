#pragma once
#include "engine/core/Core.hpp"
#include "engine/scene/Scene.hpp"
#include <memory>
namespace vaelith {
// Shared height and layer-weight sampling for Bullet, visual meshes and editing.
// Edits are sparse per-chunk patches, so unmodified terrain stays procedural.
class HeightField {
  public:
    HeightField(const Terrain&, const fs::path& assets);
    float sample(float x, float z) const;
    glm::vec2 blend(float x, float z) const; // painted weights for layers 1 and 2

  private:
    Terrain settings;
    int width = 0, height = 0;
    std::vector<unsigned char> data;
    std::map<std::pair<int, int>, const TerrainPatch*> patches;
    const TerrainPatch* patch(int x, int z) const;
    float deltaAt(int x, int z) const;
    float blendAt(int x, int z, int channel) const;
};
struct TerrainVertex {
    glm::vec3 position, normal;
    glm::vec2 uv;
    glm::vec4 blend{0};
};
struct TerrainScatter {
    glm::vec3 position{0};
    float yaw = 0, scale = 1;
};
struct Chunk {
    std::uint64_t id;
    std::vector<TerrainVertex> vertices;
    std::vector<unsigned> indices;
    std::vector<TerrainScatter> scatter;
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

enum class TerrainBrush { Raise, Lower, Flatten, Smooth, PaintBase, PaintLayer1, PaintLayer2 };

// Applies one brush stamp to the affected terrain chunks only. Strength is in
// metres for Raise/Lower and a 0..1 blend factor for the other brushes.
void sculptTerrain(Terrain& terrain, const fs::path& assets, glm::vec3 localCenter, float radius,
                   float strength, TerrainBrush brush);
void clearTerrainEdits(Terrain& terrain);
bool raycastTerrain(const HeightField& field, glm::vec3 origin, glm::vec3 direction, float maxDistance,
                    glm::vec3& hit);
// Heightmaps are grayscale PNG files stored in the project asset directory.
void exportHeightmap(const Terrain& terrain, const fs::path& assets, const fs::path& output,
                     float worldSize = 128, int resolution = 128);
void importHeightmap(Terrain& terrain, const fs::path& assets, const fs::path& source,
                     const std::string& relativeName);
// Deterministic per-chunk prop placement. Density is props per 100 square units.
std::vector<TerrainScatter> scatterChunk(const Terrain& terrain, const HeightField& field, int chunkX,
                                         int chunkZ);
} // namespace vaelith
