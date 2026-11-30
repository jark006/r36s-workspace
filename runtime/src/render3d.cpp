/*
 * Minimal forward renderer for the R36S GPU: flat-shaded meshes with one
 * directional light, streamed effect triangles and depth fog.
 *
 * Every draw rebinds its own program, buffers, attribute pointers and
 * uniforms. That costs a handful of GL calls but keeps the renderer safe to
 * mix with the batching 2D layer in the same frame.
 */

#include "r36s_runtime.hpp"

#define SDL_USE_BUILTIN_OPENGL_DEFINITIONS 1
#include <SDL_opengles2.h>

#include <limits>
#include <new>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "render_target.hpp"

namespace r36s {

namespace {

/* Enough for 160 particles (6 vertices each) or a large debug batch. */
constexpr int STREAM_BYTES = 128 * 1024;

struct GlApi {
    PFNGLATTACHSHADERPROC AttachShader;
    PFNGLBINDBUFFERPROC BindBuffer;
    PFNGLBINDFRAMEBUFFERPROC BindFramebuffer;
    PFNGLBINDRENDERBUFFERPROC BindRenderbuffer;
    PFNGLBINDTEXTUREPROC BindTexture;
    PFNGLBLENDFUNCPROC BlendFunc;
    PFNGLBUFFERDATAPROC BufferData;
    PFNGLBUFFERSUBDATAPROC BufferSubData;
    PFNGLCHECKFRAMEBUFFERSTATUSPROC CheckFramebufferStatus;
    PFNGLCLEARPROC Clear;
    PFNGLCLEARCOLORPROC ClearColor;
    PFNGLCOMPILESHADERPROC CompileShader;
    PFNGLCREATEPROGRAMPROC CreateProgram;
    PFNGLCREATESHADERPROC CreateShader;
    PFNGLDELETEBUFFERSPROC DeleteBuffers;
    PFNGLDELETEFRAMEBUFFERSPROC DeleteFramebuffers;
    PFNGLDELETEPROGRAMPROC DeleteProgram;
    PFNGLDELETERENDERBUFFERSPROC DeleteRenderbuffers;
    PFNGLDELETESHADERPROC DeleteShader;
    PFNGLDELETETEXTURESPROC DeleteTextures;
    PFNGLDEPTHFUNCPROC DepthFunc;
    PFNGLDEPTHMASKPROC DepthMask;
    PFNGLDISABLEPROC Disable;
    PFNGLDRAWARRAYSPROC DrawArrays;
    PFNGLENABLEPROC Enable;
    PFNGLENABLEVERTEXATTRIBARRAYPROC EnableVertexAttribArray;
    PFNGLFRAMEBUFFERRENDERBUFFERPROC FramebufferRenderbuffer;
    PFNGLFRAMEBUFFERTEXTURE2DPROC FramebufferTexture2D;
    PFNGLGENBUFFERSPROC GenBuffers;
    PFNGLGENFRAMEBUFFERSPROC GenFramebuffers;
    PFNGLGENRENDERBUFFERSPROC GenRenderbuffers;
    PFNGLGENTEXTURESPROC GenTextures;
    PFNGLGETATTRIBLOCATIONPROC GetAttribLocation;
    PFNGLGETINTEGERVPROC GetIntegerv;
    PFNGLGETPROGRAMINFOLOGPROC GetProgramInfoLog;
    PFNGLGETPROGRAMIVPROC GetProgramiv;
    PFNGLGETSHADERINFOLOGPROC GetShaderInfoLog;
    PFNGLGETSHADERIVPROC GetShaderiv;
    PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation;
    PFNGLLINKPROGRAMPROC LinkProgram;
    PFNGLRENDERBUFFERSTORAGEPROC RenderbufferStorage;
    PFNGLSHADERSOURCEPROC ShaderSource;
    PFNGLTEXIMAGE2DPROC TexImage2D;
    PFNGLTEXPARAMETERIPROC TexParameteri;
    PFNGLUNIFORM1FPROC Uniform1f;
    PFNGLUNIFORM3FPROC Uniform3f;
    PFNGLUNIFORM4FPROC Uniform4f;
    PFNGLUNIFORMMATRIX4FVPROC UniformMatrix4fv;
    PFNGLUSEPROGRAMPROC UseProgram;
    PFNGLVERTEXATTRIBPOINTERPROC VertexAttribPointer;
    PFNGLVIEWPORTPROC Viewport;
};

struct Locations {
    GLint position;
    GLint normal;
    GLint color;
    GLint mvp;
    GLint model;
    GLint light;
    GLint lighting;
    GLint fog_start;
    GLint fog_end;
    GLint fog_color;
    GLint tint;
};

} // namespace

struct Render3d::Impl {
    int width;
    int height;
    GlApi gl;
    GLuint program;
    Locations location;
    GLuint stream_buffer;
    Mat4 view_projection;
    Vec3 light;
    Color fog_color;
    float fog_start;
    float fog_end;
    int draw_calls;
    bool program_create();
    void apply_uniforms(const Mat4 *model,
                           Color tint, float lighting);
    void bind_vertex_layout(GLuint buffer);
    void stream_upload(const void *data, size_t bytes);
};

static const char *VERTEX_SHADER_SOURCE =
    "attribute vec3 a_position;\n"
    "attribute vec3 a_normal;\n"
    "attribute vec3 a_color;\n"
    "uniform mat4 u_mvp;\n"
    "uniform mat4 u_model;\n"
    "uniform vec3 u_light_dir;\n"
    "uniform float u_lighting;\n"
    "uniform float u_fog_start;\n"
    "uniform float u_fog_end;\n"
    "varying vec3 v_color;\n"
    "varying float v_fog;\n"
    "void main() {\n"
    /* Two-sided lighting: thin wing and billboard triangles stay readable
     * from every angle without duplicating their back faces. */
    "  vec4 world = u_model * vec4(a_position, 1.0);\n"
    "  vec3 normal = normalize((u_model * vec4(a_normal, 0.0)).xyz);\n"
    "  float diffuse = abs(dot(normal, u_light_dir));\n"
    "  float shade = mix(1.0, 0.32 + 0.78 * diffuse, u_lighting);\n"
    "  v_color = a_color * shade;\n"
    "  vec4 clip = u_mvp * world;\n"
    "  gl_Position = clip;\n"
    "  v_fog = clamp((clip.w - u_fog_start) /\n"
    "                max(u_fog_end - u_fog_start, 0.001), 0.0, 1.0);\n"
    "}\n";

static const char *FRAGMENT_SHADER_SOURCE =
    "precision mediump float;\n"
    "uniform vec4 u_tint;\n"
    "uniform vec3 u_fog_color;\n"
    "varying vec3 v_color;\n"
    "varying float v_fog;\n"
    "void main() {\n"
    "  vec3 color = mix(v_color * u_tint.rgb, u_fog_color, v_fog);\n"
    "  gl_FragColor = vec4(color, u_tint.a);\n"
    "}\n";

static bool load_gl(GlApi *gl)
{
#define LOAD_GL(member) \
    gl->member = reinterpret_cast<decltype(gl->member)>(SDL_GL_GetProcAddress("gl" #member)); \
    if (gl->member == nullptr) { \
        fprintf(stderr, "render3d: missing GLES function: gl%s\n", #member); \
        return false; \
    }
    LOAD_GL(AttachShader)
    LOAD_GL(BindBuffer)
    LOAD_GL(BindFramebuffer)
    LOAD_GL(BindRenderbuffer)
    LOAD_GL(BindTexture)
    LOAD_GL(BlendFunc)
    LOAD_GL(BufferData)
    LOAD_GL(BufferSubData)
    LOAD_GL(CheckFramebufferStatus)
    LOAD_GL(Clear)
    LOAD_GL(ClearColor)
    LOAD_GL(CompileShader)
    LOAD_GL(CreateProgram)
    LOAD_GL(CreateShader)
    LOAD_GL(DeleteBuffers)
    LOAD_GL(DeleteFramebuffers)
    LOAD_GL(DeleteProgram)
    LOAD_GL(DeleteRenderbuffers)
    LOAD_GL(DeleteShader)
    LOAD_GL(DeleteTextures)
    LOAD_GL(DepthFunc)
    LOAD_GL(DepthMask)
    LOAD_GL(Disable)
    LOAD_GL(DrawArrays)
    LOAD_GL(Enable)
    LOAD_GL(EnableVertexAttribArray)
    LOAD_GL(FramebufferRenderbuffer)
    LOAD_GL(FramebufferTexture2D)
    LOAD_GL(GenBuffers)
    LOAD_GL(GenFramebuffers)
    LOAD_GL(GenRenderbuffers)
    LOAD_GL(GenTextures)
    LOAD_GL(GetAttribLocation)
    LOAD_GL(GetIntegerv)
    LOAD_GL(GetProgramInfoLog)
    LOAD_GL(GetProgramiv)
    LOAD_GL(GetShaderInfoLog)
    LOAD_GL(GetShaderiv)
    LOAD_GL(GetUniformLocation)
    LOAD_GL(LinkProgram)
    LOAD_GL(RenderbufferStorage)
    LOAD_GL(ShaderSource)
    LOAD_GL(TexImage2D)
    LOAD_GL(TexParameteri)
    LOAD_GL(Uniform1f)
    LOAD_GL(Uniform3f)
    LOAD_GL(Uniform4f)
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
    fprintf(stderr, "render3d: shader compilation failed: %s\n", log);
    gl->DeleteShader(shader);
    return 0;
}

bool Render3d::Impl::program_create()
{
    const GLuint vertex =
        compile_shader(&gl, GL_VERTEX_SHADER, VERTEX_SHADER_SOURCE);
    const GLuint fragment =
        compile_shader(&gl, GL_FRAGMENT_SHADER, FRAGMENT_SHADER_SOURCE);
    if (vertex == 0 || fragment == 0) {
        if (vertex != 0) gl.DeleteShader(vertex);
        if (fragment != 0) gl.DeleteShader(fragment);
        return false;
    }
    program = gl.CreateProgram();
    gl.AttachShader(program, vertex);
    gl.AttachShader(program, fragment);
    gl.LinkProgram(program);
    gl.DeleteShader(vertex);
    gl.DeleteShader(fragment);

    GLint linked = GL_FALSE;
    gl.GetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        char log[1024] {};
        gl.GetProgramInfoLog(program, (GLsizei)sizeof(log), nullptr, log);
        fprintf(stderr, "render3d: program link failed: %s\n", log);
        gl.DeleteProgram(program);
        program = 0;
        return false;
    }

    Locations *location = &this->location;
    location->position = gl.GetAttribLocation(program, "a_position");
    location->normal = gl.GetAttribLocation(program, "a_normal");
    location->color = gl.GetAttribLocation(program, "a_color");
    location->mvp = gl.GetUniformLocation(program, "u_mvp");
    location->model = gl.GetUniformLocation(program, "u_model");
    location->light = gl.GetUniformLocation(program, "u_light_dir");
    location->lighting = gl.GetUniformLocation(program, "u_lighting");
    location->fog_start = gl.GetUniformLocation(program, "u_fog_start");
    location->fog_end = gl.GetUniformLocation(program, "u_fog_end");
    location->fog_color = gl.GetUniformLocation(program, "u_fog_color");
    location->tint = gl.GetUniformLocation(program, "u_tint");
    if (location->position < 0 || location->normal < 0 || location->color < 0 ||
        location->mvp < 0 || location->model < 0 || location->light < 0 ||
        location->lighting < 0 ||
        location->fog_start < 0 || location->fog_end < 0 ||
        location->fog_color < 0 || location->tint < 0) {
        fprintf(stderr, "render3d: shader attribute or uniform was optimized out\n");
        gl.DeleteProgram(program);
        program = 0;
        return false;
    }
    return true;
}

Render3d::Render3d() = default;

Render3d::~Render3d()
{
    shutdown();
}

bool Render3d::init(const Display *display)
{
    if (display == nullptr) {
        return false;
    }
    shutdown();
    impl_.reset(new (std::nothrow) Impl{});
    auto *impl = impl_.get();
    if (impl == nullptr) {
        return false;
    }
    impl->width = display->width;
    impl->height = display->height;
    impl->fog_color = Color{0.0f, 0.0f, 0.0f, 1.0f};
    impl->fog_start = 1.0e6f;
    impl->fog_end = 1.0e6f + 1.0f;
    impl->light.x = -0.45f;
    impl->light.y = 0.75f;
    impl->light.z = 0.49f;

    if (!load_gl(&impl->gl) || !impl->program_create()) {
        shutdown();
        return false;
    }
    impl->gl.GenBuffers(1, &impl->stream_buffer);
    impl->gl.BindBuffer(GL_ARRAY_BUFFER, impl->stream_buffer);
    impl->gl.BufferData(GL_ARRAY_BUFFER, STREAM_BYTES, nullptr, GL_STREAM_DRAW);
    return true;
}

void Render3d::shutdown()
{
    if (impl_ == nullptr) {
        return;
    }
    auto *impl = impl_.get();
    if (impl->stream_buffer != 0) {
        impl->gl.DeleteBuffers(1, &impl->stream_buffer);
    }
    if (impl->program != 0) {
        impl->gl.DeleteProgram(impl->program);
    }
    impl_.reset();
}

RenderTargetPtr Render3d::create_target(int width, int height, bool linear)
{
    if (impl_ == nullptr || width <= 0 || height <= 0) {
        SDL_SetError("invalid render target dimensions or renderer");
        return nullptr;
    }
    const GlApi *gl = &impl_->gl;
    GLint max_texture = 0;
    GLint max_depth = 0;
    gl->GetIntegerv(GL_MAX_TEXTURE_SIZE, &max_texture);
    gl->GetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &max_depth);
    if (width > max_texture || height > max_texture ||
        width > max_depth || height > max_depth) {
        SDL_SetError("render target %dx%d exceeds GLES texture or depth limits", width, height);
        return nullptr;
    }
    RenderTargetPtr target{new (std::nothrow) RenderTarget{}};
    if (target == nullptr) {
        SDL_OutOfMemory();
        return nullptr;
    }
    target->delete_framebuffers = gl->DeleteFramebuffers;
    target->delete_renderbuffers = gl->DeleteRenderbuffers;
    target->delete_textures = gl->DeleteTextures;
    target->width = width;
    target->height = height;
    gl->GenTextures(1, &target->color);
    gl->GenRenderbuffers(1, &target->depth);
    gl->GenFramebuffers(1, &target->framebuffer);
    if (target->color == 0 || target->depth == 0 || target->framebuffer == 0) {
        SDL_SetError("could not allocate GLES render target objects");
        return nullptr;
    }

    GLint previous_texture;
    GLint previous_depth;
    GLint previous_framebuffer;
    gl->GetIntegerv(GL_TEXTURE_BINDING_2D, &previous_texture);
    gl->GetIntegerv(GL_RENDERBUFFER_BINDING, &previous_depth);
    gl->GetIntegerv(GL_FRAMEBUFFER_BINDING, &previous_framebuffer);

    const GLint filter = linear ? GL_LINEAR : GL_NEAREST;
    gl->BindTexture(GL_TEXTURE_2D, target->color);
    gl->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA,
                   GL_UNSIGNED_BYTE, nullptr);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl->BindRenderbuffer(GL_RENDERBUFFER, target->depth);
    gl->RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, width, height);
    gl->BindFramebuffer(GL_FRAMEBUFFER, target->framebuffer);
    gl->FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                             target->color, 0);
    gl->FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                                target->depth);
    const GLenum status = gl->CheckFramebufferStatus(GL_FRAMEBUFFER);
    gl->BindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previous_framebuffer));
    gl->BindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(previous_depth));
    gl->BindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previous_texture));
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        SDL_SetError("render target %dx%d is incomplete (0x%x)", width, height,
                     static_cast<unsigned>(status));
        return nullptr;
    }
    return target;
}

