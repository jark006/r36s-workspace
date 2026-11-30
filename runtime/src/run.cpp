#include "r36s_game_loop.hpp"

#include <cstdio>
#include <cstring>

namespace r36s {

RunOptions run_options()
{
    RunOptions options{};
    options.frames = env_int("R36S_FRAMES", 0, 0, 600000);
    options.fixed_delta_ms = env_int("R36S_FIXED_DELTA_MS", 0, 0, 250);
    options.autoplay = env_flag("R36S_AUTOPLAY");
    const auto *audio = env_string("R36S_AUDIO");
    options.audio = !audio || std::string_view{audio} != "0";
    options.screenshot = env_string("R36S_SCREENSHOT");
    options.debug_state = env_string("R36S_DEBUG_STATE");
    options.persist_saves = options.frames == 0 && !options.autoplay && !options.debug_state;
    return options;
}

float run_delta(const RunOptions &options, Clock &clock)
{
    const float elapsed = static_cast<float>(clock.tick());
    return options.fixed_delta_ms > 0 ? static_cast<float>(options.fixed_delta_ms) / 1000.0f : elapsed;
}

static bool readable_file(const char *path)
{
    SDL_RWops *file = SDL_RWFromFile(path, "rb");
    if (file == nullptr) {
        return false;
    }
    SDL_RWclose(file);
    return true;
}

static const char *music_path(const char *variable, char path[4096])
{
    const char *override = env_string(variable);
    if (override != nullptr) {
        return override;
    }
    char *base = SDL_GetBasePath();
    const char *directories[] = {base, ""};
    const char *files[] = {"music.wav", "assets/music.wav"};
    for (size_t index = 0; index < SDL_arraysize(directories); ++index) {
        if (directories[index] == nullptr) {
            continue;
        }
        for (size_t file = 0; file < SDL_arraysize(files); ++file) {
            const int length = snprintf(path, 4096, "%s%s", directories[index], files[file]);
            if (length > 0 && length < 4096 && readable_file(path)) {
                SDL_free(base);
                return path;
            }
        }
    }
    SDL_free(base);
    return nullptr;
}

bool run_music(Audio &audio, const char *variable, float volume,
                    Sound &sound)
{
    char buffer[4096];
    const char *path = music_path(variable, buffer);
    if (path == nullptr || !audio.load_wav(path, sound)) {
        fprintf(stderr, "music: could not load %s\n", path != nullptr ? path : "music.wav");
        return false;
    }
    if (!audio.play_sound(sound, volume, true)) {
        fprintf(stderr, "music: could not start %s\n", path);
        return false;
    }
    return true;
}

SdlSession::SdlSession(Uint32 flags) : initialized_(SDL_Init(flags) == 0)
{
    if (!initialized_) {
        fprintf(stderr, "SDL initialization failed: %s\n", SDL_GetError());
    }
}

SdlSession::~SdlSession()
{
    if (initialized_) {
        SDL_Quit();
    }
}

GameLoop::GameLoop(const RunOptions &options, const Display &display)
    : options_(options), display_(display)
{
}

bool GameLoop::poll_quit()
{
    bool quit = false;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        quit |= event.type == SDL_QUIT;
        input_.handle_event(event);
    }
    return quit;
}

} // namespace r36s
