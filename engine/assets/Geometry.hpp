#pragma once
#include <glm/glm.hpp>
#include <vector>

namespace vaelith {
struct Vertex {
    glm::vec3 position{0},normal{0,1,0};
    glm::vec2 uv{0};
    glm::uvec4 joints{0};
    glm::vec4 weights{0};
    glm::vec4 color{1};
    glm::vec4 blend{0}; // terrain layer weights (layer 1, layer 2); zero for regular meshes
};
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<unsigned> indices;
};
struct Bounds {
    glm::vec3 min,max;
    glm::vec3 center() const{return (min+max)*0.5f;}
    glm::vec3 radius() const{return (max-min)*0.5f;}
    Bounds transformed(const glm::mat4& model) const;
};
MeshData makeCube();
MeshData makeSphere(unsigned sectors=40,unsigned rings=24);
MeshData makeCylinder(unsigned sectors=40);
MeshData makePlane();
MeshData makeQuad();
}
