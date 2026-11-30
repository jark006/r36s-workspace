#include "diagnostic.hpp"
#include "r36s_runtime.hpp"
#define SDL_USE_BUILTIN_OPENGL_DEFINITIONS 1
#include <algorithm>
#include <SDL_opengles2.h>

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

constexpr int SCREEN_WIDTH = 640;
constexpr int SCREEN_HEIGHT = 480;
constexpr int MAX_AXES = 8;
constexpr int MAX_BUTTONS = 32;
constexpr int CUBE_VERTICES = 36;

struct Vec3 {
    float x;
    float y;
    float z;
};

struct Mat4 {
    float m[16];
};

struct Vertex {
    float position[3];
    float color[3];
};

struct Input {
    r36s::SdlPtr<SDL_Joystick, SDL_JoystickClose> joystick;
    SDL_JoystickID instance_id;
    std::array<Sint16, MAX_AXES> axes{};
    std::array<bool, MAX_BUTTONS> buttons{};
    bool move_keys[4];
    bool view_keys[4];
};

struct Scene {
    Vec3 player;
    float heading;
    float view_yaw;
    float view_pitch;
    float elapsed;
};

struct GlApi {
    PFNGLATTACHSHADERPROC AttachShader;
    PFNGLBINDBUFFERPROC BindBuffer;
    PFNGLBUFFERDATAPROC BufferData;
    PFNGLCLEARPROC Clear;
    PFNGLCLEARCOLORPROC ClearColor;
    PFNGLCOMPILESHADERPROC CompileShader;
    PFNGLCREATEPROGRAMPROC CreateProgram;
    PFNGLCREATESHADERPROC CreateShader;
    PFNGLDELETEBUFFERSPROC DeleteBuffers;
    PFNGLDELETEPROGRAMPROC DeleteProgram;
    PFNGLDELETESHADERPROC DeleteShader;
    PFNGLDISABLEPROC Disable;
    PFNGLDRAWARRAYSPROC DrawArrays;
    PFNGLENABLEPROC Enable;
    PFNGLENABLEVERTEXATTRIBARRAYPROC EnableVertexAttribArray;
    PFNGLGENBUFFERSPROC GenBuffers;
    PFNGLGETATTRIBLOCATIONPROC GetAttribLocation;
    PFNGLGETPROGRAMINFOLOGPROC GetProgramInfoLog;
    PFNGLGETPROGRAMIVPROC GetProgramiv;
    PFNGLGETSHADERINFOLOGPROC GetShaderInfoLog;
    PFNGLGETSHADERIVPROC GetShaderiv;
    PFNGLGETSTRINGPROC GetString;
    PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation;
    PFNGLLINKPROGRAMPROC LinkProgram;
    PFNGLSHADERSOURCEPROC ShaderSource;
    PFNGLUNIFORMMATRIX4FVPROC UniformMatrix4fv;
    PFNGLUSEPROGRAMPROC UseProgram;
    PFNGLVERTEXATTRIBPOINTERPROC VertexAttribPointer;
    PFNGLVIEWPORTPROC Viewport;
};

struct Renderer {
    GlApi gl;
    GLuint program;
    GLuint cube_vbo;
    GLuint ground_vbo;
    GLsizei ground_vertex_count;
    GLint position_attribute;
    GLint color_attribute;
    GLint mvp_uniform;
    ~Renderer();
};

constexpr float PI = 3.14159265358979323846f;
constexpr float FIELD_HALF_WIDTH = 10.0f;
constexpr float FIELD_MIN_Z = -8.0f;
constexpr float FIELD_MAX_Z = 26.0f;

static const char *VERTEX_SHADER_SOURCE =
    "attribute vec3 a_position;\n"
    "attribute vec3 a_color;\n"
    "uniform mat4 u_mvp;\n"
    "varying vec3 v_color;\n"
    "void main() {\n"
    "  gl_Position = u_mvp * vec4(a_position, 1.0);\n"
    "  v_color = a_color;\n"
    "}\n";

