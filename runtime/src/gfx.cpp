#include "r36s_runtime.hpp"

#define SDL_USE_BUILTIN_OPENGL_DEFINITIONS 1
#include <SDL_opengles2.h>

#include <new>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "font.hpp"
#include "render_target.hpp"

namespace r36s {

#ifndef R36S_RUNTIME_ASSET_DIR
#define R36S_RUNTIME_ASSET_DIR "assets"
#endif

namespace {

constexpr int QUAD_CAPACITY = 10922;
constexpr int VERTICES_PER_QUAD = 4;
constexpr int INDICES_PER_QUAD = 6;
constexpr int VERTEX_CAPACITY = QUAD_CAPACITY * VERTICES_PER_QUAD;
constexpr int INDEX_CAPACITY = QUAD_CAPACITY * INDICES_PER_QUAD;

struct Program {
    GLuint program;
    GLint position_attribute;
    GLint uv_attribute;
    GLint color_attribute;
    GLint projection_uniform;
    GLint texture_uniform;
};

struct QuadVertex {
    float x;
    float y;
    float u;
    float v;
    float r;
    float g;
    float b;
    float a;
};

struct GlApi {
    PFNGLACTIVETEXTUREPROC ActiveTexture;
    PFNGLATTACHSHADERPROC AttachShader;
    PFNGLBINDBUFFERPROC BindBuffer;
    PFNGLBINDFRAMEBUFFERPROC BindFramebuffer;
    PFNGLBINDTEXTUREPROC BindTexture;
    PFNGLBLENDFUNCPROC BlendFunc;
    PFNGLBUFFERDATAPROC BufferData;
    PFNGLCLEARPROC Clear;
    PFNGLCLEARCOLORPROC ClearColor;
    PFNGLCOMPILESHADERPROC CompileShader;
    PFNGLCREATEPROGRAMPROC CreateProgram;
    PFNGLCREATESHADERPROC CreateShader;
    PFNGLDELETEBUFFERSPROC DeleteBuffers;
    PFNGLDELETEPROGRAMPROC DeleteProgram;
    PFNGLDELETESHADERPROC DeleteShader;
    PFNGLDELETETEXTURESPROC DeleteTextures;
    PFNGLDISABLEPROC Disable;
    PFNGLDRAWELEMENTSPROC DrawElements;
    PFNGLENABLEPROC Enable;
    PFNGLENABLEVERTEXATTRIBARRAYPROC EnableVertexAttribArray;
    PFNGLGENBUFFERSPROC GenBuffers;
    PFNGLGENTEXTURESPROC GenTextures;
    PFNGLGETATTRIBLOCATIONPROC GetAttribLocation;
    PFNGLGETBUFFERPARAMETERIVPROC GetBufferParameteriv;
    PFNGLGETPROGRAMINFOLOGPROC GetProgramInfoLog;
    PFNGLGETPROGRAMIVPROC GetProgramiv;
    PFNGLGETSHADERINFOLOGPROC GetShaderInfoLog;
    PFNGLGETSHADERIVPROC GetShaderiv;
    PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation;
    PFNGLLINKPROGRAMPROC LinkProgram;
    PFNGLPIXELSTOREIPROC PixelStorei;
    PFNGLSHADERSOURCEPROC ShaderSource;
    PFNGLTEXIMAGE2DPROC TexImage2D;
    PFNGLTEXPARAMETERIPROC TexParameteri;
    PFNGLUNIFORM1IPROC Uniform1i;
    PFNGLUNIFORMMATRIX4FVPROC UniformMatrix4fv;
    PFNGLUSEPROGRAMPROC UseProgram;
    PFNGLVERTEXATTRIBPOINTERPROC VertexAttribPointer;
    PFNGLVIEWPORTPROC Viewport;
};

} // namespace

struct Gfx::Impl {
    const Display *display;
    GlApi gl;
    Program program;
    GLuint vbo;
    GLuint index_buffer;
    std::unique_ptr<QuadVertex[]> vertices;
    int count;
    GLuint texture;
    float projection[16];
    float white_u;
    float white_v;
    int draw_calls;
    Font font;
    int width;
    int height;
    float offset_x;
    float offset_y;
    void update_projection();
    bool create_index_buffer();
    void batch_flush();
    void push_quad_positions(float positions[4][2],
                                float u0, float v0, float u1, float v1,
                                Color color);
    void push_quad(float x, float y, float w, float h,
                      float u0, float v0, float u1, float v1, Color color);
};

static const char *VERTEX_SHADER_SOURCE =
    "attribute vec2 a_position;\n"
    "attribute vec2 a_uv;\n"
    "attribute vec4 a_color;\n"
    "uniform mat4 u_projection;\n"
    "varying vec2 v_uv;\n"
    "varying vec4 v_color;\n"
    "void main() {\n"
    "  gl_Position = u_projection * vec4(a_position, 0.0, 1.0);\n"
    "  v_uv = a_uv;\n"
    "  v_color = a_color;\n"
    "}\n";

static const char *FRAGMENT_SHADER_SOURCE =
    "precision mediump float;\n"
    "uniform sampler2D u_texture;\n"
    "varying vec2 v_uv;\n"
    "varying vec4 v_color;\n"
    "void main() {\n"
    "  gl_FragColor = texture2D(u_texture, v_uv) * v_color;\n"
    "}\n";

static void projection_ortho(float output[16], float width, float height)
{
    std::fill_n(output, 16, 0.0f);
    output[0] = 2.0f / width;
    output[5] = -2.0f / height;
    output[10] = -1.0f;
    output[12] = -1.0f;
    output[13] = 1.0f;
    output[15] = 1.0f;
}

void Gfx::Impl::update_projection()
{
    projection_ortho(projection, static_cast<float>(width), static_cast<float>(height));
    projection[12] += 2.0f * offset_x / static_cast<float>(width);
    projection[13] -= 2.0f * offset_y / static_cast<float>(height);
}

static bool load_gl(GlApi *gl)
{
#define LOAD_GL(member) \
    gl->member = reinterpret_cast<decltype(gl->member)>(SDL_GL_GetProcAddress("gl" #member)); \
    if (gl->member == nullptr) { \
        fprintf(stderr, "gfx: missing GLES function gl%s\n", #member); \
        return false; \
    }
    LOAD_GL(ActiveTexture)
    LOAD_GL(AttachShader)
    LOAD_GL(BindBuffer)
    LOAD_GL(BindFramebuffer)
    LOAD_GL(BindTexture)
    LOAD_GL(BlendFunc)
    LOAD_GL(BufferData)
    LOAD_GL(Clear)
    LOAD_GL(ClearColor)
    LOAD_GL(CompileShader)
    LOAD_GL(CreateProgram)
    LOAD_GL(CreateShader)
    LOAD_GL(DeleteBuffers)
    LOAD_GL(DeleteProgram)
    LOAD_GL(DeleteShader)
    LOAD_GL(DeleteTextures)
    LOAD_GL(Disable)
    LOAD_GL(DrawElements)
    LOAD_GL(Enable)
    LOAD_GL(EnableVertexAttribArray)
    LOAD_GL(GenBuffers)
    LOAD_GL(GenTextures)
    LOAD_GL(GetAttribLocation)
    LOAD_GL(GetBufferParameteriv)
    LOAD_GL(GetProgramInfoLog)
    LOAD_GL(GetProgramiv)
    LOAD_GL(GetShaderInfoLog)
    LOAD_GL(GetShaderiv)
    LOAD_GL(GetUniformLocation)
    LOAD_GL(LinkProgram)
    LOAD_GL(PixelStorei)
    LOAD_GL(ShaderSource)
    LOAD_GL(TexImage2D)
    LOAD_GL(TexParameteri)
    LOAD_GL(Uniform1i)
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
    fprintf(stderr, "gfx: shader compilation failed: %s\n", log);
    gl->DeleteShader(shader);
    return 0;
}

static bool program_create(const GlApi *gl, Program *program)
{
    const GLuint vertex = compile_shader(gl, GL_VERTEX_SHADER, VERTEX_SHADER_SOURCE);
    const GLuint fragment =
        compile_shader(gl, GL_FRAGMENT_SHADER, FRAGMENT_SHADER_SOURCE);
    if (vertex == 0 || fragment == 0) {
        if (vertex != 0) gl->DeleteShader(vertex);
        if (fragment != 0) gl->DeleteShader(fragment);
        return false;
    }
    program->program = gl->CreateProgram();
    gl->AttachShader(program->program, vertex);
    gl->AttachShader(program->program, fragment);
    gl->LinkProgram(program->program);
    gl->DeleteShader(vertex);
    gl->DeleteShader(fragment);

    GLint linked = GL_FALSE;
    gl->GetProgramiv(program->program, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        char log[1024] {};
        gl->GetProgramInfoLog(program->program, (GLsizei)sizeof(log), nullptr, log);
        fprintf(stderr, "gfx: program link failed: %s\n", log);
        gl->DeleteProgram(program->program);
        program->program = 0;
        return false;
    }

    program->position_attribute =
        gl->GetAttribLocation(program->program, "a_position");
    program->uv_attribute = gl->GetAttribLocation(program->program, "a_uv");
    program->color_attribute = gl->GetAttribLocation(program->program, "a_color");
    program->projection_uniform =
        gl->GetUniformLocation(program->program, "u_projection");
    program->texture_uniform =
        gl->GetUniformLocation(program->program, "u_texture");
    if (program->position_attribute < 0 || program->uv_attribute < 0 ||
        program->color_attribute < 0 || program->projection_uniform < 0 ||
        program->texture_uniform < 0) {
        fprintf(stderr, "gfx: shader attribute or uniform was optimized out\n");
        gl->DeleteProgram(program->program);
        program->program = 0;
        return false;
    }
    return true;
}

static bool file_exists(const char *path)
{
    SDL_RWops *stream = SDL_RWFromFile(path, "rb");
    if (stream == nullptr) {
        return false;
    }
    SDL_RWclose(stream);
    return true;
}

static bool load_font_file(Font *font, const char *path)
{
    size_t size = 0;
    const SdlPtr<void, SDL_free> data{SDL_LoadFile(path, &size)};
    if (data == nullptr) {
        return false;
    }
    auto loaded = Font::parse({static_cast<const uint8_t *>(data.get()), size});
    const bool ok = loaded.has_value();
    if (loaded) {
        *font = std::move(*loaded);
    }
    if (!ok) {
        fprintf(stderr, "gfx: %s is not a valid R36F font asset\n", path);
    }
    return ok;
}

static bool load_font(Font *font, const char *explicit_path)
{
    if (explicit_path != nullptr && explicit_path[0] != '\0') {
        return load_font_file(font, explicit_path);
    }
    const char *environment = env_string("R36S_FONT_PATH");
    if (environment != nullptr) {
        return load_font_file(font, environment);
    }

    char buffer[4096];
    char *base_path = SDL_GetBasePath();
    static const char *relative[] = {"font.bin", "assets/font.bin"};
    bool ok = false;
    for (size_t index = 0;
         index < sizeof(relative) / sizeof(relative[0]) && !ok; ++index) {
        if (base_path != nullptr) {
            snprintf(buffer, sizeof(buffer), "%s%s", base_path, relative[index]);
            if (file_exists(buffer)) {
                ok = load_font_file(font, buffer);
            }
        }
        if (!ok) {
            snprintf(buffer, sizeof(buffer), "%s", relative[index]);
            if (file_exists(buffer)) {
                ok = load_font_file(font, buffer);
            }
        }
    }
    SDL_free(base_path);
    if (ok) {
        return true;
    }
    snprintf(buffer, sizeof(buffer), "%s/font.bin", R36S_RUNTIME_ASSET_DIR);
    return load_font_file(font, buffer);
}

static GLuint upload_font_texture(const GlApi *gl, const Font *font,
                                  GLint filter)
{
    GLuint texture = 0;
    gl->GenTextures(1, &texture);
    gl->BindTexture(GL_TEXTURE_2D, texture);
    gl->PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)font->atlas_width(),
                   (GLsizei)font->atlas_height(), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                   font->pixels().data());
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return texture;
}

bool Gfx::Impl::create_index_buffer()
{
    const std::unique_ptr<GLushort[]> indices{new (std::nothrow) GLushort[INDEX_CAPACITY]};
    if (indices == nullptr) {
        return false;
    }
    static const int corners[INDICES_PER_QUAD] = {0, 1, 2, 0, 2, 3};
    for (int quad = 0; quad < QUAD_CAPACITY; ++quad) {
        for (int index = 0; index < INDICES_PER_QUAD; ++index) {
            indices[quad * INDICES_PER_QUAD + index] =
                (GLushort)(quad * VERTICES_PER_QUAD + corners[index]);
        }
    }
    const GLsizeiptr size = INDEX_CAPACITY * sizeof(GLushort);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_buffer);
    gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, size, indices.get(), GL_STATIC_DRAW);
    GLint uploaded = 0;
    gl.GetBufferParameteriv(GL_ELEMENT_ARRAY_BUFFER, GL_BUFFER_SIZE, &uploaded);
    if (uploaded != size) {
        fprintf(stderr, "gfx: index buffer upload failed\n");
        return false;
    }
    return true;
}