void RenderTargetDeleter::operator()(RenderTarget *target) const
{
    target->delete_framebuffers(1, &target->framebuffer);
    target->delete_renderbuffers(1, &target->depth);
    target->delete_textures(1, &target->color);
    delete target;
}

void Render3d::begin_target(const RenderTarget *target,
                                const Mat4 *view_projection, Vec3 light_direction)
{
    if (impl_ == nullptr || view_projection == nullptr) {
        return;
    }
    auto *impl = impl_.get();
    impl->view_projection = *view_projection;
    impl->light = light_direction;
    impl->draw_calls = 0;

    impl->gl.BindFramebuffer(GL_FRAMEBUFFER, target != nullptr ? target->framebuffer : 0);
    impl->gl.Viewport(0, 0, target != nullptr ? target->width : impl->width,
                      target != nullptr ? target->height : impl->height);
    impl->gl.UseProgram(impl->program);
    impl->gl.Enable(GL_DEPTH_TEST);
    impl->gl.DepthFunc(GL_LEQUAL);
    impl->gl.DepthMask(GL_TRUE);
    impl->gl.Disable(GL_BLEND);
}

void Render3d::begin(const Mat4 *view_projection,
                         Vec3 light_direction)
{
    begin_target(nullptr, view_projection, light_direction);
}