static const char *FRAGMENT_SHADER_SOURCE =
    "precision mediump float;\n"
    "varying vec3 v_color;\n"
    "void main() {\n"
    "  gl_FragColor = vec4(v_color, 1.0);\n"
    "}\n";

static Vec3 vec3(float x, float y, float z)
{
    Vec3 value = {x, y, z};
    return value;
}

static Vec3 vec_sub(Vec3 a, Vec3 b)
{
    return vec3(a.x - b.x, a.y - b.y, a.z - b.z);
}

static Vec3 vec_cross(Vec3 a, Vec3 b)
{
    return vec3(a.y * b.z - a.z * b.y,
                a.z * b.x - a.x * b.z,
                a.x * b.y - a.y * b.x);
}

static float vec_dot(Vec3 a, Vec3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static Vec3 vec_normalize(Vec3 value)
{
    const float length = std::sqrt(vec_dot(value, value));
    if (length < 0.0001f) {
        return vec3(0.0f, 0.0f, 0.0f);
    }
    return vec3(value.x / length, value.y / length, value.z / length);
}

static Mat4 mat_identity()
{
    Mat4 result = {{
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    }};
    return result;
}

static Mat4 mat_multiply(Mat4 left, Mat4 right)
{
    Mat4 result = {{0.0f}};
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            for (int index = 0; index < 4; ++index) {
                result.m[column * 4 + row] +=
                    left.m[index * 4 + row] * right.m[column * 4 + index];
            }
        }
    }
    return result;
}

static Mat4 mat_translate(float x, float y, float z)
{
    Mat4 result = mat_identity();
    result.m[12] = x;
    result.m[13] = y;
    result.m[14] = z;
    return result;
}

static Mat4 mat_scale(float x, float y, float z)
{
    Mat4 result = mat_identity();
    result.m[0] = x;
    result.m[5] = y;
    result.m[10] = z;
    return result;
}

static Mat4 mat_rotate_y(float angle)
{
    Mat4 result = mat_identity();
    const float cosine = std::cos(angle);
    const float sine = std::sin(angle);
    result.m[0] = cosine;
    result.m[2] = -sine;
    result.m[8] = sine;
    result.m[10] = cosine;
    return result;
}

static Mat4 mat_perspective(float vertical_fov, float aspect,
                            float near_plane, float far_plane)
{
    Mat4 result = {{0.0f}};
    const float focal = 1.0f / std::tan(vertical_fov * 0.5f);
    result.m[0] = focal / aspect;
    result.m[5] = focal;
    result.m[10] = (far_plane + near_plane) / (near_plane - far_plane);
    result.m[11] = -1.0f;
    result.m[14] = (2.0f * far_plane * near_plane) / (near_plane - far_plane);
    return result;
}

static Mat4 mat_look_at(Vec3 eye, Vec3 center, Vec3 world_up)
{
    const Vec3 forward = vec_normalize(vec_sub(center, eye));
    const Vec3 side = vec_normalize(vec_cross(forward, world_up));
    const Vec3 up = vec_cross(side, forward);
    Mat4 result = mat_identity();
    result.m[0] = side.x;
    result.m[4] = side.y;
    result.m[8] = side.z;
    result.m[1] = up.x;
    result.m[5] = up.y;
    result.m[9] = up.z;
    result.m[2] = -forward.x;
    result.m[6] = -forward.y;
    result.m[10] = -forward.z;
    result.m[12] = -vec_dot(side, eye);
    result.m[13] = -vec_dot(up, eye);
    result.m[14] = vec_dot(forward, eye);
    return result;
}

static Vec3 camera_position(const Scene *scene)
{
    const float horizontal = 8.5f * std::cos(scene->view_pitch);
    return vec3(scene->player.x - std::sin(scene->view_yaw) * horizontal,
                4.8f + std::sin(scene->view_pitch) * 5.0f,
                scene->player.z - std::cos(scene->view_yaw) * horizontal);
}

