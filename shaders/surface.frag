#version 460 core

layout(location = 0) out vec4 hdr;
layout(location = 1) out uvec2 picked;
in vec3 worldPosition;
in vec3 worldNormal;
in vec2 texcoord;
in vec4 color;
in vec4 layerBlend;
flat in uvec2 objectId;

layout(binding = 0) uniform sampler2D diffuseMap;
layout(binding = 1) uniform sampler2D normalMap;
layout(binding = 2) uniform sampler2D specularMap;
layout(binding = 3) uniform sampler2DArrayShadow shadowMap;
layout(binding = 4) uniform sampler2D occlusionMap;
layout(binding = 5) uniform sampler2D emissiveMap;
layout(binding = 6) uniform sampler2D environmentMap;
layout(binding = 7) uniform sampler2D layer1Map;
layout(binding = 8) uniform sampler2D layer2Map;

struct Light {
    vec4 positionType;       // w = 0 directional, 1 point, 2 spot
    vec4 directionCosine;    // w = cos(outer angle)
    vec4 radianceRange;
};
layout(std140, binding = 0) uniform SceneLights {
    Light lights[16];
};
uniform int lightCount;
uniform int shadowLight;
uniform int cascadeCount;
uniform mat4 cascadeVP[4];
uniform vec4 cascadeSplits;
uniform vec3 eye;
uniform vec3 cameraForward;
uniform vec3 ambient;
uniform vec3 skyColor;
uniform vec3 fogColor;
uniform float fogDensity;
uniform float fogStart;
uniform int shading;         // 0 Blinn-Phong, 1 unlit, 2 toon, 3 metallic-roughness
uniform bool hasNormal;
uniform bool hasSpecular;
uniform bool hasOcclusion;
uniform bool hasEmissive;
uniform bool hasEnvironment;
uniform bool hasLayer1;
uniform bool hasLayer2;
uniform vec3 layer1Color;
uniform vec3 layer2Color;
uniform float layerTiling;
uniform bool softParticle;
uniform bool sprite;
uniform vec4 properties;     // shininess, metallic, roughness, emission
uniform vec3 emissiveColor;

const float PI = 3.14159265;

vec3 unit(vec3 v) {
    return v * inversesqrt(max(dot(v, v), 1e-12));
}

vec3 toLinear(vec3 rgb) {
    return mix(rgb / 12.92, pow((rgb + 0.055) / 1.055, vec3(2.4)), greaterThan(rgb, vec3(0.04045)));
}

vec2 directionUV(vec3 direction) {
    direction = unit(direction);
    return vec2(atan(direction.z, direction.x) / (2.0 * PI) + 0.5,
                0.5 - asin(clamp(direction.y, -1.0, 1.0)) / PI);
}

vec3 surfaceNormal() {
    vec3 n = unit(worldNormal) * (gl_FrontFacing ? 1.0 : -1.0);
    if (!hasNormal)
        return n;

    // Solve the local UV-to-world basis from neighboring pixels. This also
    // works for procedural meshes that don't store explicit tangent vectors.
    vec3 dx = dFdx(worldPosition);
    vec3 dy = dFdy(worldPosition);
    vec2 du = dFdx(texcoord * vec2(1.0, -1.0));
    vec2 dv = dFdy(texcoord * vec2(1.0, -1.0));
    float determinant = du.x * dv.y - du.y * dv.x;
    if (abs(determinant) < 1e-12)
        return n;
    vec3 tangent = (dx * dv.y - dy * du.y) / determinant;
    tangent = unit(tangent - n * dot(tangent, n));
    vec3 rawB = (dy * du.x - dx * dv.x) / determinant;
    vec3 bitangent = cross(n, tangent);
    bitangent *= dot(bitangent, rawB) < 0.0 ? -1.0 : 1.0;
    vec3 mapped = texture(normalMap, texcoord).xyz * 2.0 - 1.0;
    return unit(mat3(tangent, bitangent, n) * mapped);
}

