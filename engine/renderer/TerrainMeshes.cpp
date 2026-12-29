#include "engine/renderer/TerrainMeshes.hpp"
#include <algorithm>

namespace vaelith::gl {
std::vector<TerrainRenderChunk> TerrainMeshes::update(Id id,const Terrain& settings,const fs::path& root,glm::vec3 eye){
    auto& set=sets[id];
    for(auto& [key,entry]:set.chunks) entry.used=false;
    std::vector<TerrainRenderChunk> meshes;
    for(const auto& chunk:set.stream.update(settings,root,eye)){
        if(!chunk || chunk->vertices.empty() || chunk->indices.empty()) continue;
        auto& entry=set.chunks[chunk->id];
        if(entry.chunk!=chunk){
            MeshData geometry;
            geometry.vertices.reserve(chunk->vertices.size());
            for(auto& v:chunk->vertices){
                Vertex vertex;
                vertex.position=v.position;
                vertex.normal=v.normal;
                vertex.uv=v.uv;
                vertex.blend=v.blend;
                geometry.vertices.push_back(vertex);
            }
            geometry.indices=chunk->indices;
            entry.mesh=std::make_unique<Mesh>(geometry);
            entry.chunk=chunk;
        }
        entry.used=true;
        meshes.push_back({entry.mesh.get(),entry.chunk.get()});
    }
    std::erase_if(set.chunks,[](auto& pair){return !pair.second.used;});
    return meshes;
}
void TerrainMeshes::retire(const Scene& scene){
    std::erase_if(sets,[&](auto& pair){
        const auto* entity=scene.find(pair.first);
        return !entity || !entity->terrain;
    });
}
}