Gfx::Gfx() = default;

Gfx::~Gfx()
{
    shutdown();
}

bool Gfx::init(const Display *display,
                   const char *font_path)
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
    impl->display = display;
    impl->width = display->width;
    impl->height = display->height;

    if (!load_gl(&impl->gl) || !program_create(&impl->gl, &impl->program)) {
        shutdown();
        return false;
    }
    if (!load_font(&impl->font, font_path)) {
        fprintf(stderr, "gfx: no usable font asset found\n");
        shutdown();
        return false;
    }

    GLint filter = GL_LINEAR;
    const char *filter_name = env_string("R36S_FONT_FILTER");
    if (filter_name != nullptr && std::string_view{filter_name} == "nearest") {
        filter = GL_NEAREST;
    }
    impl->texture = upload_font_texture(&impl->gl, &impl->font, filter);
    impl->white_u = 2.0f / (float)impl->font.atlas_width();
    impl->white_v = 2.0f / (float)impl->font.atlas_height();

    impl->vertices.reset(new (std::nothrow) QuadVertex[VERTEX_CAPACITY]);
    impl->gl.GenBuffers(1, &impl->vbo);
    impl->gl.GenBuffers(1, &impl->index_buffer);
    if (impl->vertices == nullptr || impl->vbo == 0 || impl->index_buffer == 0 ||
        !impl->create_index_buffer()) {
        shutdown();
        return false;
    }
    return true;
}

