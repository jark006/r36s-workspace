#include "game.hpp"
#include "hud.hpp"
#include "scene.hpp"

#include <cstdio>
#include <optional>

namespace {

using namespace lunar;

constexpr int warmup = 8;

class ViewKeys {
public:
    void handle_event(const SDL_Event &event)
    {
        if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
            down_.fill(false);
        } else if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) {
            constexpr std::array keys{SDLK_j, SDLK_l, SDLK_i, SDLK_k};
            for (std::size_t index = 0; index < keys.size(); ++index) {
                if (event.key.keysym.sym == keys[index]) {
                    down_[index] = event.type == SDL_KEYDOWN;
                }
            }
        }
    }

    void apply(r36s::Input &input) const
    {
        if (down_[0] || down_[1]) {
            input.look_x = static_cast<float>(down_[1]) - static_cast<float>(down_[0]);
        }
        if (down_[2] || down_[3]) {
            input.look_y = static_cast<float>(down_[3]) - static_cast<float>(down_[2]);
        }
    }

private:
    std::array<bool, 4> down_{};
};

bool input_self_test()
{
    const r36s::SdlSession sdl{SDL_INIT_JOYSTICK};
    struct VirtualPad {
        int index{SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 4, 17, 0)};
        ~VirtualPad() { if (index >= 0) { SDL_JoystickDetachVirtual(index); } }
    } pad;
    if (!sdl || pad.index < 0) {
        fprintf(stderr, "input self-test: virtual pad unavailable: %s\n", SDL_GetError());
        return false;
    }
    r36s::InputDevice device{pad.index};
    const auto axis = [&device, &pad](Uint8 index, Sint16 value) {
        SDL_Event event{.type = SDL_JOYAXISMOTION};
        event.jaxis.which = SDL_JoystickGetDeviceInstanceID(pad.index);
        event.jaxis.axis = index;
        event.jaxis.value = value;
        device.handle_event(event);
    };
    axis(2, 32767);
    axis(3, -32768);
    r36s::Input input = device.end_frame();
    bool ok = input.look_x == 1 && input.look_y == -1 && input.move_x == 0 && input.move_y == 0;
    Game game{.phase = Phase::Play};
    update(game, input, 0.10f);
    ok &= game.rover.x == 0 && game.rover.z == lunar::pad.z && game.camera.yaw < 0 &&
          game.camera.pitch < Camera{}.pitch;
    axis(0, 32767);
    axis(1, -32768);
    axis(2, 2000);
    axis(3, -2000);
    input = device.end_frame();
    ok &= input.move_x == 1 && input.move_y == -1 && input.look_x == 0 && input.look_y == 0;

    ViewKeys keys;
    SDL_Event event{.type = SDL_KEYDOWN};
    event.key.keysym.sym = SDLK_l;
    keys.handle_event(event);
    event.key.keysym.sym = SDLK_i;
    keys.handle_event(event);
    input = {};
    keys.apply(input);
    ok &= input.look_x == 1 && input.look_y == -1;
    event.type = SDL_KEYUP;
    event.key.keysym.sym = SDLK_l;
    keys.handle_event(event);
    input = {};
    keys.apply(input);
    ok &= input.look_x == 0 && input.look_y == -1;
    event.type = SDL_WINDOWEVENT;
    event.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    keys.handle_event(event);
    input = {};
    keys.apply(input);
    ok &= input.look_x == 0 && input.look_y == 0;
    if (!ok) {
        fprintf(stderr, "input self-test: stick mapping, deadzone or view keys failed\n");
    }
    return ok;
}

class FrameRate {
public:
    void presented(Uint64 now)
    {
        if (window_start_ == 0) {
            window_start_ = now;
            return;
        }
        const Uint64 elapsed = now - window_start_;
        ++frames_;
        if (elapsed != 0 && (fps_ == 0 || elapsed >= frequency_ / 3)) {
            fps_ = static_cast<double>(frames_) * static_cast<double>(frequency_) /
                static_cast<double>(elapsed);
            window_start_ = now;
            frames_ = 0;
        }
    }

    double fps() const { return fps_; }

private:
    Uint64 frequency_{SDL_GetPerformanceFrequency()};
    Uint64 window_start_{};
    unsigned frames_{};
    double fps_{};
};

struct Timings {
    Uint64 render{};
    Uint64 upload{};
    Uint64 present{};
    int measured{};

    void report(bool headless, const Game &game, int frames) const
    {
        const char *outcome = "active";
        if (game.phase == Phase::Won) {
            outcome = "won";
        } else if (game.phase == Phase::Lost) {
            outcome = "lost";
        }
        printf("mission: %s | %d/%zu cells | %.2f s left | %d frames\n",
               outcome, game.count(), cells.size(), static_cast<double>(game.remaining), frames);
        if (measured == 0) {
            return;
        }
        const double ms = 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency()) / measured;
        printf("vulkan: %d measured frames, %.3f ms scene + submit + fence + readback\n",
               measured, static_cast<double>(render) * ms);
        if (!headless) {
            printf("presentation: %.3f ms upload + HUD, %.3f ms present\n",
                   static_cast<double>(upload) * ms, static_cast<double>(present) * ms);
        }
    }
};

