#version 460 core

in vec2 texcoord;
in vec4 color;
layout(binding = 0) uniform sampler2D diffuseMap;

void main() {
    // A leaf's transparent background must not cast a rectangular shadow.
    if (texture(diffuseMap, texcoord).a * color.a < 0.5)
        discard;
}