void Gfx::shutdown()
{
    if (impl_ == nullptr) {
        return;
    }
    auto *impl = impl_.get();
    if (impl->vbo != 0) impl->gl.DeleteBuffers(1, &impl->vbo);
    if (impl->index_buffer != 0) impl->gl.DeleteBuffers(1, &impl->index_buffer);
    if (impl->texture != 0) impl->gl.DeleteTextures(1, &impl->texture);
    if (impl->program.program != 0) impl->gl.DeleteProgram(impl->program.program);
    impl_.reset();
}

void Gfx::Impl::batch_flush()
{
    if (count == 0) {
        return;
    }
    gl.BufferData(GL_ARRAY_BUFFER,
                        (GLsizeiptr)(sizeof(QuadVertex) * static_cast<size_t>(count)),
                        vertices.get(), GL_STREAM_DRAW);
    gl.DrawElements(GL_TRIANGLES, count / VERTICES_PER_QUAD * INDICES_PER_QUAD,
                          GL_UNSIGNED_SHORT, nullptr);
    ++draw_calls;
    count = 0;
}

void Gfx::Impl::push_quad_positions(float positions[4][2],
                                float u0, float v0, float u1, float v1,
                                Color color)
{
    if (count == VERTEX_CAPACITY) {
        batch_flush();
    }
    const float u[4] = {u0, u1, u1, u0};
    const float v[4] = {v0, v0, v1, v1};
    for (int corner = 0; corner < VERTICES_PER_QUAD; ++corner) {
        vertices[count++] = QuadVertex{
            positions[corner][0], positions[corner][1], u[corner], v[corner],
            color.r, color.g, color.b, color.a
        };
    }
}

