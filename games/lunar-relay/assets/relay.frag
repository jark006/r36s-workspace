#version 450

layout(location = 0) in vec3 worldPosition;
layout(location = 1) flat in vec3 worldNormal;
layout(location = 2) flat in vec4 material;
layout(location = 0) out vec4 fragment;

float crater(vec2 point, vec2 center, float radius)
{
    float distanceFromCenter = length(point - center) / radius;
    float bowl = 1.0 - smoothstep(0.43, 0.94, distanceFromCenter);
    float rim = smoothstep(0.77, 0.96, distanceFromCenter) -
                smoothstep(0.98, 1.25, distanceFromCenter);
    return -0.105 * bowl + 0.08 * rim;
}

void main()
{
    vec3 light = normalize(vec3(-0.48, 0.78, 0.40));
    float sunlight = max(dot(worldNormal, light), 0.0);
    vec3 color = material.rgb;
    if (abs(worldPosition.y) < 0.008 && worldNormal.y > 0.98 && material.a < 0.01) {
        vec2 point = worldPosition.xz;
        float variation = sin(point.x * 0.54 + point.y * 0.24) * 0.024 +
                          cos(point.y * 0.9 - point.x * 0.28) * 0.016;
        variation += crater(point, vec2(-6.7, 3.0), 2.1);
        variation += crater(point, vec2(3.9, 3.0), 2.75);
        variation += crater(point, vec2(0.2, -3.8), 1.75);
        variation += crater(point, vec2(12.2, -0.5), 2.1);
        variation += crater(point, vec2(-12.0, -6.4), 1.8);
        color += variation;
    }
    vec3 lit = color * (vec3(0.51, 0.53, 0.65) + sunlight * vec3(0.59, 0.49, 0.35));
    lit = mix(lit, color, material.a);
    float fog = smoothstep(10.0, 32.0, -worldPosition.z);
    fragment = vec4(mix(lit, vec3(0.077, 0.066, 0.115), fog * 0.87), 1.0);
}