static Mat4 view_projection(const Scene *scene, int width, int height)
{
    const Vec3 eye = camera_position(scene);
    const Vec3 target = vec3(scene->player.x + std::sin(scene->view_yaw) * 2.2f,
                             0.8f,
                             scene->player.z + std::cos(scene->view_yaw) * 2.2f);
    const Mat4 view = mat_look_at(eye, target, vec3(0.0f, 1.0f, 0.0f));
    const Mat4 projection = mat_perspective(58.0f * PI / 180.0f,
                                             static_cast<float>(width) / static_cast<float>(height),
                                             0.15f, 90.0f);
    return mat_multiply(projection, view);
}

static bool load_gl(GlApi *gl)
{
#define LOAD_GL(member) \
    gl->member = reinterpret_cast<decltype(gl->member)>(SDL_GL_GetProcAddress("gl" #member)); \
    if (gl->member == nullptr) { \
        fprintf(stderr, "missing GLES function: gl%s\n", #member); \
        return false; \
    }
    LOAD_GL(AttachShader)
    LOAD_GL(BindBuffer)
    LOAD_GL(BufferData)
    LOAD_GL(Clear)
    LOAD_GL(ClearColor)
    LOAD_GL(CompileShader)
    LOAD_GL(CreateProgram)
    LOAD_GL(CreateShader)
    LOAD_GL(DeleteBuffers)
    LOAD_GL(DeleteProgram)
    LOAD_GL(DeleteShader)
    LOAD_GL(Disable)
    LOAD_GL(DrawArrays)
    LOAD_GL(Enable)
    LOAD_GL(EnableVertexAttribArray)
    LOAD_GL(GenBuffers)
    LOAD_GL(GetAttribLocation)
    LOAD_GL(GetProgramInfoLog)
    LOAD_GL(GetProgramiv)
    LOAD_GL(GetShaderInfoLog)
    LOAD_GL(GetShaderiv)
    LOAD_GL(GetString)
    LOAD_GL(GetUniformLocation)
    LOAD_GL(LinkProgram)
    LOAD_GL(ShaderSource)
    LOAD_GL(UniformMatrix4fv)
    LOAD_GL(UseProgram)
    LOAD_GL(VertexAttribPointer)
    LOAD_GL(Viewport)
#undef LOAD_GL
    return true;
}

static GLuint compile_shader(const GlApi *gl, GLenum type, const char *source)
{
    const GLuint shader = gl->CreateShader(type);
    gl->ShaderSource(shader, 1, &source, nullptr);
    gl->CompileShader(shader);
    GLint compiled = GL_FALSE;
    gl->GetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled == GL_TRUE) {
        return shader;
    }
    char log[1024] {};
    gl->GetShaderInfoLog(shader, (GLsizei)sizeof(log), nullptr, log);
    fprintf(stderr, "shader compilation failed: %s\n", log);
    gl->DeleteShader(shader);
    return 0;
}

static GLuint create_program(const GlApi *gl)
{
    const GLuint vertex = compile_shader(gl, GL_VERTEX_SHADER, VERTEX_SHADER_SOURCE);
    const GLuint fragment = compile_shader(gl, GL_FRAGMENT_SHADER, FRAGMENT_SHADER_SOURCE);
    if (vertex == 0 || fragment == 0) {
        if (vertex != 0) gl->DeleteShader(vertex);
        if (fragment != 0) gl->DeleteShader(fragment);
        return 0;
    }
    const GLuint program = gl->CreateProgram();
    gl->AttachShader(program, vertex);
    gl->AttachShader(program, fragment);
    gl->LinkProgram(program);
    gl->DeleteShader(vertex);
    gl->DeleteShader(fragment);
    GLint linked = GL_FALSE;
    gl->GetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked == GL_TRUE) {
        return program;
    }
    char log[1024] {};
    gl->GetProgramInfoLog(program, (GLsizei)sizeof(log), nullptr, log);
    fprintf(stderr, "program link failed: %s\n", log);
    gl->DeleteProgram(program);
    return 0;
}

static void set_vertex(Vertex *vertex, float x, float y, float z,
                       float r, float g, float b)
{
    vertex->position[0] = x;
    vertex->position[1] = y;
    vertex->position[2] = z;
    vertex->color[0] = r;
    vertex->color[1] = g;
    vertex->color[2] = b;
}

static void add_face(Vertex *vertices, int *count, const Vec3 corners[4],
                     float r, float g, float b)
{
    static const int order[6] = {0, 1, 2, 0, 2, 3};
    for (int index = 0; index < 6; ++index) {
        const Vec3 point = corners[order[index]];
        set_vertex(&vertices[*count], point.x, point.y, point.z, r, g, b);
        ++*count;
    }
}

static void build_cube(Vertex vertices[CUBE_VERTICES])
{
    const Vec3 p[8] = {
        {-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f},
        {0.5f, 0.5f, -0.5f}, {-0.5f, 0.5f, -0.5f},
        {-0.5f, -0.5f, 0.5f}, {0.5f, -0.5f, 0.5f},
        {0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f}
    };
    int count = 0;
    Vec3 face[4];
#define FACE(a, b, c, d, r, g, bl) do {                                          \
    face[0] = p[a]; face[1] = p[b]; face[2] = p[c]; face[3] = p[d];              \
    add_face(vertices, &count, face, r, g, bl);                                  \
} while (0)
    FACE(4, 5, 6, 7, 0.95f, 0.45f, 0.18f);
    FACE(1, 0, 3, 2, 0.58f, 0.22f, 0.12f);
    FACE(0, 4, 7, 3, 0.36f, 0.56f, 0.74f);
    FACE(5, 1, 2, 6, 0.26f, 0.72f, 0.65f);
    FACE(3, 7, 6, 2, 1.00f, 0.72f, 0.23f);
    FACE(0, 1, 5, 4, 0.20f, 0.33f, 0.43f);
#undef FACE
}