void Gfx::Impl::push_quad(float x, float y, float w, float h,
                      float u0, float v0, float u1, float v1, Color color)
{
    float positions[4][2] = {
        {x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}
    };
    push_quad_positions(positions, u0, v0, u1, v1, color);
}

void Gfx::begin()
{
    if (impl_ == nullptr) {
        return;
    }
    auto *impl = impl_.get();
    impl->count = 0;
    impl->draw_calls = 0;
    impl->offset_x = 0.0f;
    impl->offset_y = 0.0f;
    impl->update_projection();
    impl->gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
    impl->gl.Viewport(0, 0, impl->width, impl->height);
    impl->gl.UseProgram(impl->program.program);
    impl->gl.UniformMatrix4fv(impl->program.projection_uniform, 1, GL_FALSE,
                              impl->projection);
    impl->gl.Uniform1i(impl->program.texture_uniform, 0);
    impl->gl.ActiveTexture(GL_TEXTURE0);
    impl->gl.BindTexture(GL_TEXTURE_2D, impl->texture);
    /* Re-establish the full pipeline, not just the program: a 3D pass may
     * have changed the bound buffer, attribute pointers, depth state and
     * blend mode since the previous frame. */
    impl->gl.BindBuffer(GL_ARRAY_BUFFER, impl->vbo);
    impl->gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, impl->index_buffer);
    impl->gl.EnableVertexAttribArray(static_cast<GLuint>(impl->program.position_attribute));
    impl->gl.VertexAttribPointer(static_cast<GLuint>(impl->program.position_attribute), 2,
                                 GL_FLOAT, GL_FALSE, (GLsizei)sizeof(QuadVertex),
                                 reinterpret_cast<const void *>(offsetof(QuadVertex, x)));
    impl->gl.EnableVertexAttribArray(static_cast<GLuint>(impl->program.uv_attribute));
    impl->gl.VertexAttribPointer(static_cast<GLuint>(impl->program.uv_attribute), 2, GL_FLOAT,
                                 GL_FALSE, (GLsizei)sizeof(QuadVertex),
                                 reinterpret_cast<const void *>(offsetof(QuadVertex, u)));
    impl->gl.EnableVertexAttribArray(static_cast<GLuint>(impl->program.color_attribute));
    impl->gl.VertexAttribPointer(static_cast<GLuint>(impl->program.color_attribute), 4,
                                 GL_FLOAT, GL_FALSE, (GLsizei)sizeof(QuadVertex),
                                 reinterpret_cast<const void *>(offsetof(QuadVertex, r)));
    impl->gl.Disable(GL_DEPTH_TEST);
    impl->gl.Enable(GL_BLEND);
    impl->gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Gfx::clear(Color color)
{
    if (impl_ == nullptr) {
        return;
    }
    auto *impl = impl_.get();
    impl->gl.ClearColor(color.r, color.g, color.b, color.a);
    impl->gl.Clear(GL_COLOR_BUFFER_BIT);
}

