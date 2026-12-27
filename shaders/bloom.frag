#version 460 core

in vec2 uv;
out vec4 color;
layout(binding = 0) uniform sampler2D source;
uniform bool extract;
uniform vec2 direction;

void main() {
    vec2 stepSize = 1.0 / vec2(textureSize(source, 0));
    if (extract) {
        // Four bilinear taps downsample a 4x4 block into one bright-pass pixel.
        vec3 c = texture(source, uv + vec2( 1,  1) * stepSize).rgb
               + texture(source, uv + vec2(-1,  1) * stepSize).rgb
               + texture(source, uv + vec2( 1, -1) * stepSize).rgb
               + texture(source, uv + vec2(-1, -1) * stepSize).rgb;
        c *= 0.25;
        float peak = max(c.r, max(c.g, c.b));
        color = vec4(c * smoothstep(0.85, 1.8, peak), 1.0);
    } else {
        vec2 d = direction * stepSize;
        vec3 sum = texture(source, uv).rgb * 0.227027;
        sum += texture(source, uv + d * 1.384615).rgb * 0.316216;
        sum += texture(source, uv - d * 1.384615).rgb * 0.316216;
        sum += texture(source, uv + d * 3.230769).rgb * 0.070270;
        sum += texture(source, uv - d * 3.230769).rgb * 0.070270;
        color = vec4(sum, 1.0);
    }
}