void Render3d::clear(Color color)
{
    if (impl_ == nullptr) {
        return;
    }
    auto *impl = impl_.get();
    impl->gl.DepthMask(GL_TRUE);
    impl->gl.ClearColor(color.r, color.g, color.b, color.a);
    impl->gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Render3d::set_fog(Color color,
                           float start, float end)
{
    if (impl_ == nullptr) {
        return;
    }
    auto *impl = impl_.get();
    impl->fog_color = color;
    if (end <= start) {
        impl->fog_start = 1.0e6f;
        impl->fog_end = 1.0e6f + 1.0f;
        return;
    }
    impl->fog_start = start;
    impl->fog_end = end;
}

void Render3d::set_blend(Blend blend)
{
    if (impl_ == nullptr) {
        return;
    }
    const GlApi *gl = &impl_->gl;
    switch (blend) {
    case Blend::Additive:
        gl->Enable(GL_BLEND);
        gl->BlendFunc(GL_SRC_ALPHA, GL_ONE);
        gl->DepthMask(GL_FALSE);
        break;
    case Blend::Alpha:
        gl->Enable(GL_BLEND);
        gl->BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        gl->DepthMask(GL_FALSE);
        break;
    case Blend::Opaque:
    default:
        gl->Disable(GL_BLEND);
        gl->DepthMask(GL_TRUE);
        break;
    }
}

void Render3d::Impl::apply_uniforms(const Mat4 *model,
                           Color tint, float lighting)
{
    const Locations *location = &this->location;
    gl.UseProgram(program);
    gl.UniformMatrix4fv(location->mvp, 1, GL_FALSE, view_projection.m.data());
    gl.UniformMatrix4fv(location->model, 1, GL_FALSE, model->m.data());
    gl.Uniform3f(location->light, light.x, light.y, light.z);
    gl.Uniform1f(location->lighting, lighting);
    gl.Uniform1f(location->fog_start, fog_start);
    gl.Uniform1f(location->fog_end, fog_end);
    gl.Uniform3f(location->fog_color, fog_color.r, fog_color.g,
                  fog_color.b);
    gl.Uniform4f(location->tint, tint.r, tint.g, tint.b, tint.a);
}

void Render3d::Impl::bind_vertex_layout(GLuint buffer)
{
    const Locations *location = &this->location;
    gl.BindBuffer(GL_ARRAY_BUFFER, buffer);
    gl.EnableVertexAttribArray(static_cast<GLuint>(location->position));
    gl.VertexAttribPointer(static_cast<GLuint>(location->position), 3, GL_FLOAT, GL_FALSE,
                            (GLsizei)sizeof(Vertex3d),
                            reinterpret_cast<const void *>(offsetof(Vertex3d, x)));
    gl.EnableVertexAttribArray(static_cast<GLuint>(location->normal));
    gl.VertexAttribPointer(static_cast<GLuint>(location->normal), 3, GL_FLOAT, GL_FALSE,
                            (GLsizei)sizeof(Vertex3d),
                            reinterpret_cast<const void *>(offsetof(Vertex3d, nx)));
    gl.EnableVertexAttribArray(static_cast<GLuint>(location->color));
    gl.VertexAttribPointer(static_cast<GLuint>(location->color), 3, GL_FLOAT, GL_FALSE,
                            (GLsizei)sizeof(Vertex3d),
                            reinterpret_cast<const void *>(offsetof(Vertex3d, r)));
}

bool Render3d::upload_mesh(std::span<const Vertex3d> vertices, Mesh3d &mesh)
{
    if (!impl_ || vertices.empty() || vertices.size() > std::numeric_limits<GLsizei>::max()) {
        return false;
    }
    GLuint buffer{};
    impl_->gl.GenBuffers(1, &buffer);
    if (buffer == 0) {
        return false;
    }
    impl_->gl.BindBuffer(GL_ARRAY_BUFFER, buffer);
    impl_->gl.BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size_bytes()),
                         vertices.data(), GL_STATIC_DRAW);
    free_mesh(&mesh);
    mesh = {buffer, static_cast<GLsizei>(vertices.size())};
    return true;
}

