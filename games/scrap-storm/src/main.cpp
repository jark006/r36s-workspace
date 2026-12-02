#include "game.hpp"
#include "r36s_game_loop.hpp"
#include "r36s_save.hpp"

#include <algorithm>
#include <cstdio>

namespace {

constexpr r36s::ScoreSignature signature{'S', 'C', 'R', 'P'};

class Effects {
public:
    explicit Effects(r36s::Audio &audio) : audio_(audio) {}

    void update(const scrap::Events &events, const scrap::Game &game, float delta)
    {
        metal_after_ = std::max(0.0f, metal_after_ - delta);
        collect_after_ = std::max(0.0f, collect_after_ - delta);
        if (events.pulse) {
            audio_.play_tone(92, 0.28f, 0.31f);
            audio_.play_noise(0.15f, 0.20f);
        }
        if (events.kills > 0 && metal_after_ == 0) {
            audio_.play_noise(0.065f, 0.19f);
            audio_.play_tone(185 + 18 * std::min(events.kills, 5), 0.08f, 0.14f);
            metal_after_ = 0.07f;
        }
        if (events.pickups > 0 && collect_after_ == 0) {
            audio_.play_tone(750 + 62 * (game.scrap % 5), 0.075f, 0.17f);
            collect_after_ = 0.065f;
        }
        if (events.upgrade) {
            audio_.play_tone(540, 0.19f, 0.19f);
            audio_.play_tone(810, 0.27f, 0.18f);
        }
        if (events.supplied) {
            audio_.play_tone(690, 0.13f, 0.16f);
            audio_.play_tone(1020, 0.22f, 0.16f);
        }
        if (events.blocked && barrier_after_ <= 0) {
            audio_.play_tone(320, 0.09f, 0.14f);
            barrier_after_ = 0.24f;
        }
        barrier_after_ = std::max(0.0f, barrier_after_ - delta);
        if (events.hit) {
            audio_.play_tone(113, 0.22f, 0.24f);
            audio_.play_noise(0.13f, 0.20f);
        }
        if (events.boss) {
            audio_.play_tone(70, 0.66f, 0.28f);
            audio_.play_tone(105, 0.52f, 0.17f);
        }
        if (events.advanced || events.ended) {
            audio_.play_tone(events.advanced ? 390.0f : 123.0f, 0.64f, 0.23f);
            audio_.play_tone(events.advanced ? 585.0f : 155.0f, 0.49f, 0.19f);
        }
    }

private:
    r36s::Audio &audio_;
    float metal_after_{};
    float collect_after_{};
    float barrier_after_{};
};

void usage(const char *program)
{
    std::printf("usage: %s [--self-test | --help]\n"
                "  R36S_DEBUG_STATE=title|help|play|pause|upgrade|boss|over|round|supply|edge|last-blade|wide-orbit\n"
                "  R36S_AUTOPLAY=1  R36S_FRAMES=N  R36S_FIXED_DELTA_MS=N\n"
                "  R36S_SCREENSHOT=frame.bmp  R36S_AUDIO=0\n", program);
}

} // namespace

int main(int argc, char **argv)
{
    if (argc > 1) {
        const std::string_view argument{argv[1]};
        if (argc == 2 && argument == "--self-test") {
            return scrap::self_test();
        }
        usage(argv[0]);
        return argc == 2 && (argument == "--help" || argument == "-h") ? 0 : 2;
    }

    const r36s::RunOptions options = r36s::run_options();
    scrap::Game game;
    if (options.persist_saves) {
        game.rng = static_cast<std::uint32_t>(SDL_GetPerformanceCounter()) | 1u;
    }
    const auto score_path = r36s::save_path("r36s-scrap-storm.sav");
    int saved_best = r36s::load_high_score(score_path, signature).value_or(0);
    game.best = saved_best;
    if (options.debug_state && !scrap::debug_state(game, options.debug_state)) {
        std::fprintf(stderr, "unknown debug state: %s\n", options.debug_state);
        return 2;
    }

    const r36s::SdlSession sdl;
    if (!sdl) {
        return 1;
    }
#ifdef R36S_TARGET
    constexpr bool fullscreen = true;
#else
    constexpr bool fullscreen = false;
#endif
    r36s::Display display;
    r36s::Gfx gfx;
    if (!display.open("废铁磁暴", scrap::width, scrap::height, fullscreen) ||
        !gfx.init(&display, nullptr)) {
        return 1;
    }
    r36s::Sound music;
    r36s::Audio audio;
    const bool audio_open = options.audio && audio.open();
    const bool music_playing = audio_open && r36s::run_music(audio, "R36S_SCRAP_STORM_MUSIC", 0.19f, music);
    Effects effects(audio);
    r36s::GameLoop loop(options, display);
    const auto result = loop.run([&](const r36s::Input &input, const r36s::Clock &clock, float delta) {
        const auto events = scrap::update(game, input, delta, options.autoplay);
        if (audio_open) {
            effects.update(events, game, delta);
        }
        if ((events.advanced || events.ended) && options.persist_saves && game.best > saved_best) {
            if (r36s::save_high_score(score_path, signature, game.best)) {
                saved_best = game.best;
            } else {
                std::fprintf(stderr, "could not save high score\n");
            }
        }
        scrap::render(game, gfx, clock, options.autoplay);
        return game.quit;
    });
    if (options.frames > 0 || options.autoplay) {
        std::printf("scrap-storm frames=%d round=%u time=%.2f wave=%d kills=%d scrap=%d level=%d "
                    "score=%d chassis=%.2f weapon=%.2f equipment=%.2f over=%d audio=%d music=%d\n",
                    result.frames, game.round, game.elapsed, game.wave, game.kills, game.scrap,
                    game.level, game.score, game.condition[scrap::index(scrap::Part::Chassis)],
                    game.condition[scrap::index(scrap::Part::Weapon)],
                    game.condition[scrap::index(scrap::Part::Equipment)],
                    game.screen == r36s::GameScreen::Over, audio_open, music_playing);
    }
    return result.screenshot_ok ? 0 : 1;
}
