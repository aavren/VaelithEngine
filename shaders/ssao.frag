#version 460 core

in vec2 uv;
out vec4 color;
layout(binding = 0) uniform sampler2D depthMap;
uniform mat4 inverseProjection;
uniform vec2 texel;
uniform float radius;
uniform float strength;

float linearDepth(vec2 coord) {
    float depth = texture(depthMap, coord).r;
    vec4 view = inverseProjection * vec4(coord * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    return -(view.z / view.w);
}

vec3 viewPosition(vec2 coord, float depth) {
    vec4 view = inverseProjection * vec4(coord * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    return view.xyz / view.w;
}

void main() {
    float rawDepth = texture(depthMap, uv).r;
    if (rawDepth >= 0.99999) {
        color = vec4(1.0);
        return;
    }
    vec3 origin = viewPosition(uv, rawDepth);
    float centerDepth = -origin.z;
    float sampleRadius = max(0.05, radius);
    float screenRadius = clamp(sampleRadius * 18.0 / max(centerDepth, 0.25), 0.004, 0.12);
    float noise = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.2831853;
    float occlusion = 0.0;
    const int samples = 12;
    for (int i = 0; i < samples; ++i) {
        float angle = noise + float(i) * 2.39996323;
        float ring = 0.25 + 0.75 * fract(float(i) * 0.61803399);
        vec2 offset = vec2(cos(angle), sin(angle)) * screenRadius * ring * vec2(1.0, texel.y / max(texel.x, 1e-6));
        vec2 coord = clamp(uv + offset, vec2(0.001), vec2(0.999));
        float depth = texture(depthMap, coord).r;
        if (depth >= 0.99999)
            continue;
        vec3 samplePos = viewPosition(coord, depth);
        float difference = samplePos.z - origin.z;
        if (difference > 0.005 && difference < sampleRadius * 2.0) {
            float falloff = 1.0 - smoothstep(0.0, sampleRadius * 2.0, difference);
            occlusion += falloff;
        }
    }
    float ao = 1.0 - clamp(occlusion / float(samples) * strength * 2.5, 0.0, 0.85);
    color = vec4(ao, ao, ao, 1.0);
}
