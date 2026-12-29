#pragma once
#include "engine/assets/Geometry.hpp"
#include "engine/renderer/GlObjects.hpp"
#include "engine/renderer/Renderer.hpp"

namespace vaelith::gl {
// Instance data varies per copy of a mesh. Vertex data is uploaded just once.
struct Instance {
    glm::mat4 world{1};
    glm::vec4 color{1},uvRect{0,0,1,1};
    glm::uvec2 id{0};
};
inline glm::uvec2 splitId(Id id){
    return {static_cast<unsigned>(id),static_cast<unsigned>(id>>32)};
}

class Mesh {
public:
    explicit Mesh(const MeshData& source);
    void draw(GLuint instances,unsigned first,int count,RenderStats& stats) const;
    Bounds bounds{};
    bool transparent=false;
private:
    VertexArray array;
    Buffer vertices,indices;
    GLsizei indexCount=0;
};
}