void Render3d::free_mesh(Mesh3d *mesh)
{
    if (impl_ == nullptr || mesh == nullptr) {
        return;
    }
    if (mesh->buffer != 0) {
        impl_->gl.DeleteBuffers(1, &mesh->buffer);
    }
    mesh->buffer = 0;
    mesh->vertex_count = 0;
}

void Render3d::draw_mesh(const Mesh3d *mesh,
                             const Mat4 *model, Color tint)
{
    if (impl_ == nullptr || mesh == nullptr ||
        model == nullptr || mesh->buffer == 0 || mesh->vertex_count <= 0) {
        return;
    }
    auto *impl = impl_.get();
    impl->apply_uniforms(model, tint, 1.0f);
    impl->bind_vertex_layout(mesh->buffer);
    impl->gl.DrawArrays(GL_TRIANGLES, 0, mesh->vertex_count);
    ++impl->draw_calls;
}

void Render3d::Impl::stream_upload(const void *data, size_t bytes)
{
    gl.BindBuffer(GL_ARRAY_BUFFER, stream_buffer);
    if (bytes <= STREAM_BYTES) {
        gl.BufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(bytes), data);
    } else {
        gl.BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(bytes), data,
                            GL_STREAM_DRAW);
    }
}

void Render3d::draw_triangles(std::span<const Vertex3d> vertices, const Mat4 &model, Color tint, bool lit)
{
    if (!impl_ || vertices.empty() || vertices.size() > std::numeric_limits<GLsizei>::max()) {
        return;
    }
    impl_->apply_uniforms(&model, tint, lit ? 1.0f : 0.0f);
    impl_->stream_upload(vertices.data(), vertices.size_bytes());
    impl_->bind_vertex_layout(impl_->stream_buffer);
    impl_->gl.DrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
    ++impl_->draw_calls;
}

int Render3d::draw_calls() const
{
    if (impl_ == nullptr) {
        return 0;
    }
    return impl_->draw_calls;
}

} // namespace r36s