float visibility(vec3 n, vec3 l) {
    if (cascadeCount <= 0)
        return 1.0;
    const float depth = dot(worldPosition - eye, cameraForward);
    int layer = 0;
    bool found = false;
    for (int i = 0; i < cascadeCount; ++i) {
        if (depth <= cascadeSplits[i]) {
            layer = i;
            found = true;
            break;
        }
    }
    // Beyond the configured shadow distance the light is unshadowed.
    if (!found)
        return 1.0;
    vec4 projected = cascadeVP[layer] * vec4(worldPosition, 1.0);
    if (projected.w <= 0.0)
        return 1.0;
    vec3 p = projected.xyz / projected.w * 0.5 + 0.5;
    if (any(lessThan(p, vec3(0.0))) || any(greaterThan(p, vec3(1.0))))
        return 1.0;

    // Sample a 3x3 neighbourhood of comparison values (percentage-closer filtering).
    vec2 texel = 1.0 / vec2(textureSize(shadowMap, 0).xy);
    float bias = max(0.000035, 0.32 * texel.x * (1.0 - max(dot(n, l), 0.0)));
    float sum = 0.0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i)
            sum += texture(shadowMap, vec4(p.xy + vec2(i, j) * texel, float(layer), p.z - bias));
    float edge = max(abs(p.x - 0.5), abs(p.y - 0.5));
    return mix(sum / 9.0, 1.0, smoothstep(0.45, 0.5, edge));
}

float smith(float cosine, float k) {
    return cosine / max(cosine * (1.0 - k) + k, 0.0001);
}

vec3 pbr(vec3 albedo, vec3 n, vec3 v, vec3 l, vec3 h, vec3 specular) {
    float rough = clamp(properties.z, 0.06, 1.0);
    float metal = clamp(properties.y, 0.0, 1.0);
    float nv = max(dot(n, v), 0.001);
    float nl = max(dot(n, l), 0.001);
    float nh = max(dot(n, h), 0.0);
    float hv = max(dot(h, v), 0.0);

    // GGX normal distribution, Smith visibility and Schlick Fresnel.
    float a2 = rough * rough * rough * rough;
    float denom = nh * nh * (a2 - 1.0) + 1.0;
    float distribution = a2 / max(PI * denom * denom, 1e-8);
    float k = (rough + 1.0) * (rough + 1.0) / 8.0;
    float geometry = smith(nv, k) * smith(nl, k);
    vec3 f0 = mix(vec3(0.04), albedo, metal);
    vec3 fresnel = f0 + (1.0 - f0) * pow(1.0 - hv, 5.0);
    vec3 spec = distribution * geometry * fresnel / max(4.0 * nv * nl, 0.001);
    vec3 diffuse = (1.0 - fresnel) * (1.0 - metal) * albedo / PI;
    return (diffuse + spec * specular) * nl;
}

vec3 ambientLighting(vec3 albedo, vec3 n, vec3 v) {
    const float ao = hasOcclusion ? texture(occlusionMap, texcoord).r : 1.0;
    vec3 environment = vec3(1.0);
    if (hasEnvironment)
        environment = mix(vec3(1.0), textureLod(environmentMap, directionUV(n), 5.0).rgb, 0.75);
    vec3 result = albedo * ambient * environment * (0.82 + 0.18 * n.y) * ao;
    if (shading == 3) {
        vec3 f0 = mix(vec3(0.04), albedo, clamp(properties.y, 0.0, 1.0));
        float rough = clamp(properties.z, 0.06, 1.0);
        if (hasEnvironment) {
            vec3 reflection = textureLod(environmentMap, directionUV(reflect(-v, n)), mix(6.0, 2.0, rough)).rgb;
            result += reflection * f0 * (1.0 - rough * 0.65) * ao * 0.25;
        }
    }
    return result;
}

