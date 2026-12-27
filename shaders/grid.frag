#version 460 core

in vec2 uv;
layout(location = 0) out vec4 color;
uniform mat4 inverseVP;
uniform mat4 viewProjection;
uniform bool xyPlane;
uniform vec3 eye;

vec3 unproject(float z) {
    vec4 p = inverseVP * vec4(uv * 2.0 - 1.0, z, 1.0);
    return p.xyz / p.w;
}

float lines(vec2 p, float scale) {
    vec2 grid = p / scale;
    vec2 pixel = max(fwidth(grid), vec2(0.00001));
    vec2 distanceToLine = abs(fract(grid - 0.5) - 0.5) / pixel;
    float coverage = 1.0 - smoothstep(0.05, 0.95, min(distanceToLine.x, distanceToLine.y));
    return coverage * (1.0 - smoothstep(0.06, 0.25, max(pixel.x, pixel.y)));
}

void main() {
    vec3 nearPoint = unproject(-1.0);
    vec3 ray = unproject(1.0) - nearPoint;
    float toward = xyPlane ? ray.z : ray.y;
    if (abs(toward) < 0.000001)
        discard;
    float t = -(xyPlane ? nearPoint.z : nearPoint.y) / toward;
    if (t <= 0.0 || t >= 1.0)
        discard;
    vec3 point = nearPoint + t * ray;
    vec4 clip = viewProjection * vec4(point, 1.0);
    gl_FragDepth = clip.z / clip.w * 0.5 + 0.5 - 0.000005;
    vec2 p = xyPlane ? point.xy : point.xz;
    float coverage = max(lines(p, 1.0) * 0.20, lines(p, 10.0) * 0.38);
    vec3 tint = vec3(0.62, 0.66, 0.82);
    vec2 axes = 1.0 - smoothstep(vec2(0.2), vec2(1.3), abs(p) / max(fwidth(p), vec2(0.00001)));
    tint = mix(tint, vec3(0.98, 0.08, 0.12), axes.y);
    tint = mix(tint, xyPlane ? vec3(0.10, 0.92, 0.35) : vec3(0.08, 0.30, 1.0), axes.x);
    coverage = max(coverage, max(axes.x, axes.y) * 0.78);
    coverage *= 1.0 - smoothstep(18.0, 100.0, distance(point, eye));
    if (coverage < 0.005)
        discard;
    color = vec4(tint, coverage);
}
