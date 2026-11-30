#include "r36s_vulkan.hpp"
#include "r36s_runtime.hpp"

#include <charconv>
#include <optional>
#include <cstdio>

constexpr int WIDTH = 640;
constexpr int HEIGHT = 480;
constexpr int WARMUP = 8;

static bool verify_pixels(const uint8_t *pixels, int width, int height)
{
    const uint8_t *top = pixels + (size_t)(height / 4 * width + width / 2) * 4;
    const uint8_t *bottom = pixels + (size_t)(height * 3 / 4 * width + width / 2) * 4;
    return pixels[0] >= 9 && pixels[0] <= 11 && pixels[1] >= 14 && pixels[1] <= 16 &&
           pixels[2] >= 25 && pixels[2] <= 27 && pixels[3] == 255 &&
           top[0] > 190 && top[1] > 80 && top[2] > 30 && top[3] == 255 &&
           bottom[0] < 115 && bottom[1] > 180 && bottom[2] > 100 && bottom[3] == 255;
}

static bool poll_quit(r36s::InputDevice &input)
{
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) {
            return true;
        }
        input.handle_event(event);
    }
    return input.end_frame().pressed[r36s::Action::Quit];
}

static bool run(r36s::VulkanOffscreen &vk, r36s::VulkanDisplay &output, int width, int height,
                bool headless, bool self_test, const r36s::RunOptions *options)
{
    std::optional<r36s::InputDevice> input;
    if (!headless) {
        input.emplace();
    }
    const int limit = self_test ? 1 : headless && options->frames == 0 ? 1 : options->frames;
    const int warmup = limit > WARMUP || limit == 0 ? WARMUP : 0;
    Uint64 render_ticks = 0;
    Uint64 sdl_draw_ticks = 0;
    Uint64 sdl_present_ticks = 0;
    int frames = 0;
    bool ok = true;
    while ((limit == 0 || frames < limit) && (!input || !poll_quit(*input))) {
        const Uint64 start = SDL_GetPerformanceCounter();
        const uint8_t *pixels = r36s::vulkan_draw(vk);
        const Uint64 rendered = SDL_GetPerformanceCounter();
        if (pixels == nullptr || ((frames == 0 || frames + 1 == limit) &&
                               !verify_pixels(pixels, width, height))) {
            fprintf(stderr, "vulkan: pixel verification failed\n");
            ok = false;
            break;
        }

        if (!headless &&
            !output.upload(pixels)) {
            fprintf(stderr, "presentation: %s\n", SDL_GetError());
            ok = false;
            break;
        }
        if (!headless) {
            const Uint64 submitted = SDL_GetPerformanceCounter();
            if (frames + 1 == limit && options->screenshot != nullptr &&
                !output.capture(options->screenshot)) {
                fprintf(stderr, "screenshot: %s\n", SDL_GetError());
                ok = false;
                break;
            }
            const Uint64 start_present = SDL_GetPerformanceCounter();
            output.present();
            if (frames >= warmup) {
                sdl_draw_ticks += submitted - rendered;
                sdl_present_ticks += SDL_GetPerformanceCounter() - start_present;
            }
        } else if (!self_test && frames + 1 == limit && options->screenshot != nullptr &&
                   !r36s::vulkan_capture_rgba(pixels, width, height, options->screenshot)) {
            fprintf(stderr, "screenshot: %s\n", SDL_GetError());
            ok = false;
            break;
        }
        if (frames >= warmup) {
            render_ticks += rendered - start;
        }
        ++frames;
    }
    if (self_test) {
        printf("self-test: %s\n", ok ? "ok" : "failed");
    } else if (frames > warmup) {
        const double ms_per_tick = 1000.0 / (double)SDL_GetPerformanceFrequency();
        const int measured = frames - warmup;
        printf("vulkan: %d frames, %.3f ms draw + fence + readback\n",
               measured, static_cast<double>(render_ticks) * ms_per_tick / measured);
        if (!headless) {
            printf("presentation: %.3f ms SDL texture update + draw, %.3f ms SDL present\n",
                   static_cast<double>(sdl_draw_ticks) * ms_per_tick / measured,
                   static_cast<double>(sdl_present_ticks) * ms_per_tick / measured);
        }
    }
    return ok;
}

static bool run_probe(const char *library, int width, int height, bool prefer_coherent,
                      bool headless, bool self_test)
{
    const auto vk = r36s::vulkan_open(library, width, height, prefer_coherent);
    if (vk == nullptr) {
        return false;
    }
    std::optional<r36s::SdlSession> sdl;
    if (!headless) {
        sdl.emplace(SDL_INIT_VIDEO);
    }
    r36s::VulkanDisplay output;
    if (!headless && (!*sdl || !output.open("R36S Vulkan Test", WIDTH, HEIGHT, width, height))) {
        fprintf(stderr, "presentation: %s\n", SDL_GetError());
        return false;
    }
    const r36s::RunOptions options = r36s::run_options();
    return run(*vk, output, width, height, headless, self_test, &options);
}

int main(int argc, char **argv)
{
    bool self_test = false;
    bool headless = false;
    bool half = false;
    bool prefer_coherent = false;
    int repetitions = 1;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view{argv[i]} == "--self-test") {
            self_test = true;
            headless = true;
        } else if (std::string_view{argv[i]} == "--headless") {
            headless = true;
        } else if (std::string_view{argv[i]} == "--half") {
            half = true;
        } else if (std::string_view{argv[i]} == "--coherent") {
            prefer_coherent = true;
        } else if (std::string_view{argv[i]} == "--reopen" && i + 1 < argc) {
            const std::string_view count{argv[++i]};
            const auto end = count.data() + count.size();
            const auto [ptr, ec] = std::from_chars(count.data(), end, repetitions);
            if (ec != std::errc{} || ptr != end || repetitions < 1) {
                fprintf(stderr, "vulkan: --reopen requires a positive count\n");
                return 2;
            }
            self_test = true;
            headless = true;
        } else {
            printf("Usage: %s [--headless] [--half] [--coherent] [--self-test] [--reopen COUNT]\n", argv[0]);
            return std::string_view{argv[i]} == "--help" || std::string_view{argv[i]} == "-h" ? 0 : 2;
        }
    }
    const char *library = r36s::vulkan_library();
    const int width = half ? WIDTH / 2 : WIDTH;
    const int height = half ? HEIGHT / 2 : HEIGHT;
    for (int iteration = 0; iteration < repetitions; ++iteration) {
        if (!run_probe(library, width, height, prefer_coherent, headless, self_test)) {
            return 1;
        }
    }
    return 0;
}
