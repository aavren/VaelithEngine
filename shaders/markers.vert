#version 460 core

layout(location = 0) in vec3 position;
layout(location = 1) in uint kind;
layout(location = 2) in uvec2 entity;
uniform mat4 viewProjection;
uniform vec2 viewport;
out vec2 local;
flat out uint icon;
flat out uvec2 id;

const vec2 corners[6] = vec2[](
    vec2(-1, -1), vec2(1, -1), vec2(1, 1),
    vec2(-1, -1), vec2(1, 1), vec2(-1, 1)
);

void main() {
    vec4 p = viewProjection * vec4(position, 1.0);
    local = corners[gl_VertexID];
    gl_Position = p + vec4(local * 25.0 / viewport * p.w, 0.0, 0.0);
    icon = kind;
    id = entity;
}
