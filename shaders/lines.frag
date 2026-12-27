#version 460 core

in vec4 color;
layout(location = 0) out vec4 hdr;

void main() {
    hdr = color;
}
