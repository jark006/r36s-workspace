/*
 * R36S GLES capability probe.
 *
 * Two modes share one 2D pipeline (textured batch and TrueType text):
 *
 *   --probe text   renders a 640x480 UI sample with ASCII and 16 px CJK text,
 *                  a screenshot is the acceptance artifact.
 *   --probe bench  measures clear/fill/batch/draw-call/glyph/upload costs so a
 *                  frame budget can be set before art and gameplay work starts.
 *
 */

#include "diagnostic.hpp"
#include "r36s_runtime.hpp"
#define SDL_USE_BUILTIN_OPENGL_DEFINITIONS 1
#include <SDL_opengles2.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>
#include <cstdlib>
#include <cstring>

#include "font.hpp"

namespace {

constexpr int SCREEN_WIDTH = 640;
constexpr int SCREEN_HEIGHT = 480;
constexpr int VERTEX_CAPACITY = 65536;
constexpr int BENCH_WARMUP = 8;
constexpr int BENCH_MAX_FRAMES = 10000;
constexpr int BENCH_DEFAULT_FRAMES = 60;

struct GlApi {
    PFNGLACTIVETEXTUREPROC ActiveTexture;
    PFNGLATTACHSHADERPROC AttachShader;
    PFNGLBINDBUFFERPROC BindBuffer;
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
    PFNGLDRAWARRAYSPROC DrawArrays;
    PFNGLENABLEPROC Enable;
    PFNGLENABLEVERTEXATTRIBARRAYPROC EnableVertexAttribArray;
    PFNGLFINISHPROC Finish;
    PFNGLGENBUFFERSPROC GenBuffers;
    PFNGLGENTEXTURESPROC GenTextures;
    PFNGLGETATTRIBLOCATIONPROC GetAttribLocation;
    PFNGLGETERRORPROC GetError;
    PFNGLGETPROGRAMINFOLOGPROC GetProgramInfoLog;
    PFNGLGETPROGRAMIVPROC GetProgramiv;
    PFNGLGETSHADERINFOLOGPROC GetShaderInfoLog;
    PFNGLGETSHADERIVPROC GetShaderiv;
    PFNGLGETSTRINGPROC GetString;
    PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation;
    PFNGLLINKPROGRAMPROC LinkProgram;
    PFNGLPIXELSTOREIPROC PixelStorei;
    PFNGLSHADERSOURCEPROC ShaderSource;
    PFNGLTEXIMAGE2DPROC TexImage2D;
    PFNGLTEXSUBIMAGE2DPROC TexSubImage2D;
    PFNGLTEXPARAMETERIPROC TexParameteri;
    PFNGLUNIFORM1IPROC Uniform1i;
    PFNGLUNIFORMMATRIX4FVPROC UniformMatrix4fv;
    PFNGLUSEPROGRAMPROC UseProgram;
    PFNGLVERTEXATTRIBPOINTERPROC VertexAttribPointer;
    PFNGLVIEWPORTPROC Viewport;
};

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

struct Color {
    float r;
    float g;
    float b;
    float a;
};

struct Batch {
    const GlApi *gl;
    Program program;
    GLuint vbo;
    std::vector<QuadVertex> vertices;
    int count;
    int capacity;
    GLuint texture;
    float projection[16];
    float white_u;
    float white_v;
    int draw_calls;
    int quads;
};

struct Probe {
    r36s::Display display;
    GlApi gl;
    Program program;
    Batch batch;
    r36s::Font font;
    GLuint font_texture;
    ~Probe();
};

enum BenchScenario {
    BENCH_CLEAR,
    BENCH_FILL1,
    BENCH_FILL8,
    BENCH_QUADS_1K,
    BENCH_QUADS_10K,
    BENCH_DRAWCALL_1K,
    BENCH_GLYPHS_2K,
    BENCH_SCENARIO_COUNT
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

static const Color COLOR_WHITE = {1.0f, 1.0f, 1.0f, 1.0f};
static const Color COLOR_BACKGROUND = {0.03f, 0.04f, 0.07f, 1.0f};
static const Color COLOR_HEADER = {0.08f, 0.16f, 0.28f, 1.0f};
static const Color COLOR_ACCENT = {1.00f, 0.62f, 0.20f, 1.0f};
static const Color COLOR_MUTED = {0.62f, 0.70f, 0.80f, 1.0f};

static double ticks_to_ms(uint64_t ticks, uint64_t frequency)
{
    return static_cast<double>(ticks) * 1000.0 / static_cast<double>(frequency);
}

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

static bool load_gl(GlApi *gl)
{
#define LOAD_GL(member) \
    gl->member = reinterpret_cast<decltype(gl->member)>(SDL_GL_GetProcAddress("gl" #member)); \
    if (gl->member == nullptr) { \
        fprintf(stderr, "missing GLES function: gl%s\n", #member); \
        return false; \
    }
    LOAD_GL(ActiveTexture)
    LOAD_GL(AttachShader)
    LOAD_GL(BindBuffer)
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
    LOAD_GL(DrawArrays)
    LOAD_GL(Enable)
    LOAD_GL(EnableVertexAttribArray)
    LOAD_GL(Finish)
    LOAD_GL(GenBuffers)
    LOAD_GL(GenTextures)
    LOAD_GL(GetAttribLocation)
    LOAD_GL(GetError)
    LOAD_GL(GetProgramInfoLog)
    LOAD_GL(GetProgramiv)
    LOAD_GL(GetShaderInfoLog)
    LOAD_GL(GetShaderiv)
    LOAD_GL(GetString)
    LOAD_GL(GetUniformLocation)
    LOAD_GL(LinkProgram)
    LOAD_GL(PixelStorei)
    LOAD_GL(ShaderSource)
    LOAD_GL(TexImage2D)
    LOAD_GL(TexSubImage2D)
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
    fprintf(stderr, "shader compilation failed: %s\n", log);
    gl->DeleteShader(shader);
    return 0;
}

static bool program_create(const GlApi *gl, Program *program)
{
    const GLuint vertex = compile_shader(gl, GL_VERTEX_SHADER, VERTEX_SHADER_SOURCE);
    const GLuint fragment = compile_shader(gl, GL_FRAGMENT_SHADER, FRAGMENT_SHADER_SOURCE);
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
        fprintf(stderr, "program link failed: %s\n", log);
        gl->DeleteProgram(program->program);
        program->program = 0;
        return false;
    }

    program->position_attribute = gl->GetAttribLocation(program->program, "a_position");
    program->uv_attribute = gl->GetAttribLocation(program->program, "a_uv");
    program->color_attribute = gl->GetAttribLocation(program->program, "a_color");
    program->projection_uniform =
        gl->GetUniformLocation(program->program, "u_projection");
    program->texture_uniform = gl->GetUniformLocation(program->program, "u_texture");
    if (program->position_attribute < 0 || program->uv_attribute < 0 ||
        program->color_attribute < 0 || program->projection_uniform < 0 ||
        program->texture_uniform < 0) {
        fprintf(stderr, "required shader attribute or uniform was optimized out\n");
        gl->DeleteProgram(program->program);
        program->program = 0;
        return false;
    }
    return true;
}

static bool batch_init(Batch *batch, const GlApi *gl, const Program *program,
                       GLuint texture, int width, int height)
{
    batch->gl = gl;
    batch->program = *program;
    batch->texture = texture;
    batch->capacity = VERTEX_CAPACITY;
    batch->vertices.resize(batch->capacity);
    projection_ortho(batch->projection, static_cast<float>(width), static_cast<float>(height));

    gl->GenBuffers(1, &batch->vbo);
    gl->BindBuffer(GL_ARRAY_BUFFER, batch->vbo);
    gl->BufferData(GL_ARRAY_BUFFER,
                   (GLsizeiptr)(sizeof(QuadVertex) * static_cast<size_t>(batch->capacity)),
                   nullptr, GL_STREAM_DRAW);
    gl->EnableVertexAttribArray(static_cast<GLuint>(program->position_attribute));
    gl->VertexAttribPointer(static_cast<GLuint>(program->position_attribute), 2, GL_FLOAT, GL_FALSE,
                            (GLsizei)sizeof(QuadVertex),
                            reinterpret_cast<const void *>(offsetof(QuadVertex, x)));
    gl->EnableVertexAttribArray(static_cast<GLuint>(program->uv_attribute));
    gl->VertexAttribPointer(static_cast<GLuint>(program->uv_attribute), 2, GL_FLOAT, GL_FALSE,
                            (GLsizei)sizeof(QuadVertex),
                            reinterpret_cast<const void *>(offsetof(QuadVertex, u)));
    gl->EnableVertexAttribArray(static_cast<GLuint>(program->color_attribute));
    gl->VertexAttribPointer(static_cast<GLuint>(program->color_attribute), 4, GL_FLOAT, GL_FALSE,
                            (GLsizei)sizeof(QuadVertex),
                            reinterpret_cast<const void *>(offsetof(QuadVertex, r)));

    gl->UseProgram(program->program);
    gl->Uniform1i(program->texture_uniform, 0);
    return true;
}

static void batch_destroy(Batch *batch)
{
    if (batch->vbo != 0) batch->gl->DeleteBuffers(1, &batch->vbo);
}

Probe::~Probe()
{
    batch_destroy(&batch);
    if (font_texture) {
        gl.DeleteTextures(1, &font_texture);
    }
    if (program.program) {
        gl.DeleteProgram(program.program);
    }
}

static void batch_begin(Batch *batch)
{
    batch->count = 0;
    batch->quads = 0;
    batch->draw_calls = 0;
    batch->gl->UseProgram(batch->program.program);
    batch->gl->UniformMatrix4fv(batch->program.projection_uniform, 1, GL_FALSE,
                                batch->projection);
    batch->gl->Uniform1i(batch->program.texture_uniform, 0);
    batch->gl->ActiveTexture(GL_TEXTURE0);
    batch->gl->BindTexture(GL_TEXTURE_2D, batch->texture);
    batch->gl->BindBuffer(GL_ARRAY_BUFFER, batch->vbo);
}

static void batch_flush(Batch *batch)
{
    if (batch->count == 0) {
        return;
    }
    batch->gl->BufferData(GL_ARRAY_BUFFER,
                          (GLsizeiptr)(sizeof(QuadVertex) * static_cast<size_t>(batch->count)),
                          batch->vertices.data(), GL_STREAM_DRAW);
    batch->gl->DrawArrays(GL_TRIANGLES, 0, batch->count);
    ++batch->draw_calls;
    batch->count = 0;
}

static void batch_end(Batch *batch)
{
    batch_flush(batch);
}

static void batch_push_quad(Batch *batch, float x, float y, float w, float h,
                            float u0, float v0, float u1, float v1, Color color)
{
    if (batch->count + 6 > batch->capacity) {
        batch_flush(batch);
    }
    QuadVertex *vertex = &batch->vertices[batch->count];
    static const float positions[6][2] = {
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f},
        {0.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}
    };
    for (int index = 0; index < 6; ++index, ++vertex) {
        vertex->x = x + positions[index][0] * w;
        vertex->y = y + positions[index][1] * h;
        vertex->u = positions[index][0] > 0.0f ? u1 : u0;
        vertex->v = positions[index][1] > 0.0f ? v1 : v0;
        vertex->r = color.r;
        vertex->g = color.g;
        vertex->b = color.b;
        vertex->a = color.a;
    }
    batch->count += 6;
    ++batch->quads;
}

static void batch_push_rect(Batch *batch, float x, float y, float w, float h,
                            Color color)
{
    batch_push_quad(batch, x, y, w, h, batch->white_u, batch->white_v,
                    batch->white_u, batch->white_v, color);
}

static float text_width(const r36s::Font *font, std::string_view text, float scale)
{
    return font->text_width(text, r36s::Font::pixel_size(scale, 16));
}

static void draw_text(r36s::Font *font, Batch *batch, float x, float top,
                      float scale, Color color, const char *text)
{
    font->draw(text, r36s::Font::pixel_size(scale, 16), x, top,
        [&](const r36s::FontGlyph &glyph, std::span<const std::uint8_t> rgba, bool reset) {
            if (reset) {
                batch_flush(batch);
            }
            batch->gl->TexSubImage2D(GL_TEXTURE_2D, 0, glyph.x, glyph.y, glyph.w, glyph.h,
                                    GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        },
        [&](const r36s::FontGlyph &glyph, float left, float y) {
            constexpr float unit = 1.0f / r36s::Font::atlas_size;
            batch_push_quad(batch, left, y, glyph.w, glyph.h,
                            glyph.x * unit, glyph.y * unit,
                            (glyph.x + glyph.w) * unit, (glyph.y + glyph.h) * unit, color);
        });
}

static GLuint create_font_texture(const GlApi *gl, GLint filter)
{
    GLuint texture = 0;
    gl->GenTextures(1, &texture);
    gl->BindTexture(GL_TEXTURE_2D, texture);
    gl->PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, r36s::Font::atlas_size, r36s::Font::atlas_size,
                   0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    gl->TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                      r36s::Font::white_pixel.data());
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return texture;
}

static void draw_demo(Probe *probe, float fps, float frame_ms, int draw_calls,
                      int quads)
{
    const int width = probe->display.width;
    const int height = probe->display.height;
    r36s::Font *font = &probe->font;
    Batch *batch = &probe->batch;
    char line[160];

    probe->gl.Viewport(0, 0, width, height);
    probe->gl.ClearColor(COLOR_BACKGROUND.r, COLOR_BACKGROUND.g,
                         COLOR_BACKGROUND.b, COLOR_BACKGROUND.a);
    probe->gl.Clear(GL_COLOR_BUFFER_BIT);

    batch_begin(batch);
    batch_push_rect(batch, 0.0f, 0.0f, static_cast<float>(width), 46.0f, COLOR_HEADER);
    batch_push_rect(batch, 0.0f, static_cast<float>(height) - 26.0f, static_cast<float>(width), 26.0f,
                    COLOR_HEADER);

    draw_text(font, batch, 14.0f, 2.0f, 2.0f, COLOR_WHITE, "R36S GLES PROBE");
    snprintf(line, sizeof(line), "FPS %.1f", static_cast<double>(fps));
    draw_text(font, batch, static_cast<float>(width) - 14.0f - text_width(font, line, 1.0f),
              12.0f, 1.0f, COLOR_ACCENT, line);

    draw_text(font, batch, 14.0f, 56.0f, 1.0f, COLOR_WHITE,
              "中文位图字体 16 像素");
    draw_text(font, batch, 14.0f, 82.0f, 2.0f, COLOR_ACCENT,
              "血量 得分 关卡");

    snprintf(line, sizeof(line), "GL_RENDERER: %s",
             (const char *)probe->gl.GetString(GL_RENDERER));
    draw_text(font, batch, 14.0f, 132.0f, 1.0f, COLOR_MUTED, line);
    snprintf(line, sizeof(line), "GL_VERSION: %s",
             (const char *)probe->gl.GetString(GL_VERSION));
    draw_text(font, batch, 14.0f, 156.0f, 1.0f, COLOR_MUTED, line);
    snprintf(line, sizeof(line), "DRAW %dx%d   BATCH %d quads   %d calls",
             width, height, quads, draw_calls);
    draw_text(font, batch, 14.0f, 180.0f, 1.0f, COLOR_MUTED, line);
    snprintf(line, sizeof(line), "FRAME %.2f ms   FONT %dx%d   BASE %d",
             static_cast<double>(frame_ms), r36s::Font::atlas_size, r36s::Font::atlas_size,
             font->baseline(16));
    draw_text(font, batch, 14.0f, 204.0f, 1.0f, COLOR_MUTED, line);

    draw_text(font, batch, 14.0f, 244.0f, 1.0f, COLOR_WHITE, "按键 摇杆 音效 存档");

    draw_text(font, batch, 14.0f, 276.0f, 1.0f, COLOR_WHITE, "血量");
    batch_push_rect(batch, 80.0f, 282.0f, 240.0f, 10.0f, Color{0.22f, 0.10f, 0.10f, 1.0f});
    batch_push_rect(batch, 80.0f, 282.0f, 168.0f, 10.0f, Color{0.85f, 0.24f, 0.22f, 1.0f});
    draw_text(font, batch, 14.0f, 296.0f, 1.0f, COLOR_WHITE, "得分");
    batch_push_rect(batch, 80.0f, 302.0f, 240.0f, 10.0f, Color{0.10f, 0.20f, 0.16f, 1.0f});
    batch_push_rect(batch, 80.0f, 302.0f, 96.0f, 10.0f, Color{0.30f, 0.78f, 0.42f, 1.0f});

    static const Color swatches[8] = {
        {0.88f, 0.30f, 0.28f, 0.9f}, {0.94f, 0.52f, 0.24f, 0.9f},
        {0.95f, 0.80f, 0.30f, 0.9f}, {0.42f, 0.80f, 0.38f, 0.9f},
        {0.30f, 0.78f, 0.78f, 0.9f}, {0.34f, 0.56f, 0.90f, 0.9f},
        {0.62f, 0.42f, 0.88f, 0.9f}, {0.90f, 0.90f, 0.92f, 0.9f}
    };
    for (int index = 0; index < 8; ++index) {
        batch_push_rect(batch, 14.0f + static_cast<float>(index) * 72.0f, 330.0f, 64.0f, 40.0f,
                        swatches[index]);
    }

    draw_text(font, batch, 14.0f, static_cast<float>(height) - 24.0f, 1.0f, COLOR_WHITE,
              "A 确认   B 返回   START 暂停");
    draw_text(font, batch, 14.0f, static_cast<float>(height) - 48.0f, 1.0f, COLOR_MUTED,
              "640x480  CJK 16px  ASCII 14px  batch ok");

    batch_end(batch);
}

static int run_text_probe(Probe *probe)
{
    const r36s::RunOptions options = r36s::run_options();
    uint64_t previous = SDL_GetPerformanceCounter();
    const uint64_t frequency = SDL_GetPerformanceFrequency();
    float smoothed_ms = 16.0f;
    bool running = true;
    bool screenshot_ok = true;
    int frames = 0;
    int last_draw_calls = 0;
    int last_quads = 0;
    r36s::InputDevice input;

    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) running = false;
            input.handle_event(event);
        }
        if (!running || input.end_frame().pressed[r36s::Action::Quit]) break;