static int add_quad(Vertex *vertices, int count, Vec3 a, Vec3 b, Vec3 c, Vec3 d,
                    float r, float g, float blue)
{
    const Vec3 corners[4] = {a, b, c, d};
    add_face(vertices, &count, corners, r, g, blue);
    return count;
}

static int build_ground(Vertex *vertices, int capacity)
{
    int count = 0;
    count = add_quad(vertices, count,
                     vec3(-FIELD_HALF_WIDTH, -0.03f, FIELD_MIN_Z),
                     vec3(FIELD_HALF_WIDTH, -0.03f, FIELD_MIN_Z),
                     vec3(FIELD_HALF_WIDTH, -0.03f, FIELD_MAX_Z),
                     vec3(-FIELD_HALF_WIDTH, -0.03f, FIELD_MAX_Z),
                     0.08f, 0.16f, 0.20f);
    const float line_width = 0.045f;
    for (int x = -10; x <= 10 && count + 6 <= capacity; x += 2) {
        const float tone = x % 10 == 0 ? 0.48f : 0.28f;
        count = add_quad(vertices, count,
                         vec3(static_cast<float>(x) - line_width, 0.0f, FIELD_MIN_Z),
                         vec3(static_cast<float>(x) + line_width, 0.0f, FIELD_MIN_Z),
                         vec3(static_cast<float>(x) + line_width, 0.0f, FIELD_MAX_Z),
                         vec3(static_cast<float>(x) - line_width, 0.0f, FIELD_MAX_Z),
                         0.12f, tone, tone * 0.92f);
    }
    for (int z = -8; z <= 26 && count + 6 <= capacity; z += 2) {
        const float tone = z % 10 == 0 ? 0.48f : 0.28f;
        count = add_quad(vertices, count,
                         vec3(-FIELD_HALF_WIDTH, 0.0f, static_cast<float>(z) - line_width),
                         vec3(FIELD_HALF_WIDTH, 0.0f, static_cast<float>(z) - line_width),
                         vec3(FIELD_HALF_WIDTH, 0.0f, static_cast<float>(z) + line_width),
                         vec3(-FIELD_HALF_WIDTH, 0.0f, static_cast<float>(z) + line_width),
                         0.12f, tone, tone * 0.92f);
    }
    return count;
}

