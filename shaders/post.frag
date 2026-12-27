#version 460 core

in vec2 uv;
out vec4 color;
layout(binding = 0) uniform sampler2D scene;
layout(binding = 1) uniform sampler2D glow;
layout(binding = 2) uniform usampler2D ids;
layout(binding = 3) uniform sampler2D occlusion;
uniform float bloom;
uniform float exposure;
uniform float gamma;
uniform float vignette;
uniform float ssaoStrength;
uniform bool ssaoEnabled;
uniform bool toneMapping;
uniform bool fxaa;
uniform uvec2 selected;

float luma(vec3 c) {
    return dot(c, vec3(0.299, 0.587, 0.114));
}

vec3 smoothEdges(vec3 center, vec2 texel) {
    // Estimate the edge direction from the surrounding luminance gradient.
    float nw = luma(texture(scene, uv + vec2(-1,  1) * texel).rgb);
    float ne = luma(texture(scene, uv + vec2( 1,  1) * texel).rgb);
    float sw = luma(texture(scene, uv + vec2(-1, -1) * texel).rgb);
    float se = luma(texture(scene, uv + vec2( 1, -1) * texel).rgb);
    float low = min(luma(center), min(min(nw, ne), min(sw, se)));
    float high = max(luma(center), max(max(nw, ne), max(sw, se)));
    if (high - low < max(0.018, high * 0.105))
        return center;
    vec2 direction = vec2((sw + se) - (nw + ne), (ne + se) - (nw + sw));
    float reduce = max((nw + ne + sw + se) / 32.0, 0.0078125);
    float scale = 1.0 / (min(abs(direction.x), abs(direction.y)) + reduce);
    direction = clamp(direction * scale, vec2(-8.0), vec2(8.0)) * texel;
    vec3 a = (texture(scene, uv - direction / 6.0).rgb + texture(scene, uv + direction / 6.0).rgb) * 0.5;
    vec3 b = a * 0.5 + (texture(scene, uv - direction * 0.5).rgb + texture(scene, uv + direction * 0.5).rgb) * 0.25;
    return (luma(b) < low || luma(b) > high) ? a : b;
}

bool selectedAt(vec2 offset) {
    return all(equal(texture(ids, uv + offset).rg, selected));
}

bool onOutline(vec2 texel) {
    if (all(equal(selected, uvec2(0))) || selectedAt(vec2(0.0)))
        return false;
    vec2 dx = vec2(texel.x * 2.0, 0.0);
    vec2 dy = vec2(0.0, texel.y * 2.0);
    return selectedAt(dx) || selectedAt(-dx) || selectedAt(dy) || selectedAt(-dy)
        || selectedAt(texel) || selectedAt(-texel)
        || selectedAt(texel * vec2(1,-1)) || selectedAt(texel * vec2(-1,1));
}

void main() {
    vec2 texel = 1.0 / vec2(textureSize(scene, 0));
    vec3 c = texture(scene, uv).rgb;
    if (fxaa)
        c = smoothEdges(c, texel);
    if (bloom > 0.0)
        c += texture(glow, uv).rgb * bloom;
    if (ssaoEnabled)
        c *= mix(1.0, texture(occlusion, uv).r, clamp(ssaoStrength, 0.0, 1.0));
    c = max(c * exposure, vec3(0.0));
    if (toneMapping) {
        // A compact filmic curve compresses highlights above display white.
        c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
    }
    vec2 corner = uv * 2.0 - 1.0;
    c *= 1.0 - vignette * smoothstep(0.15, 1.9, dot(corner, corner));
    c = pow(clamp(c, 0.0, 1.0), vec3(1.0 / max(0.1, gamma)));
    if (onOutline(texel))
        c = vec3(0.78, 0.57, 1.0);
    color = vec4(c, 1.0);
}