        const uint64_t now = SDL_GetPerformanceCounter();
        const float delta_ms = (float)ticks_to_ms(now - previous, frequency);
        previous = now;
        smoothed_ms = smoothed_ms * 0.9f + delta_ms * 0.1f;
        if (smoothed_ms < 0.1f) smoothed_ms = 0.1f;
        const float fps = 1000.0f / smoothed_ms;

        draw_demo(probe, fps, smoothed_ms, last_draw_calls, last_quads);
        last_draw_calls = probe->batch.draw_calls;
        last_quads = probe->batch.quads;

        ++frames;
        if (options.frames > 0 && frames >= options.frames && options.screenshot != nullptr) {
            screenshot_ok = r36s::display_screenshot(options.screenshot, probe->display.width,
                                                     probe->display.height);
        }
        SDL_GL_SwapWindow(probe->display.window);
        if (options.frames > 0 && frames >= options.frames) {
            running = false;
        }
    }
    if (!screenshot_ok) {
        fprintf(stderr, "screenshot failed: %s\n", SDL_GetError());
    }
    return screenshot_ok ? 0 : 1;
}

static void bench_draw(Probe *probe, int scenario)
{
    r36s::Font *font = &probe->font;
    Batch *batch = &probe->batch;
    const float width = static_cast<float>(probe->display.width);
    const float height = static_cast<float>(probe->display.height);

    probe->gl.ClearColor(COLOR_BACKGROUND.r, COLOR_BACKGROUND.g,
                         COLOR_BACKGROUND.b, COLOR_BACKGROUND.a);
    probe->gl.Clear(GL_COLOR_BUFFER_BIT);

    batch_begin(batch);
    switch (scenario) {
    case BENCH_CLEAR:
        break;
    case BENCH_FILL1:
        batch_push_rect(batch, 0.0f, 0.0f, width, height,
                        Color{0.15f, 0.32f, 0.55f, 1.0f});
        break;
    case BENCH_FILL8:
        for (int index = 0; index < 8; ++index) {
            batch_push_rect(batch, 0.0f, 0.0f, width, height,
                            Color{0.10f, 0.25f, 0.50f, 0.25f});
        }
        break;
    case BENCH_QUADS_1K:
    case BENCH_QUADS_10K: {
        const int quads = scenario == BENCH_QUADS_1K ? 1000 : 10000;
        for (int index = 0; index < quads; ++index) {
            const float x = (float)((index * 37) % 600);
            const float y = (float)((index * 53) % 440);
            batch_push_rect(batch, x, y, 24.0f, 24.0f,
                            Color{0.20f, 0.55f, 0.40f, 0.7f});
        }
        break;
    }
    case BENCH_DRAWCALL_1K:
        for (int index = 0; index < 1000; ++index) {
            const float x = (float)((index * 37) % 600);
            const float y = (float)((index * 53) % 440);
            batch_push_rect(batch, x, y, 24.0f, 24.0f,
                            Color{0.30f, 0.45f, 0.70f, 0.7f});
            batch_flush(batch);
        }
        break;
    case BENCH_GLYPHS_2K: {
        static const char *sample =
            "R36S 掌机 640x480 ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789";
        int glyphs = 0;
        float y = 0.0f;
        while (glyphs < 2000) {
            draw_text(font, batch, 4.0f, y, 1.0f, COLOR_WHITE, sample);
            glyphs += 42;
            y += static_cast<float>(font->line_height(16));
            if (y > height - font->line_height(16)) y = 0.0f;
        }
        break;
    }
    default:
        break;
    }
    batch_end(batch);
}

