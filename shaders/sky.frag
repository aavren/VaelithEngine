#version 460 core

in vec2 uv;
out vec4 color;
uniform vec3 sky;
uniform mat4 inverseViewProjection;
uniform vec3 eye;
uniform bool hasSkybox;
layout(binding = 0) uniform sampler2D skyboxMap;

const float PI = 3.14159265;

void main() {
    if (!hasSkybox) {
        float upper = smoothstep(0.0, 1.0, uv.y);
        color = vec4(mix(sky * vec3(1.38, 1.32, 1.25), sky * vec3(0.64, 0.72, 0.88), upper), 1.0);
        return;
    }
    vec2 ndc = uv * 2.0 - 1.0;
    vec4 nearPoint = inverseViewProjection * vec4(ndc, -1.0, 1.0);
    vec4 farPoint = inverseViewProjection * vec4(ndc, 1.0, 1.0);
    vec3 direction = normalize(farPoint.xyz / farPoint.w - nearPoint.xyz / nearPoint.w);
    vec2 texcoord = vec2(atan(direction.z, direction.x) / (2.0 * PI) + 0.5,
                         0.5 - asin(clamp(direction.y, -1.0, 1.0)) / PI);
    color = vec4(texture(skyboxMap, texcoord).rgb, 1.0);
}