void Gfx::rect(float x, float y, float w, float h,
                   Color color)
{
    if (impl_ == nullptr) {
        return;
    }
    auto *impl = impl_.get();
    impl->push_quad(x, y, w, h, impl->white_u, impl->white_v, impl->white_u,
              impl->white_v, color);
}

void Gfx::rect_rotated(float center_x, float center_y,
                           float width, float height, float angle,
                           Color color)
{
    if (impl_ == nullptr) {
        return;
    }
    auto *impl = impl_.get();
    const float cosine = std::cos(angle);
    const float sine = std::sin(angle);
    const float half_width = width * 0.5f;
    const float half_height = height * 0.5f;
    const float local[4][2] = {
        {-half_width, -half_height}, {half_width, -half_height},
        {half_width, half_height}, {-half_width, half_height}
    };
    float positions[4][2];
    for (int index = 0; index < 4; ++index) {
        positions[index][0] = center_x + local[index][0] * cosine -
                              local[index][1] * sine;
        positions[index][1] = center_y + local[index][0] * sine +
                              local[index][1] * cosine;
    }
    impl->push_quad_positions(positions, impl->white_u, impl->white_v,
                        impl->white_u, impl->white_v, color);
}

void Gfx::draw_target(const RenderTarget *target,
                          float x, float y, float width, float height)
{
    if (impl_ == nullptr || target == nullptr) {
        return;
    }
    auto *impl = impl_.get();
    const GlApi *gl = &impl->gl;
    impl->batch_flush();
    gl->BindTexture(GL_TEXTURE_2D, target->color);
    /* GL framebuffer textures start at the bottom. The scene already
     * accounts for blending in its RGB, including additive particles. */
    gl->Disable(GL_BLEND);
    impl->push_quad(x, y, width, height, 0.0f, 1.0f, 1.0f, 0.0f,
              Color{1.0f, 1.0f, 1.0f, 1.0f});
    impl->batch_flush();
    gl->Enable(GL_BLEND);
    gl->BindTexture(GL_TEXTURE_2D, impl->texture);
}

