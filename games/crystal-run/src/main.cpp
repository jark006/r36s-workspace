#include "game.hpp"
#include "scene.hpp"
#include "r36s_game_loop.hpp"
#include "r36s_save.hpp"

#include <cstdio>
#include <cstring>

constexpr r36s::ScoreSignature score_signature{'R', '3', '6', 'S'};

static void play_hit(r36s::Audio &audio)
{
    audio.play_noise(0.10f, 0.55f);
    audio.play_tone(300.0f, 0.12f, 0.30f);
}

static void play_round_end(r36s::Audio &audio)
{
    audio.play_tone(220.0f, 0.45f, 0.35f);
    audio.play_tone(330.0f, 0.45f, 0.25f);
}

static void play_pickup(r36s::Audio &audio, int score)
{
    audio.play_tone(620.0f + static_cast<float>(score % 8) * 30.0f, 0.10f, 0.32f);
}

static void play_debug_audio(r36s::Audio &audio, std::string_view state)
{
    if (state == "fx") {
        for (const float pitch : {440.0f, 660.0f, 880.0f}) {
            audio.play_tone(pitch, 0.6f, 0.20f);
        }
    } else if (state == "sfx") {
        play_hit(audio);
        SDL_Delay(450);
        play_pickup(audio, 2);
        SDL_Delay(450);
        play_round_end(audio);
        SDL_Delay(600);
    }
}

static void usage(const char *program)
{
    printf("usage: %s [--self-test] [--help]\n"
           "  env R36S_FRAMES          exit after N frames\n"
           "  env R36S_SCREENSHOT       save the last frame as BMP\n"
           "  env R36S_AUTOPLAY=1       drive the game without input\n"
           "  env R36S_AUDIO=0          disable audio\n"
           "  env R36S_DEBUG_STATE      title|help|play|pause|over|fx|sfx\n"
           "  env R36S_CRYSTAL_RUN_MUSIC            background music WAV path\n",
           program);
}

int main(int argc, char **argv)
{
    for (int index = 1; index < argc; ++index) {
        if (std::string_view{argv[index]} == "--self-test") {
            return game_self_test();
        }
        if (std::string_view{argv[index]} == "--help" || std::string_view{argv[index]} == "-h") {
            usage(argv[0]);
            return 0;
        }
        fprintf(stderr, "unknown argument: %s\n", argv[index]);
        usage(argv[0]);
        return 2;
    }

    const r36s::SdlSession sdl;
    if (!sdl) {
        return 1;
    }

    bool fullscreen = false;
#ifdef R36S_TARGET
    fullscreen = true;
#endif

    r36s::Display display;
    if (!display.open("水晶猎手", SCREEN_WIDTH,
                           SCREEN_HEIGHT, fullscreen)) {
        return 1;
    }
    r36s::Gfx gfx;
    if (!gfx.init(&display, nullptr, 16)) {
        return 1;
    }
    const r36s::RunOptions options = r36s::run_options();
    r36s::GameLoop loop(options, display);
    r36s::Sound music;
    r36s::Audio audio;
    const bool audio_ok = options.audio && audio.open();

    Game game{};
    game.state = GameState::Title;
    const auto score_path = r36s::save_path("r36s-crystal-run.sav");
    int saved_best = r36s::load_high_score(score_path, score_signature).value_or(0);
    game.best = saved_best;
    const auto save_best = [&] {
        if (options.persist_saves && game.best > saved_best &&
            r36s::save_high_score(score_path, score_signature, game.best)) {
            saved_best = game.best;
        }
    };

    const char *debug_state = options.debug_state;
    if (debug_state) {
        game_debug_state(game, debug_state);
        if (audio_ok) {
            play_debug_audio(audio, debug_state);
        }
    }

    if (audio_ok && (debug_state == nullptr || std::string_view{debug_state} != "sfx")) {
        r36s::run_music(audio, "R36S_CRYSTAL_RUN_MUSIC", 0.22f, music);
    }

    const bool autoplay = options.autoplay;

    const auto result = loop.run([&](const r36s::Input &input, const r36s::Clock &clock, float delta) {
        const auto events = game_update(game, input, delta, autoplay);
        if (audio_ok) {
            if (events.player_hit) {
                play_hit(audio);
            }
            if (events.round_ended) {
                play_round_end(audio);
            }
            for (int score = game.score - events.crystals_collected; score < game.score;) {
                play_pickup(audio, ++score);
            }
        }
        if (events.round_ended) {
            save_best();
        }
        scene_render(game, gfx, clock, autoplay);
        return game.quit_requested;
    });

    save_best();

    return result.screenshot_ok ? 0 : 1;
}