static bool renderer_init(Renderer *renderer)
{
    if (!load_gl(&renderer->gl)) {
        return false;
    }
    printf("GL_VENDOR: %s\n", renderer->gl.GetString(GL_VENDOR));
    printf("GL_RENDERER: %s\n", renderer->gl.GetString(GL_RENDERER));
    printf("GL_VERSION: %s\n", renderer->gl.GetString(GL_VERSION));
    renderer->program = create_program(&renderer->gl);
    if (renderer->program == 0) {
        return false;
    }
    renderer->position_attribute =
        renderer->gl.GetAttribLocation(renderer->program, "a_position");
    renderer->color_attribute =
        renderer->gl.GetAttribLocation(renderer->program, "a_color");
    renderer->mvp_uniform =
        renderer->gl.GetUniformLocation(renderer->program, "u_mvp");
    if (renderer->position_attribute < 0 || renderer->color_attribute < 0 ||
        renderer->mvp_uniform < 0) {
        fprintf(stderr, "required shader attribute or uniform was optimized out\n");
        return false;
    }

    Vertex cube[CUBE_VERTICES];
    Vertex ground[192];
    build_cube(cube);
    const int ground_count = build_ground(ground, (int)(sizeof(ground) / sizeof(ground[0])));
    renderer->ground_vertex_count = static_cast<GLsizei>(ground_count);
    renderer->gl.GenBuffers(1, &renderer->cube_vbo);
    renderer->gl.BindBuffer(GL_ARRAY_BUFFER, renderer->cube_vbo);
    renderer->gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(cube), cube, GL_STATIC_DRAW);
    renderer->gl.GenBuffers(1, &renderer->ground_vbo);
    renderer->gl.BindBuffer(GL_ARRAY_BUFFER, renderer->ground_vbo);
    renderer->gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sizeof(Vertex) * static_cast<size_t>(ground_count)),
                            ground, GL_STATIC_DRAW);

    renderer->gl.Enable(GL_DEPTH_TEST);
    renderer->gl.Enable(GL_CULL_FACE);
    renderer->gl.ClearColor(0.035f, 0.075f, 0.12f, 1.0f);
    renderer->gl.UseProgram(renderer->program);
    return true;
}

Renderer::~Renderer()
{
    if (cube_vbo != 0) gl.DeleteBuffers(1, &cube_vbo);
    if (ground_vbo != 0) gl.DeleteBuffers(1, &ground_vbo);
    if (program != 0) gl.DeleteProgram(program);
}

static void bind_vertex_buffer(Renderer *renderer, GLuint buffer)
{
    renderer->gl.BindBuffer(GL_ARRAY_BUFFER, buffer);
    renderer->gl.EnableVertexAttribArray(static_cast<GLuint>(renderer->position_attribute));
    renderer->gl.VertexAttribPointer(static_cast<GLuint>(renderer->position_attribute), 3, GL_FLOAT,
                                     GL_FALSE, (GLsizei)sizeof(Vertex),
                                     reinterpret_cast<const void *>(offsetof(Vertex, position)));
    renderer->gl.EnableVertexAttribArray(static_cast<GLuint>(renderer->color_attribute));
    renderer->gl.VertexAttribPointer(static_cast<GLuint>(renderer->color_attribute), 3, GL_FLOAT,
                                     GL_FALSE, (GLsizei)sizeof(Vertex),
                                     reinterpret_cast<const void *>(offsetof(Vertex, color)));
}

static void draw_cube(Renderer *renderer, Mat4 view_projection_matrix,
                      Vec3 position, Vec3 size, float rotation)
{
    const Mat4 translation = mat_translate(position.x, position.y, position.z);
    const Mat4 model = mat_multiply(translation,
                                    mat_multiply(mat_rotate_y(rotation),
                                                 mat_scale(size.x, size.y, size.z)));
    const Mat4 mvp = mat_multiply(view_projection_matrix, model);
    renderer->gl.UniformMatrix4fv(renderer->mvp_uniform, 1, GL_FALSE, mvp.m);
    renderer->gl.DrawArrays(GL_TRIANGLES, 0, CUBE_VERTICES);
}

