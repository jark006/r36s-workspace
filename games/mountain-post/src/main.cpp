#include "game.hpp"
#include "scene.hpp"
#include "r36s_game_loop.hpp"
#include "r36s_save.hpp"

#include <cstdio>

namespace {

void usage(const char *program)
{
    std::printf("usage: %s [--self-test] [--help]\n"
                "  R36S_DEBUG_STATE=title|play|slope|bridge|satchel|reply|pause|over\n"
                "  R36S_AUTOPLAY=1 navigates the whole mail route\n"
                "  R36S_FRAMES and R36S_SCREENSHOT enable bounded captures\n"
                "  R36S_AUDIO=0 disables the music and sound effects\n", program);
}

void sound(r36s::Audio &audio, post::Event event)
{
    switch (event) {
    case post::Event::Page:
        audio.play_tone(392, 0.07f, 0.065f);
        break;
    case post::Event::Delivery:
        audio.play_tone(523.25f, 0.36f, 0.13f);
        audio.play_tone(783.99f, 0.26f, 0.085f);
        break;
    case post::Event::Finish:
        audio.play_tone(392, 0.85f, 0.10f);
        audio.play_tone(523.25f, 0.82f, 0.10f);
        audio.play_tone(659.25f, 0.64f, 0.09f);
        break;
    case post::Event::None:
    case post::Event::Restart:
        break;
    }
}

} // namespace

int main(int argc, char **argv)
{
    if (argc > 1) {
        const std::string_view argument{argv[1]};
        if (argc == 2 && argument == "--self-test") {
            return post::self_test();
        }
        usage(argv[0]);
        return argc == 2 && (argument == "--help" || argument == "-h") ? 0 : 2;
    }

    const r36s::SdlSession sdl;
    if (!sdl) {
        return 1;
    }
    const auto options = r36s::run_options();
    const auto path = r36s::save_path("r36s-mountain-post.sav");
    auto saved = options.persist_saves ? post::load_progress(path) : post::Progress{};
    auto game = post::new_game(saved);
    if (options.debug_state && !post::debug_view(game, options.debug_state)) {
        std::fprintf(stderr, "unknown debug state: %s\n", options.debug_state);
        return 2;
    }

#ifdef R36S_TARGET
    constexpr bool fullscreen = true;
#else
    constexpr bool fullscreen = false;
#endif
    r36s::Display display;
    r36s::Gfx gfx;
    if (!display.open("山间邮局", post::width, post::height, fullscreen) ||
        !gfx.init(&display, nullptr, 22)) {
        return 1;
    }

    r36s::Sound music;
    r36s::Audio audio;
    const bool audio_ok = options.audio && audio.open();
    if (audio_ok) {
        r36s::run_music(audio, "R36S_MOUNTAIN_POST_MUSIC", 0.33f, music);
    }
    const auto save = [&] {
        if (options.persist_saves && saved != game.progress) {
            if (post::save_progress(path, game.progress)) {
                saved = game.progress;
                game.save_failed = false;
            } else {
                game.save_failed = true;
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "cannot save Mountain Post: %s", path.c_str());
            }
        }
    };
    float retry = 0;
    r36s::GameLoop loop(options, display);
    const auto result = loop.run([&](const r36s::Input &input, const r36s::Clock &, float delta) {
        const auto event = post::update(game, options.autoplay ? post::autoplay(game) : input, delta);
        if (audio_ok) {
            sound(audio, event);
        }
        retry -= delta;
        if (event == post::Event::Delivery || event == post::Event::Finish ||
            event == post::Event::Restart || (game.save_failed && retry <= 0)) {
            save();
            retry = 3;
        }
        post::render(game, gfx);
        return game.quit;
    });
    save();
    if (options.autoplay && game.progress.finished) {
        std::puts("mountain-post: all four letters delivered, post office lit");
    }
    return result.screenshot_ok ? 0 : 1;
}
