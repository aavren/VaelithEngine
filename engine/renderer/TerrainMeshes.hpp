#pragma once
#include "engine/renderer/Mesh.hpp"
#include "engine/terrain/Terrain.hpp"
#include <unordered_map>

namespace vaelith::gl {
struct TerrainRenderChunk {
    const Mesh* mesh;
    const Chunk* chunk;
};
// Each viewport has its own streaming center. Chunk CPU data may be produced
// in the background, but mesh creation and destruction only run during render.
class TerrainMeshes {
public:
    std::vector<TerrainRenderChunk> update(Id id,const Terrain& settings,const fs::path& root,glm::vec3 eye);
    void retire(const Scene& scene);
private:
    struct Entry {
        std::shared_ptr<const Chunk> chunk;
        std::unique_ptr<Mesh> mesh;
        bool used=false;
    };
    struct Set {
        TerrainStream stream;
        std::unordered_map<std::uint64_t,Entry> chunks;
    };
    std::unordered_map<Id,Set> sets;
};
}
