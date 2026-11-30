#include "diagnostic.hpp"
#include "r36s_runtime.hpp"

#define SDL_USE_BUILTIN_OPENGL_DEFINITIONS 1
#include <SDL_opengles2.h>

#include <cstdio>

struct Pipeline {
    r36s::Display display;
    r36s::Gfx gfx;
    r36s::Render3d renderer;
    PFNGLFINISHPROC finish;
    PFNGLGETERRORPROC get_error;
};

struct Workload {
    int quads{};
    int layers{};
    int scale{};
};

static void draw_frame(Pipeline *pipeline, const Workload *work,
                       const r36s::RenderTarget *target)
{
    const r36s::Color background = {0.04f, 0.08f, 0.12f, 1.0f};
    if (work->layers > 0) {
        /* Use the same geometry at every scale to expose the difference in
         * fragment processing. */
        static const r36s::Vertex3d quad[6] = {
            {-1, -1, 0, 0, 0, 1, .10f, .20f, .40f},
            { 1, -1, 0, 0, 0, 1, .40f, .20f, .10f},
            { 1,  1, 0, 0, 0, 1, .10f, .40f, .20f},
            {-1, -1, 0, 0, 0, 1, .10f, .20f, .40f},
            { 1,  1, 0, 0, 0, 1, .10f, .40f, .20f},
            {-1,  1, 0, 0, 0, 1, .40f, .10f, .20f}
        };
        const r36s::Mat4 identity;
        pipeline->renderer.begin_target(target, &identity,
                                    r36s::Vec3{0, 0, 1});
        pipeline->renderer.clear(background);
        pipeline->renderer.set_blend(r36s::Blend::Alpha);
        for (int layer = 0; layer < work->layers; ++layer) {
            pipeline->renderer.draw_triangles(quad, identity,
                                        r36s::Color{1, 1, 1, .5f}, false);
        }
    }

    r36s::Gfx *gfx = &pipeline->gfx;
    gfx->begin();
    if (work->quads > 0) {
        gfx->clear(background);
        for (int quad = 0; quad < work->quads; ++quad) {
            const float x = (float)((quad * 37) % 600);
            const float y = (float)((quad * 53) % 440);
            gfx->rect(x, y, 24, 24, r36s::Color{.20f, .55f, .40f, .7f});
        }
    } else {
        gfx->draw_target(target, 0, 0, static_cast<float>(pipeline->display.width),
                            static_cast<float>(pipeline->display.height));
        gfx->text(8, 8, 1.0f, r36s::Color{1, 1, 1, 1}, "R36S GLES");
    }
    gfx->end();
}

static bool measure(Pipeline *pipeline, const Workload *work, int frames)
{
    const int width = pipeline->display.width * work->scale / 100;
    const int height = pipeline->display.height * work->scale / 100;
    r36s::RenderTargetPtr target;
    if (work->scale > 0) {
        target = pipeline->renderer.create_target(width, height, true);
        if (target == nullptr) {
            fprintf(stderr, "pipeline: %dx%d target failed: %s\n", width, height, SDL_GetError());
            return false;
        }
    }

    for (int frame = 0; frame < 16; ++frame) {
        draw_frame(pipeline, work, target.get());
        pipeline->finish();
    }
    const Uint64 start = SDL_GetPerformanceCounter();
    for (int frame = 0; frame < frames; ++frame) {
        draw_frame(pipeline, work, target.get());
        pipeline->finish();
    }
    const double ms = (double)(SDL_GetPerformanceCounter() - start) * 1000.0 /
        (double)SDL_GetPerformanceFrequency() / static_cast<double>(frames);
    const GLenum error = pipeline->get_error();
    const int calls_2d = pipeline->gfx.draw_calls();
    if (work->quads > 0) {
        printf("pipeline: 2D quads=%d  calls=%d  render=%.3f ms\n",
               work->quads, calls_2d, ms);
    } else {
        printf("pipeline: 3D layers=%d  %s %dx%d  calls=%d+%d  render=%.3f ms\n",
               work->layers, target == nullptr ? "window" : "target",
               target == nullptr ? pipeline->display.width : width,
               target == nullptr ? pipeline->display.height : height,
               pipeline->renderer.draw_calls(), calls_2d, ms);
    }
    if (error != GL_NO_ERROR) {
        fprintf(stderr, "pipeline: GLES error 0x%x\n", static_cast<unsigned>(error));
    }
    return error == GL_NO_ERROR;
}

int pipeline_run(const char *font_path)
{
    const r36s::SdlSession sdl;
    if (!sdl) {
        return 1;
    }
    Pipeline pipeline{};
    bool fullscreen = false;
#ifdef R36S_TARGET
    fullscreen = true;
#endif
    if (!pipeline.display.open("R36S GLES Pipeline", 640, 480, fullscreen)) {
        return 1;
    }
    const auto finish = reinterpret_cast<PFNGLFINISHPROC>(SDL_GL_GetProcAddress("glFinish"));
    const auto get_error = reinterpret_cast<PFNGLGETERRORPROC>(SDL_GL_GetProcAddress("glGetError"));
    const auto get_string = reinterpret_cast<PFNGLGETSTRINGPROC>(SDL_GL_GetProcAddress("glGetString"));
    pipeline.finish = finish;
    pipeline.get_error = get_error;
    bool ok = pipeline.finish != nullptr && pipeline.get_error != nullptr && get_string != nullptr &&
        pipeline.gfx.init(&pipeline.display, font_path) &&
        pipeline.renderer.init(&pipeline.display);
    if (ok) {
        const int frames = r36s::env_int("R36S_GLES_PROBE_BENCH_FRAMES", 60, 1, 10000);
        static const Workload workloads[] = {
            {.quads = 1000}, {.quads = 10000}, {.quads = 11000},
            {.layers = 1}, {.layers = 1, .scale = 100},
            {.layers = 1, .scale = 75}, {.layers = 1, .scale = 50},
            {.layers = 8}, {.layers = 8, .scale = 100},
            {.layers = 8, .scale = 75}, {.layers = 8, .scale = 50}
        };
        printf("pipeline: %s  %dx%d  frames=%d  warmup=16  glFinish, no swap\n",
               (const char *)get_string(GL_RENDERER), pipeline.display.width,
               pipeline.display.height, frames);
        for (size_t index = 0; index < SDL_arraysize(workloads); ++index) {
            if (!measure(&pipeline, &workloads[index], frames)) {
                ok = false;
            }
        }
    } else {
        fprintf(stderr, "pipeline: initialization failed\n");
    }
    return ok ? 0 : 1;
}