static void renderer_draw(Renderer *renderer, const Scene *scene, int width, int height)
{
    const Mat4 vp = view_projection(scene, width, height);
    renderer->gl.Viewport(0, 0, width, height);
    renderer->gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    renderer->gl.UseProgram(renderer->program);

    bind_vertex_buffer(renderer, renderer->ground_vbo);
    renderer->gl.UniformMatrix4fv(renderer->mvp_uniform, 1, GL_FALSE, vp.m);
    renderer->gl.Disable(GL_CULL_FACE);
    renderer->gl.DrawArrays(GL_TRIANGLES, 0, renderer->ground_vertex_count);
    renderer->gl.Enable(GL_CULL_FACE);

    bind_vertex_buffer(renderer, renderer->cube_vbo);
    draw_cube(renderer, vp, vec3(-5.8f, 1.0f, 5.0f), vec3(2.0f, 2.0f, 2.0f), 0.2f);
    draw_cube(renderer, vp, vec3(5.6f, 1.8f, 8.5f), vec3(2.3f, 3.6f, 2.3f), -0.35f);
    draw_cube(renderer, vp, vec3(-3.0f, 0.65f, 15.0f), vec3(4.4f, 1.3f, 1.8f), 0.0f);
    draw_cube(renderer, vp, vec3(4.3f, 0.8f, 20.5f), vec3(2.0f, 1.6f, 4.0f), 0.6f);
    draw_cube(renderer, vp, vec3(-8.9f, 1.0f, 9.0f), vec3(0.5f, 2.0f, 34.0f), 0.0f);
    draw_cube(renderer, vp, vec3(8.9f, 1.0f, 9.0f), vec3(0.5f, 2.0f, 34.0f), 0.0f);
    draw_cube(renderer, vp, vec3(0.0f, 1.0f, 25.0f), vec3(18.0f, 2.0f, 0.5f), 0.0f);

    draw_cube(renderer, vp, vec3(scene->player.x, 0.7f, scene->player.z),
              vec3(1.2f, 1.4f, 1.2f), scene->heading);
    draw_cube(renderer, vp,
              vec3(scene->player.x + std::sin(scene->heading) * 0.58f,
                   1.15f,
                   scene->player.z + std::cos(scene->heading) * 0.58f),
              vec3(0.42f, 0.32f, 0.54f), scene->heading);
}

static void close_joystick(Input *input)
{
    if (input->joystick != nullptr) {
        input->joystick.reset();
    }
    input->instance_id = -1;
    input->axes.fill(0);
    input->buttons.fill(0);
}

static void open_first_joystick(Input *input)
{
    close_joystick(input);
    if (SDL_NumJoysticks() > 0) {
        input->joystick.reset(SDL_JoystickOpen(0));
        if (input->joystick != nullptr) {
            input->instance_id = SDL_JoystickInstanceID(input->joystick.get());
        }
    }
}

static void reset_scene(Scene *scene)
{
    scene->player = vec3(0.0f, 0.0f, 0.0f);
    scene->heading = 0.0f;
    scene->view_yaw = 0.0f;
    scene->view_pitch = 0.0f;
    scene->elapsed = 0.0f;
}

static int move_key_direction(SDL_Keycode key)
{
    switch (key) {
    case SDLK_a: case SDLK_LEFT: return 0;
    case SDLK_d: case SDLK_RIGHT: return 1;
    case SDLK_w: case SDLK_UP: return 2;
    case SDLK_s: case SDLK_DOWN: return 3;
    default: return -1;
    }
}

static int view_key_direction(SDL_Keycode key)
{
    switch (key) {
    case SDLK_j: return 0;
    case SDLK_l: return 1;
    case SDLK_i: return 2;
    case SDLK_k: return 3;
    default: return -1;
    }
}