bool self_test(Scene &scene)
{
    if (!input_self_test() || !game_self_test()) {
        return false;
    }
    const auto renderer = r36s::vulkan_open(r36s::vulkan_library(), self_test_width, self_test_height,
                                            scene.geometry());
    const bool ok = renderer && scene.depth_self_test(*renderer) && scene.camera_self_test(*renderer);
    printf("self-test: %s\n", ok ? "ok" : "failed");
    return ok;
}

bool run(Scene &scene, bool headless, int width, int height)
{
    const auto renderer = r36s::vulkan_open(r36s::vulkan_library(), width, height, scene.geometry());
    if (!renderer) {
        return false;
    }
    std::optional<r36s::SdlSession> sdl;
    std::optional<r36s::InputDevice> input;
    r36s::VulkanDisplay display;
    std::optional<Hud> hud;
    ViewKeys view_keys;
    if (!headless) {
        sdl.emplace(SDL_INIT_VIDEO);
        if (!*sdl || !display.open(title, screen_width, screen_height, width, height) ||
            !hud.emplace(*display.renderer()).open()) {
            fprintf(stderr, "presentation: %s\n", SDL_GetError());
            return false;
        }
        input.emplace();
    }

    Game game;
    const r36s::RunOptions options = r36s::run_options();
    if (options.debug_state) {
        debug_state(game, options.debug_state);
    }
    const int limit = headless && options.frames == 0 ? 1 : options.frames;
    const int skip = limit > warmup || limit == 0 ? warmup : 0;
    r36s::Clock clock;
    Timings timings;
    FrameRate frame_rate;
    int frames = 0;
    while (limit == 0 || frames < limit) {
        r36s::Input controls;
        if (!headless) {
            SDL_Event event;
            bool quit = false;
            while (SDL_PollEvent(&event)) {
                quit |= event.type == SDL_QUIT;
                input->handle_event(event);
                view_keys.handle_event(event);
            }
            controls = input->end_frame();
            view_keys.apply(controls);
            if (quit || controls.pressed[r36s::Action::Quit]) {
                break;
            }
        }
        if (options.autoplay) {
            controls = autopilot(game);
        }

        const float delta = r36s::run_delta(options, clock);
        update(game, controls, delta);
        if (game.quit_requested) {
            break;
        }
        const Uint64 start = SDL_GetPerformanceCounter();
        const auto *pixels = r36s::vulkan_draw(*renderer, scene.frame(game));
        const Uint64 rendered = SDL_GetPerformanceCounter();
        if (!pixels) {
            fprintf(stderr, "vulkan: could not draw frame %d\n", frames + 1);
            return false;
        }
        const char *capture = frames + 1 == limit ? options.screenshot : nullptr;
        Uint64 upload = 0;
        Uint64 present = 0;
        if (!headless) {
            if (!display.upload(pixels)) {
                fprintf(stderr, "presentation: %s\n", SDL_GetError());
                return false;
            }
            hud->draw(game, frame_rate.fps());
            upload = SDL_GetPerformanceCounter() - rendered;
            if (capture && !display.capture(capture)) {
                fprintf(stderr, "screenshot: %s\n", SDL_GetError());
                return false;
            }
            const Uint64 present_start = SDL_GetPerformanceCounter();
            display.present();
            const Uint64 presented = SDL_GetPerformanceCounter();
            present = presented - present_start;
            frame_rate.presented(presented);
        } else if (capture && !r36s::vulkan_capture_rgba(pixels, width, height, capture)) {
            fprintf(stderr, "screenshot: %s\n", SDL_GetError());
            return false;
        }
        if (frames >= skip) {
            timings.render += rendered - start;
            timings.upload += upload;
            timings.present += present;
            ++timings.measured;
        }
        ++frames;
    }
    if (limit > 0 || options.autoplay) {
        timings.report(headless, game, frames);
    }
    return true;
}

} // namespace

int main(int argc, char **argv)
{
    bool test = false;
    bool headless = false;
    bool half = false;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument{argv[index]};
        if (argument == "--self-test") {
            test = true;
        } else if (argument == "--headless") {
            headless = true;
        } else if (argument == "--full-res") {
            half = false;
        } else if (argument == "--half-res") {
            half = true;
        } else {
            printf("用法：%s [--self-test] [--headless] [--full-res | --half-res]\n", argv[0]);
            return argument == "--help" || argument == "-h" ? 0 : 2;
        }
    }
    Scene scene;
    const int width = half ? screen_width / 2 : screen_width;
    const int height = half ? screen_height / 2 : screen_height;
    return (test ? self_test(scene) : run(scene, headless, width, height)) ? 0 : 1;
}
