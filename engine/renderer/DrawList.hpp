#pragma once
#include "engine/renderer/Lighting.hpp"
#include "engine/renderer/Resources.hpp"

namespace vaelith::gl {
class Frustum {
public:
    explicit Frustum(const glm::mat4& viewProjection);
    bool visible(const Bounds& bounds) const;
private:
    std::array<glm::vec4,6> planes;
};

struct Surface {
    GLuint diffuse=0,normal=0,specular=0,occlusion=0,emissive=0,layer1=0,layer2=0;
    Shading mode=Shading::Lit;
    float shininess=32,metallic=0,roughness=0.5f,emission=0,layerTiling=1;
    std::array<float,3> emissiveColor{1,1,1},layer1Color{1,1,1},layer2Color{1,1,1};
    int palette=-1;
    bool doubleSided=false,clockwise=false,softParticle=false,sprite=false;
    auto operator<=>(const Surface&) const=default;
    void bind(Program& shader,bool shadow) const;
};
struct Item {
    const Mesh* mesh;
    Surface surface;
    Instance instance;
    float depth=0;
    int layer=0;
};
struct Batch {
    const Mesh* mesh;
    Surface surface;
    unsigned first;
    int count;
};
struct Pass {
    std::vector<Item> items;
    std::vector<Batch> batches;
    void merge(std::vector<Instance>& instances);
};

// Group matching opaque objects into hardware instances. Alpha-blended
// objects retain their back-to-front order, merging adjacent matches only.
class DrawList {
public:
    DrawList(Resources&,TerrainMeshes&,const Lighting&,const View&,const RenderOptions&,RenderStats&);
    void gather(const Scene& scene);
    Pass shadows,opaque,alpha,particles,sprites;
    std::vector<Instance> instances;
    std::vector<glm::mat4> palette;
    std::vector<Bounds> boxes;
private:
    Resources& resources;
    TerrainMeshes& terrain;
    const Lighting& lighting;
    const View& view;
    const RenderOptions& options;
    RenderStats& stats;
    Frustum camera;
    std::vector<Frustum> lightCascades;
    float cullDistance=0;
    float depth(glm::vec3 center) const;
    void surface(Id id,const Mesh&,const glm::mat4&,const Material&,bool shadow,bool twoSided=false,int skin=-1,
                 const Terrain* terrainLayers=nullptr);
    void imported(const Entity&,const glm::mat4&);
    void scatterModel(Id,const std::string&,const glm::mat4&,bool castShadow);
    void sprite(Id id,const glm::mat4&,const Image&,glm::vec4 color,int layer,int frame,int columns,int rows);
    void emitSprites(const Entity&,const glm::mat4&);
    void emitParticles();
};

class DrawBuffers {
public:
    void upload(const DrawList& list);
    void draw(const Pass&,Program&,RenderStats&,bool shadow=false) const;
private:
    Buffer instances,palette;
};
}