void Gfx::set_offset(float dx, float dy)
{
    if (impl_ == nullptr) {
        return;
    }
    auto *impl = impl_.get();
    if (dx == impl->offset_x && dy == impl->offset_y) {
        return;
    }
    impl->batch_flush();
    impl->offset_x = dx;
    impl->offset_y = dy;
    impl->update_projection();
    impl->gl.UniformMatrix4fv(impl->program.projection_uniform, 1, GL_FALSE,
                              impl->projection);
}

float Gfx::text_width(float scale, std::string_view text) const
{
    return impl_ ? impl_->font.text_width(text, scale) : 0.0f;
}

void Gfx::text_centered(float center_x, float y, float scale, Color color, std::string_view label)
{
    text(center_x - text_width(scale, label) * 0.5f, y, scale, color, label);
}

void Gfx::text_right(float right_x, float y, float scale, Color color, std::string_view label)
{
    text(right_x - text_width(scale, label), y, scale, color, label);
}

void Gfx::text(float x, float y, float scale,
                   Color color, std::string_view text)
{
    if (impl_ == nullptr) {
        return;
    }
    auto *impl = impl_.get();
    const float baseline = y + (float)impl->font.baseline() * scale;
    const float inverse_width = 1.0f / (float)impl->font.atlas_width();
    const float inverse_height = 1.0f / (float)impl->font.atlas_height();
    float pen = x;
    std::string_view cursor = text;
    while (!cursor.empty()) {
        const uint32_t codepoint = next_codepoint(cursor);
        const FontGlyph *glyph = impl->font.find(codepoint);
        if (glyph == nullptr) {
            pen += 8.0f * scale;
            continue;
        }
        if (glyph->w > 0 && glyph->h > 0) {
            impl->push_quad(pen + static_cast<float>(glyph->bearing_x) * scale,
                      baseline + static_cast<float>(glyph->bearing_y) * scale,
                      static_cast<float>(glyph->w) * scale,
                      static_cast<float>(glyph->h) * scale,
                      static_cast<float>(glyph->x) * inverse_width,
                      static_cast<float>(glyph->y) * inverse_height,
                      (float)(glyph->x + glyph->w) * inverse_width,
                      (float)(glyph->y + glyph->h) * inverse_height,
                      color);
        }
        pen += static_cast<float>(glyph->advance) * scale;
    }
}

void Gfx::end()
{
    if (impl_ == nullptr) {
        return;
    }
    impl_->batch_flush();
}

int Gfx::draw_calls() const
{
    if (impl_ == nullptr) {
        return 0;
    }
    return impl_->draw_calls;
}

bool Gfx::screenshot(const char *path)
{
    if (impl_ == nullptr || path == nullptr) {
        return false;
    }
    const auto *impl = impl_.get();
    return display_screenshot(path, impl->width, impl->height);
}

} // namespace r36s
