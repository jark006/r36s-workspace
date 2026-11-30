#version 450

layout(location = 0) out vec3 color;

const vec2 positions[3] = vec2[3](
    vec2(0.0, -0.78), vec2(-0.80, 0.66), vec2(0.80, 0.66)
);
const vec3 colors[3] = vec3[3](
    vec3(1.0, 0.28, 0.10), vec3(0.10, 0.82, 1.0), vec3(0.48, 1.0, 0.24)
);

void main()
{
    gl_Position = vec4(positions[gl_VertexIndex], 0.0, 1.0);
    color = colors[gl_VertexIndex];
}
