#include "audio.hpp"
#include "game.hpp"
#include "hud.hpp"
#include "scene.hpp"

#include "r36s_save.hpp"

#include <cstdio>
#include <optional>
#include <string_view>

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
    Game game;
    game.phase = Phase::Play;
    start_site(game, 0, false);
    update(game, input, 0.10f);
    ok &= game.rover.x == 0 && game.rover.z == game.world->pad.z && game.camera.yaw < 0 &&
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
        const char *outcome = game.won ? "won" : "lost";
        printf("mission: %s | %d/%zu cells delivered | %d/%zu towers | %.2f s left | %d frames\n",
               outcome, game.delivered_total(), game.world ? game.world->towers().size() * game.world->site.cells_per_tower : 0,
               game.online_towers(), game.world ? game.world->towers().size() : 0,
               static_cast<double>(game.remaining), frames);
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

std::uint32_t world_id(const Game &game)
{
    return game.site_index >= 0 ? 1u + static_cast<std::uint32_t>(game.site_index)
                                : 1000u + static_cast<std::uint32_t>(game.endless_sector);
}

bool self_test(Scene &scene)
{
    if (!input_self_test() || !game_self_test()) {
        return false;
    }
    Game game;
    start_site(game, 0, false);
    scene.load(*game.world);
    scene.set_world_id(world_id(game));
    const auto renderer = r36s::vulkan_open(r36s::vulkan_library(), self_test_width, self_test_height,
                                            scene.geometry());
    const bool ok = renderer && scene.depth_self_test(*renderer) && scene.camera_self_test(*renderer, game) &&
                    scene.lamp_self_test(*renderer, game);
    printf("self-test: %s\n", ok ? "ok" : "failed");
    return ok;
}

bool run(Scene &scene, bool headless, int window_width, int window_height, const std::optional<bool> &resolution_override)
{
    Game game;
    const r36s::RunOptions options = r36s::run_options();
    const auto save_path = r36s::save_path("r36s-lunar-relay.sav");
    if (options.persist_saves) {
        game.profile = load_profile(save_path);
    }
    const auto scene_size = [&](bool half) {
        return std::pair{half ? window_width / 2 : window_width, half ? window_height / 2 : window_height};
    };
    bool half = resolution_override.value_or(!game.profile.full_resolution);
    auto [width, height] = scene_size(half);
    const int first = std::min(unlocked_sites(game.profile) - 1, site_count - 1);
    start_site(game, first, false);
    game.phase = Phase::Title;
    game.menu = {};
    if (options.debug_state) {
        debug_state(game, options.debug_state);
    }
    scene.load(*game.world);
    scene.set_world_id(world_id(game));
    auto renderer = r36s::vulkan_open(r36s::vulkan_library(), width, height, scene.geometry());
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
        if (!*sdl || !display.open(title, window_width, window_height, width, height) ||
            !hud.emplace(*display.renderer()).open()) {
            fprintf(stderr, "presentation: %s\n", SDL_GetError());
            return false;
        }
        input.emplace();
    }
    r36s::Sound music;
    r36s::Audio audio;
    const bool audio_ok = options.audio && audio.open();
    if (audio_ok) {
        printf("audio: %s\n", SDL_GetCurrentAudioDriver());
        if (!r36s::run_music(audio, "R36S_LUNAR_RELAY_MUSIC", 0.30f, music)) {
            fprintf(stderr, "audio: continuing without music\n");
        }
    }

    auto saved_profile = game.profile;
    bool save_ok = true;
    const auto persist = [&] {
        if (options.persist_saves && game.profile != saved_profile) {
            if (save_profile(save_path, game.profile)) {
                saved_profile = game.profile;
            } else {
                save_ok = false;
                fprintf(stderr, "save failed: %s\n", save_path.c_str());
            }
        }
    };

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
        const Events events = update_game(game, controls, delta);
        if (audio_ok) {
            sound_events(audio, events);
        }
        persist();
        if (game.quit_requested) {
            break;
        }
        if (const bool want_half = resolution_override.value_or(!game.profile.full_resolution); want_half != half) {
            half = want_half;
            std::tie(width, height) = scene_size(half);
            renderer.reset();
            renderer = r36s::vulkan_open(r36s::vulkan_library(), width, height, scene.geometry());
            if (!renderer) {
                fprintf(stderr, "vulkan: could not reopen at the new resolution\n");
                return false;
            }
            if (!headless && !display.resize(width, height)) {
                fprintf(stderr, "presentation: could not resize to %dx%d\n", width, height);
                return false;
            }
        }
        if (scene.world_id() != world_id(game)) {
            scene.load(*game.world);
            scene.set_world_id(world_id(game));
            renderer.reset();
            renderer = r36s::vulkan_open(r36s::vulkan_library(), width, height, scene.geometry());
            if (!renderer) {
                fprintf(stderr, "vulkan: could not reopen for the new site\n");
                return false;
            }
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
            hud->draw(game, frame_rate.fps(), pixels, width, height);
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
    persist();
    if (limit > 0 || options.autoplay) {
        timings.report(headless, game, frames);
        printf("profile: salvage=%d cleared=%u endless=%d\n", game.profile.salvage, game.profile.cleared,
               game.profile.endless_best);
    }
    return save_ok;
}

} // namespace

int main(int argc, char **argv)
{
    bool test = false;
    bool headless = false;
    std::optional<bool> resolution;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument{argv[index]};
        if (argument == "--self-test") {
            test = true;
        } else if (argument == "--headless") {
            headless = true;
        } else if (argument == "--full-res") {
            resolution = false;
        } else if (argument == "--half-res") {
            resolution = true;
        } else {
            printf("用法：%s [--self-test] [--headless] [--full-res | --half-res]\n", argv[0]);
            return argument == "--help" || argument == "-h" ? 0 : 2;
        }
    }
    Scene scene;
    return (test ? self_test(scene) : run(scene, headless, screen_width, screen_height, resolution)) ? 0 : 1;
}