static void handle_event(Input *input, Scene *scene, const SDL_Event *event,
                         bool *running)
{
    switch (event->type) {
    case SDL_QUIT:
        *running = false;
        break;
    case SDL_JOYDEVICEADDED:
        if (input->joystick == nullptr) open_first_joystick(input);
        break;
    case SDL_JOYDEVICEREMOVED:
        if (event->jdevice.which == input->instance_id) open_first_joystick(input);
        break;
    case SDL_JOYAXISMOTION:
        if (event->jaxis.axis < MAX_AXES) input->axes[event->jaxis.axis] = event->jaxis.value;
        break;
    case SDL_JOYBUTTONDOWN:
    case SDL_JOYBUTTONUP: {
        const int button = event->jbutton.button;
        const bool pressed = event->type == SDL_JOYBUTTONDOWN;
        if (button >= 0 && button < MAX_BUTTONS) input->buttons[button] = pressed;
        if (pressed && button == 1) reset_scene(scene);
        if (input->buttons[13] && (input->buttons[12] || input->buttons[16])) *running = false;
        break;
    }
    case SDL_KEYDOWN:
    case SDL_KEYUP: {
        const bool pressed = event->type == SDL_KEYDOWN;
        const SDL_Keycode key = event->key.keysym.sym;
        const int move = move_key_direction(key);
        const int view = view_key_direction(key);
        if (move >= 0) input->move_keys[move] = pressed;
        if (view >= 0) input->view_keys[view] = pressed;
        if (pressed && key == SDLK_ESCAPE) *running = false;
        if (pressed && key == SDLK_SPACE) reset_scene(scene);
        break;
    }
    default:
        break;
    }
}

static float axis_value(Sint16 value)
{
    const float normalized = static_cast<float>(value) / 32767.0f;
    return std::abs(normalized) < 0.18f ? 0.0f : normalized;
}

static void update_scene(Scene *scene, const Input *input, float delta, bool autoplay)
{
    float move_x = -axis_value(input->axes[0]);
    float move_z = -axis_value(input->axes[1]);
    move_x += (input->move_keys[1] || input->buttons[11] ? 1.0f : 0.0f) -
              (input->move_keys[0] || input->buttons[10] ? 1.0f : 0.0f);
    move_z += (input->move_keys[2] || input->buttons[8] ? 1.0f : 0.0f) -
              (input->move_keys[3] || input->buttons[9] ? 1.0f : 0.0f);

    float view_x = -axis_value(input->axes[2]);
    float view_y = axis_value(input->axes[3]);
    view_x += (input->view_keys[1] ? 1.0f : 0.0f) - (input->view_keys[0] ? 1.0f : 0.0f);
    view_y += (input->view_keys[3] ? 1.0f : 0.0f) - (input->view_keys[2] ? 1.0f : 0.0f);
    scene->view_yaw += view_x * delta * 2.3f;
    scene->view_pitch = std::clamp(scene->view_pitch + view_y * delta * 1.25f, -0.38f, 0.52f);

    if (autoplay && std::abs(move_x) < 0.01f && std::abs(move_z) < 0.01f) {
        move_x = std::sin(scene->elapsed * 0.9f) * 0.65f;
        move_z = 0.72f;
        scene->view_yaw += delta * 0.18f;
    }
    const float length = std::sqrt(move_x * move_x + move_z * move_z);
    if (length > 1.0f) {
        move_x /= length;
        move_z /= length;
    }
    if (length > 0.01f) {
        const float forward_x = std::sin(scene->view_yaw);
        const float forward_z = std::cos(scene->view_yaw);
        const float right_x = std::cos(scene->view_yaw);
        const float right_z = -std::sin(scene->view_yaw);
        const float world_x = right_x * move_x + forward_x * move_z;
        const float world_z = right_z * move_x + forward_z * move_z;
        scene->player.x = std::clamp(scene->player.x + world_x * delta * 4.8f,
                                 -FIELD_HALF_WIDTH + 1.0f, FIELD_HALF_WIDTH - 1.0f);
        scene->player.z = std::clamp(scene->player.z + world_z * delta * 4.8f,
                                 FIELD_MIN_Z + 1.0f, FIELD_MAX_Z - 1.0f);
        scene->heading = std::atan2(world_x, world_z);
    }
    scene->elapsed += delta;
}

} // namespace

