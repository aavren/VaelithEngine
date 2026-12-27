#version 460 core

in vec2 local;
flat in uint icon;
flat in uvec2 id;
layout(location = 0) out vec4 color;
layout(location = 1) out uvec2 picked;

float box(vec2 p, vec2 extent) {
    vec2 q = abs(p) - extent;
    return max(q.x, q.y);
}

float sun(vec2 p) {
    float a = atan(p.y, p.x) * 8.0;
    float rays = max(abs(length(p) - 0.54) - 0.095, (0.65 - cos(a)) * 0.1);
    return min(length(p) - 0.31, rays);
}

float camera(vec2 p) {
    return min(box(p + vec2(0.15, 0.0), vec2(0.37, 0.33)),
               max(abs(p.x - 0.46) - 0.14, abs(p.y) - 0.60 * p.x));
}

float speaker(vec2 p) {
    float cone = min(box(p + vec2(0.43, 0.0), vec2(0.13, 0.19)),
                     max(abs(p.x + 0.15) - 0.19, abs(p.y) - p.x - 0.52));
    float waves = max(0.18 - p.x, min(abs(length(p) - 0.36), abs(length(p) - 0.6)) - 0.045);
    return min(cone, waves);
}

void main() {
    float radius = length(local);
    if (radius > 0.94)
        discard;
    float shape = icon == 0u ? sun(local) : (icon == 1u ? camera(local) : speaker(local));
    vec3 tint = icon == 0u ? vec3(1.5, 0.96, 0.26) : (icon == 1u ? vec3(0.55, 0.81, 1.25) : vec3(0.4, 1.1, 0.77));
    float stroke = max(1.0 - smoothstep(-0.035, 0.035, shape), smoothstep(0.78, 0.88, radius) * 0.45);
    color = vec4(mix(vec3(0.016, 0.013, 0.029), tint, stroke), 0.96);
    picked = id;
}
