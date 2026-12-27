#version 460 core
layout(location=0) in vec2 position;
layout(location=1) in vec2 uv;
layout(location=2) in vec4 color;
uniform vec2 viewport;
out vec2 texcoord;
out vec4 tint;
void main(){
    // The canvas uses pixel coordinates measured downwards from the top left.
    gl_Position=vec4((position/viewport*2.0-1.0)*vec2(1,-1),0,1);
    texcoord=uv;
    tint=color;
}