static void bench_scenario(Probe *probe, int scenario, const char *name,
                           int frames)
{
    const uint64_t frequency = SDL_GetPerformanceFrequency();
    for (int index = 0; index < BENCH_WARMUP; ++index) {
        bench_draw(probe, scenario);
        probe->gl.Finish();
    }
    uint64_t start = SDL_GetPerformanceCounter();
    for (int index = 0; index < frames; ++index) {
        bench_draw(probe, scenario);
        probe->gl.Finish();
    }
    uint64_t stamp = SDL_GetPerformanceCounter();
    const double render_ms = ticks_to_ms(stamp - start, frequency) / static_cast<double>(frames);

    start = SDL_GetPerformanceCounter();
    for (int index = 0; index < frames; ++index) {
        bench_draw(probe, scenario);
        probe->gl.Finish();
        SDL_GL_SwapWindow(probe->display.window);
    }
    stamp = SDL_GetPerformanceCounter();
    const double present_ms = ticks_to_ms(stamp - start, frequency) / static_cast<double>(frames);
    const double fps = present_ms > 0.0 ? 1000.0 / present_ms : 0.0;

    printf("bench: %-14s render %7.2f ms  present %7.2f ms  %7.1f fps  "
           "calls %5d  quads %6d\n",
           name, render_ms, present_ms, fps, probe->batch.draw_calls,
           probe->batch.quads);
}

