#version 450

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec4 positionYaw;
layout(location = 3) in vec4 scaleEmission;
layout(location = 4) in vec3 color;

layout(push_constant) uniform Camera {
    mat4 viewProjection;
} camera;

layout(location = 0) out vec3 worldPosition;
layout(location = 1) flat out vec3 worldNormal;
layout(location = 2) flat out vec4 material;

void main()
{
    float c = cos(positionYaw.w);
    float s = sin(positionYaw.w);
    mat3 yaw = mat3(c, 0.0, -s, 0.0, 1.0, 0.0, s, 0.0, c);
    worldPosition = yaw * (position * scaleEmission.xyz) + positionYaw.xyz;
    worldNormal = normalize(yaw * (normal / scaleEmission.xyz));
    material = vec4(color, scaleEmission.w);
    gl_Position = camera.viewProjection * vec4(worldPosition, 1.0);
}
