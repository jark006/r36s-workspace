#version 450

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec4 positionYaw;
layout(location = 3) in vec4 scaleEmission;
layout(location = 4) in vec3 color;

layout(push_constant) uniform Frame {
    mat4 viewProjection;
    vec4 cameraAndFog;
    vec4 lampPositionAndRange;
    vec4 lampDirectionAndIntensity;
    vec4 mood;
} frame;

layout(location = 0) out vec3 worldPosition;
layout(location = 1) out flat vec3 worldNormal;
layout(location = 2) out flat vec4 material;
layout(location = 3) out float viewDepth;

void main()
{
    float c = cos(positionYaw.w);
    float s = sin(positionYaw.w);
    mat3 yaw = mat3(c, 0.0, -s, 0.0, 1.0, 0.0, s, 0.0, c);
    worldPosition = yaw * (position * scaleEmission.xyz) + positionYaw.xyz;
    worldNormal = normalize(yaw * (normal / scaleEmission.xyz));
    material = vec4(color, scaleEmission.w);
    gl_Position = frame.viewProjection * vec4(worldPosition, 1.0);
    viewDepth = -gl_Position.w;
}