static void bench_upload(Probe *probe, int size, int iterations)
{
    const size_t bytes = static_cast<size_t>(size) * static_cast<size_t>(size) * 4u;
    std::vector<uint8_t> pixels(bytes);
    for (size_t index = 0; index < bytes; index += 4) {
        pixels[index] = (uint8_t)(index & 0xFFu);
        pixels[index + 1] = (uint8_t)((index >> 8) & 0xFFu);
        pixels[index + 2] = 0x7F;
        pixels[index + 3] = 0xFF;
    }
    GLuint texture = 0;
    probe->gl.GenTextures(1, &texture);
    probe->gl.BindTexture(GL_TEXTURE_2D, texture);
    probe->gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (int index = 0; index < 2; ++index) {
        probe->gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, static_cast<GLsizei>(size), static_cast<GLsizei>(size),
                             0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    }
    probe->gl.Finish();
    const uint64_t start = SDL_GetPerformanceCounter();
    for (int index = 0; index < iterations; ++index) {
        probe->gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, static_cast<GLsizei>(size), static_cast<GLsizei>(size),
                             0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    }
    probe->gl.Finish();
    const double elapsed_ms = ticks_to_ms(SDL_GetPerformanceCounter() - start,
                                          SDL_GetPerformanceFrequency());
    const double mega_bytes = static_cast<double>(bytes) * static_cast<double>(iterations) / 1000000.0;
    printf("bench: upload %dx%d RGBA x%d: %.2f ms each, %.1f MB/s\n",
           size, size, iterations, elapsed_ms / static_cast<double>(iterations),
           elapsed_ms > 0.0 ? mega_bytes * 1000.0 / elapsed_ms : 0.0);
    probe->gl.DeleteTextures(1, &texture);
}