int scene_self_test()
{
    int failures = 0;
    Scene scene;
    Input input {};
    reset_scene(&scene);
    input.move_keys[1] = true;
    update_scene(&scene, &input, 1.0f, false);
    if (scene.player.x < 4.7f || scene.player.x > 4.9f) ++failures;

    reset_scene(&scene);
    input = {};
    scene.view_yaw = PI * 0.5f;
    input.move_keys[2] = true;
    update_scene(&scene, &input, 1.0f, false);
    if (scene.player.x < 4.7f || std::abs(scene.player.z) > 0.1f) ++failures;

    reset_scene(&scene);
    input = {};
    input.axes[2] = 32767;
    update_scene(&scene, &input, 0.1f, false);
    if (scene.view_yaw < -0.24f || scene.view_yaw > -0.22f) ++failures;

    scene.player.x = 100.0f;
    scene.player.z = 100.0f;
    input.move_keys[1] = true;
    update_scene(&scene, &input, 0.1f, false);
    if (scene.player.x != 9.0f || scene.player.z != 25.0f) ++failures;

    const Mat4 identity = mat_identity();
    const Mat4 translated = mat_multiply(identity, mat_translate(2.0f, 3.0f, 4.0f));
    if (translated.m[12] != 2.0f || translated.m[13] != 3.0f || translated.m[14] != 4.0f) {
        ++failures;
    }
    printf("scene self-test: %s\n", failures == 0 ? "ok" : "failed");
    return failures == 0 ? 0 : 1;
}

int scene_run()
{
    const r36s::SdlSession sdl{SDL_INIT_VIDEO | SDL_INIT_JOYSTICK};
    if (!sdl) {
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN;
#ifdef R36S_TARGET
    flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
#endif
    r36s::SdlPtr<SDL_Window, SDL_DestroyWindow> window{SDL_CreateWindow("R36S GLES Test", SDL_WINDOWPOS_CENTERED,
                                          SDL_WINDOWPOS_CENTERED, SCREEN_WIDTH,
                                          SCREEN_HEIGHT, flags)};
    if (window == nullptr) {
        fprintf(stderr, "window creation failed: %s\n", SDL_GetError());
        return 1;
    }
    r36s::SdlPtr<void, SDL_GL_DeleteContext> context{SDL_GL_CreateContext(window.get())};
    if (context == nullptr) {
        fprintf(stderr, "GLES context creation failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetSwapInterval(1);

    Renderer renderer{};
    if (!renderer_init(&renderer)) {
        return 1;
    }
    Input input {};
    input.instance_id = -1;
    open_first_joystick(&input);
    Scene scene;
    reset_scene(&scene);
    const r36s::RunOptions options = r36s::run_options();
    r36s::Clock clock;
    bool running = true;
    bool screenshot_ok = true;
    int frames = 0;

    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) handle_event(&input, &scene, &event, &running);
        const float delta = std::clamp(r36s::run_delta(options, clock), 0.0f, 0.05f);
        update_scene(&scene, &input, delta, options.autoplay);
        int drawable_width = 0;
        int drawable_height = 0;
        SDL_GL_GetDrawableSize(window.get(), &drawable_width, &drawable_height);
        renderer_draw(&renderer, &scene, drawable_width, drawable_height);
        ++frames;
        if (options.frames > 0 && frames >= options.frames && options.screenshot != nullptr) {
            screenshot_ok = r36s::display_screenshot(options.screenshot,
                                                     drawable_width, drawable_height);
        }
        SDL_GL_SwapWindow(window.get());
        if (options.frames > 0 && frames >= options.frames) running = false;
    }

    if (!screenshot_ok) fprintf(stderr, "screenshot failed: %s\n", SDL_GetError());
    return screenshot_ok ? 0 : 1;
}
