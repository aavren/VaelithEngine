#version 460 core

// Per-vertex data and per-copy data share a VAO but advance at different rates.
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 uv;
layout(location = 3) in uvec4 joints;
layout(location = 4) in vec4 weights;
layout(location = 5) in vec4 vertexColor;
layout(location = 13) in vec4 vertexBlend;
layout(location = 6) in mat4 world;
layout(location = 10) in vec4 tint;
layout(location = 11) in vec4 uvRect;
layout(location = 12) in uvec2 entity;

layout(std430, binding = 1) readonly buffer SkinPalette {
    mat4 bones[];
};
uniform int skinBase; // -1 for static meshes
uniform mat4 viewProjection;

out vec3 worldPosition;
out vec3 worldNormal;
out vec2 texcoord;
out vec4 color;
out vec4 layerBlend;
flat out uvec2 objectId;

void main() {
    mat4 model = world;
    if (skinBase >= 0) {
        uvec4 index = joints + uint(skinBase);
        mat4 skin = bones[index.x] * weights.x + bones[index.y] * weights.y
                  + bones[index.z] * weights.z + bones[index.w] * weights.w;
        model = world * skin;
    }
    vec4 p = model * vec4(position, 1.0);
    worldPosition = p.xyz;
    // The inverse transpose keeps normals perpendicular under nonuniform scale.
    worldNormal = transpose(inverse(mat3(model))) * normal;
    // stb's first row is the top of an image. Artist-authored mesh UVs start
    // at the bottom, so flip V here without changing global decoder settings.
    texcoord = uvRect.xy + vec2(uv.x, 1.0 - uv.y) * uvRect.zw;
    color = tint * vertexColor;
    layerBlend = vertexBlend;
    objectId = entity;
    gl_Position = viewProjection * p;
}