static int run_bench_probe(Probe *probe)
{
    static const char *names[BENCH_SCENARIO_COUNT] = {
        "clear", "fill-1x", "fill-8x", "quads-1k", "quads-10k",
        "drawcalls-1k", "glyphs-2k"
    };
    const int frames = r36s::env_int("R36S_GLES_PROBE_BENCH_FRAMES",
                                   BENCH_DEFAULT_FRAMES, 1, BENCH_MAX_FRAMES);
    const int swap_result = SDL_GL_SetSwapInterval(0);
    printf("bench: frames=%d warmup=%d request-0=%d swap-interval=%d\n", frames,
           BENCH_WARMUP, swap_result, SDL_GL_GetSwapInterval());
    printf("bench: %s\n", (const char *)probe->gl.GetString(GL_RENDERER));
    for (int scenario = 0; scenario < BENCH_SCENARIO_COUNT; ++scenario) {
        bench_scenario(probe, scenario, names[scenario], frames);
    }
    bench_upload(probe, 1024, 20);
    bench_upload(probe, 256, 200);
    return 0;
}

} // namespace

int probe_self_test()
{
    int failures = 0;

    std::string_view cursor = "\xE4\xB8\xAD";
    if (r36s::next_codepoint(cursor) != 0x4E2Du) ++failures;
    cursor = "A";
    if (r36s::next_codepoint(cursor) != 'A') ++failures;
    cursor = "\xFF";
    if (r36s::next_codepoint(cursor) != 0xFFFDu) ++failures;
    cursor = "\xE4\xB8";
    if (r36s::next_codepoint(cursor) != 0xFFFDu) ++failures;

    float projection[16];
    projection_ortho(projection, 640.0f, 480.0f);
    if (std::abs(projection[0] - 2.0f / 640.0f) > 1e-6f) ++failures;
    if (std::abs(projection[5] + 2.0f / 480.0f) > 1e-6f) ++failures;
    if (std::abs(projection[12] + 1.0f) > 1e-6f) ++failures;
    if (std::abs(projection[13] - 1.0f) > 1e-6f) ++failures;

    printf("probe self-test: %s\n", failures == 0 ? "ok" : "failed");
    return failures == 0 ? 0 : 1;
}

