#include "scene.hpp"
#include "r36s_game_loop.hpp"
#include "r36s_save.hpp"

#include <cstdio>

namespace {

void sound(r36s::Audio &audio, workshop::Event event)
{
    using enum workshop::Event;
    switch (event) {
    case Click: audio.play_tone(440, 0.06f, 0.045f); break;
    case Found:
        audio.play_tone(587.33f, 0.19f, 0.09f);
        audio.play_tone(880, 0.23f, 0.055f);
        break;
    case Repaired:
    case Finish:
        audio.play_tone(392, 0.34f, 0.10f);
        audio.play_tone(523.25f, 0.42f, 0.078f);
        audio.play_tone(659.25f, 0.54f, 0.066f);
        if (event == Finish) {
            audio.play_tone(783.99f, 0.95f, 0.058f);
        }
        break;
    case None:
    case Checkpoint:
    case Save:
    case Exit:
        break;
    }
}

} // namespace

int main(int argc, char **argv)
{
    if (argc > 1) {
        const std::string_view argument{argv[1]};
        if (argc == 2 && argument == "--self-test") {
            return workshop::self_test();
        }
        std::printf("usage: %s [--self-test] [--help]\n"
                    "  R36S_DEBUG_STATE=title|play|lake|rail|orchard|harbor|cape|repair|wiring|tuning|map|journal|album|pause|voyage|broadcast|ending\n"
                    "  R36S_AUTOPLAY=1 drives all routes and completes the collection\n"
                    "  R36S_FRAMES and R36S_SCREENSHOT enable bounded captures\n"
                    "  R36S_AUDIO=0 disables music and sound effects\n", argv[0]);
        return argc == 2 && (argument == "--help" || argument == "-h") ? 0 : 2;
    }

    const r36s::SdlSession sdl;
    if (!sdl) {
        return 1;
    }
    const auto options = r36s::run_options();
    const auto path = r36s::save_path("r36s-coast-workshop.sav");
    auto saved = options.persist_saves ? workshop::load_progress(path) : std::nullopt;
    auto game = workshop::new_game(saved);
    if (options.debug_state && !workshop::debug_view(game, options.debug_state)) {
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
    if (!display.open("山海修理铺", workshop::width, workshop::height, fullscreen) || !gfx.init(&display, nullptr, 20)) {
        return 1;
    }
    r36s::Sound music;
    r36s::Sound station;
    r36s::Audio audio;
    const bool audio_ok = options.audio && audio.open();
    bool station_ready = false;
    if (audio_ok) {
        r36s::run_music(audio, "R36S_COAST_WORKSHOP_MUSIC", 0.37f, music);
        const std::unique_ptr<char, decltype(&SDL_free)> base{SDL_GetBasePath(), SDL_free};
        const auto radio_path = (base ? std::filesystem::path(base.get()) : std::filesystem::path(".")) / "radio.wav";
        station_ready = audio.load_wav(radio_path.c_str(), station);
        if (!station_ready) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "cannot load radio music: %s", radio_path.c_str());
        }
    }

    using enum workshop::Event;
    const auto save = [&] {
        if (!options.persist_saves) {
            return true;
        }
        if (saved != game.progress) {
            if (!workshop::save_progress(path, game.progress)) {
                game.save_failed = true;
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "cannot save Coast Workshop: %s", path.c_str());
                return false;
            }
            saved = game.progress;
        }
        game.save_failed = false;
        return true;
    };

    float elapsed = 0;
    bool broadcasting = false;
    workshop::Driver driver;
    r36s::GameLoop loop(options, display);
    const auto result = loop.run([&](const r36s::Input &input, const r36s::Clock &, float delta) {
        const auto event = workshop::update(game, options.autoplay ? driver.input(game, delta) : input, delta);
        if (audio_ok) {
            if (!broadcasting && station_ready && game.view != workshop::View::Title &&
                workshop::has(game.progress.repaired, workshop::radio_station)) {
                audio.flush();
                broadcasting = audio.play_sound(station, 0.35f, true);
            }
            sound(audio, event);
        }
        elapsed += delta;
        if (game.view != workshop::View::Title &&
            (event == Checkpoint || event == Repaired || event == Found || event == Finish ||
             event == Save || event == Exit || elapsed >= (game.save_failed ? 3 : 10))) {
            const bool written = save();
            elapsed = 0;
            if (event == Save && written) {
                workshop::announce(game, workshop::Notice::Saved);
            }
            if (event == Exit && written) {
                game.quit = true;
            }
        }
        workshop::render(game, gfx);
        return game.quit;
    });
    const bool saved_on_exit = game.view == workshop::View::Title || save();
    if (options.autoplay && driver.finished(game)) {
        std::puts("coast-workshop: all repairs, postcards, supply crates and rest stops complete");
    }
    return result.screenshot_ok && saved_on_exit ? 0 : 1;
}