vec3 illuminate(vec3 albedo) {
    vec3 n = surfaceNormal();
    vec3 v = unit(eye - worldPosition);
    vec3 spec = hasSpecular ? texture(specularMap, texcoord).rgb : vec3(1.0);
    vec3 result = ambientLighting(albedo, n, v);
    for (int i = 0; i < lightCount; ++i) {
        Light light = lights[i];
        vec3 l = -light.directionCosine.xyz;
        float falloff = 1.0;
        if (light.positionType.w > 0.5) {
            vec3 delta = light.positionType.xyz - worldPosition;
            float distanceToLight = length(delta);
            float ratio = distanceToLight / light.radianceRange.w;
            if (ratio >= 1.0)
                continue;
            l = unit(delta);
            float fade = 1.0 - ratio * ratio;
            falloff = fade * fade / (1.0 + 0.12 * distanceToLight * distanceToLight);
            if (light.positionType.w > 1.5) {
                float edge = light.directionCosine.w;
                float alignment = dot(-l, light.directionCosine.xyz);
                falloff *= smoothstep(edge, mix(edge, 1.0, 0.38), alignment);
            }
        }
        float nl = max(dot(n, l), 0.0);
        if (nl <= 0.0 || falloff < 0.0001)
            continue;
        vec3 h = unit(v + l);
        vec3 response;
        if (shading == 3) {
            response = pbr(albedo, n, v, l, h, spec);
        } else {
            float shine = pow(max(dot(n, h), 0.0), max(properties.x, 1.0));
            if (shading == 2) {
                nl = 0.16 + 0.36 * smoothstep(0.24, 0.27, nl) + 0.48 * smoothstep(0.70, 0.73, nl);
                shine = smoothstep(0.65, 0.72, shine);
            }
            response = albedo * nl + spec * (shine * 0.24 * nl);
        }
        if (i == shadowLight)
            falloff *= visibility(n, l);
        result += response * light.radianceRange.rgb * falloff;
    }
    if (shading == 2)
        result *= 0.22 + 0.78 * smoothstep(0.12, 0.18, max(dot(n, v), 0.0));
    return result;
}

void main() {
    // Sampling LOD 0 for an atlas avoids bleeding across unrelated sprite frames.
    vec4 sampleColor = sprite ? textureLod(diffuseMap, texcoord, 0.0) : texture(diffuseMap, texcoord);
    vec3 surfaceSample = sampleColor.rgb;
    if (hasLayer1 || hasLayer2) {
        vec2 layerUV = texcoord * max(layerTiling, 0.01);
        float w1 = clamp(layerBlend.r, 0.0, 1.0);
        float w2 = clamp(layerBlend.g, 0.0, 1.0 - w1);
        if (hasLayer1)
            surfaceSample = mix(surfaceSample, texture(layer1Map, layerUV).rgb * layer1Color, w1);
        if (hasLayer2)
            surfaceSample = mix(surfaceSample, texture(layer2Map, layerUV).rgb * layer2Color, w2);
    }
    vec3 base = toLinear(surfaceSample) * color.rgb;
    float alpha = color.a * sampleColor.a;
    if (softParticle) {
        float falloff = 1.0 - smoothstep(0.08, 0.5, length(texcoord - 0.5));
        alpha *= falloff * falloff;
    }
    if (alpha < 0.008)
        discard;
    vec3 lit = shading == 1 ? base : illuminate(base);
    vec3 em = hasEmissive ? toLinear(texture(emissiveMap, texcoord).rgb) : base;
    vec3 emit = em * emissiveColor * max(properties.w, 0.0);
    vec3 finalColor = lit + emit;
    if (fogDensity > 0.0) {
        float distanceToEye = length(worldPosition - eye);
        float fog = 1.0 - exp(-fogDensity * max(distanceToEye - fogStart, 0.0));
        finalColor = mix(finalColor, fogColor, clamp(fog, 0.0, 1.0));
    }
    hdr = vec4(finalColor, alpha);
    picked = objectId;
}