int probe_run(bool bench, const char *font_argument)
{
    if (getenv("R36S_GLES_PROBE_NO_DOUBLE_BUFFER") != nullptr) {
        SDL_SetHint(SDL_HINT_VIDEO_DOUBLE_BUFFER, "0");
    }
    bool fullscreen = false;
#ifdef R36S_TARGET
    fullscreen = true;
#endif
    const r36s::SdlSession sdl;
    if (!sdl) {
        return 1;
    }
    Probe probe{};
    if (!probe.display.open(bench ? "R36S GLES Bench" : "R36S GLES Probe",
                           SCREEN_WIDTH, SCREEN_HEIGHT, fullscreen)) {
        return 1;
    }
    if (!load_gl(&probe.gl)) {
        return 1;
    }
    printf("GL_VENDOR: %s\n", (const char *)probe.gl.GetString(GL_VENDOR));
    printf("GL_RENDERER: %s\n", (const char *)probe.gl.GetString(GL_RENDERER));
    printf("GL_VERSION: %s\n", (const char *)probe.gl.GetString(GL_VERSION));
    printf("drawable: %dx%d\n", probe.display.width, probe.display.height);
    probe.gl.Viewport(0, 0, probe.display.width, probe.display.height);

    const char *font_path = font_argument ? font_argument : getenv("R36S_GLES_PROBE_FONT");
    if (!probe.font.open(font_path)) {
        fprintf(stderr, "font: %s\n", SDL_GetError());
        return 1;
    }
    printf("font: TrueType, 16 px line=%d baseline=%d\n",
           probe.font.line_height(16), probe.font.baseline(16));

    if (!program_create(&probe.gl, &probe.program)) {
        return 1;
    }

    GLint filter = GL_LINEAR;
    const char *filter_name = getenv("R36S_GLES_PROBE_FILTER");
    if (filter_name != nullptr && std::string_view{filter_name} == "nearest") {
        filter = GL_NEAREST;
    }
    probe.font_texture = create_font_texture(&probe.gl, filter);
    if (probe.font_texture == 0) {
        fprintf(stderr, "font: texture upload failed\n");
        return 1;
    }
    if (!batch_init(&probe.batch, &probe.gl, &probe.program, probe.font_texture,
                    probe.display.width, probe.display.height)) {
        fprintf(stderr, "batch initialization failed\n");
        return 1;
    }
    probe.batch.white_u = probe.batch.white_v = 0.5f / r36s::Font::atlas_size;

    probe.gl.Enable(GL_BLEND);
    probe.gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    probe.gl.Disable(GL_DEPTH_TEST);
    SDL_GL_SetSwapInterval(1);

    return bench ? run_bench_probe(&probe) : run_text_probe(&probe);
}
