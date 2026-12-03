#version 450

layout(location = 0) in vec3 worldPosition;
layout(location = 1) in flat vec3 worldNormal;
layout(location = 2) in flat vec4 material;
layout(location = 3) in float viewDepth;

layout(push_constant) uniform Frame {
    mat4 viewProjection;
    vec4 cameraAndFog;
    vec4 lampPositionAndRange;
    vec4 lampDirectionAndIntensity;
    vec4 mood;
} frame;

layout(location = 0) out vec4 fragment;

void main()
{
    vec3 normal = normalize(worldNormal);
    float night = frame.mood.x;
    float flare = frame.mood.y;
    vec3 light = normalize(vec3(-0.48, 0.78, 0.40));
    vec3 color = material.rgb;
    float upward = smoothstep(0.85, 0.97, normal.y);
    if (upward > 0.0 && material.a < 0.01) {
        vec2 point = worldPosition.xz;
        float variation = sin(point.x * 0.54 + point.y * 0.24) * 0.022 +
                          cos(point.y * 0.9 - point.x * 0.28) * 0.016 +
                          sin(point.x * 2.1 - point.y * 1.7) * 0.008;
        color += variation * upward;
        color *= 0.86 + 0.14 * smoothstep(-4.0, 5.0, worldPosition.y);
    }
    float sunlight = max(dot(normal, light), 0.0) * frame.mood.z;
    vec3 ambient = mix(vec3(0.50, 0.52, 0.64), vec3(0.055, 0.065, 0.105), night) * frame.mood.w;
    vec3 lit = color * (ambient + sunlight * vec3(0.59, 0.49, 0.35));

    // Headlamp: a soft cone from the rover with quadratic falloff.
    vec3 toLamp = worldPosition - frame.lampPositionAndRange.xyz;
    float lampDistance = length(toLamp);
    float range = frame.lampPositionAndRange.w;
    float cone = smoothstep(0.80, 0.92, dot(toLamp / max(lampDistance, 0.001), frame.lampDirectionAndIntensity.xyz));
    float falloff = range * range / (range * range + lampDistance * lampDistance);
    float lamp = cone * falloff * frame.lampDirectionAndIntensity.w;
    lit += color * lamp * vec3(1.0, 0.93, 0.78) * (0.35 + 0.65 * max(dot(normal, -toLamp / max(lampDistance, 0.001)), 0.0));

    lit += color * flare * 0.55;
    lit = mix(lit, color * (1.0 + 0.7 * material.a), material.a);

    float fog = smoothstep(frame.cameraAndFog.w * 0.45, frame.cameraAndFog.w, viewDepth);
    vec3 dayFog = vec3(0.077, 0.066, 0.115);
    vec3 nightFog = vec3(0.010, 0.012, 0.022);
    vec3 fogColor = mix(mix(dayFog, nightFog, night), vec3(0.95, 0.62, 0.32), flare * 0.85);
    float fogAmount = mix(0.88, 1.0, night);
    fragment = vec4(mix(lit, fogColor, fog * fogAmount), 1.0);
}
