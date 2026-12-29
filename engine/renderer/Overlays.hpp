#pragma once
#include "engine/renderer/DrawList.hpp"

namespace vaelith::gl {
class Overlays {
public:
    Overlays();
    void draw(Programs&,const Scene&,const View&,const RenderOptions&,const DrawList&,glm::vec2 viewport,RenderStats&);
private:
    struct LineVertex {glm::vec3 position; glm::vec4 color;};
    struct Marker {glm::vec3 position; unsigned kind; glm::uvec2 id;};
    VertexArray lineArray,markerArray;
    Buffer lineBuffer,markerBuffer;
    std::vector<LineVertex> lines;
    std::vector<Marker> markers;
    void line(glm::vec3 a,glm::vec3 b,glm::vec4 color);
    void box(const glm::mat4& world,glm::vec4 color);
    void circle(const glm::mat4&,glm::vec4 color,int axis,float radius,glm::vec3 offset={});
    void collider(const glm::mat4&,const Collider&);
    void guides(const Entity&,const glm::mat4&,float aspect);
};
}
