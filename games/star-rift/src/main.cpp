/*
 * r36s-star-rift entry point: window, audio, input loop and screenshot hooks.
 * Gameplay lives in game.cpp, all drawing in scene.cpp.
 */

#include "game.hpp"
#include "scene.hpp"
#include "r36s_game_loop.hpp"
#include "r36s_save.hpp"


#include <cstdio>
#include <cstdlib>
#include <cstring>

constexpr r36s::ScoreSignature score_signature{'S', 'T', 'A', 'R'};

static void play_effect(r36s::Audio &audio, GameEvent event)
{
    switch (event) {
    case GameEvent::Fired:
        audio.play_tone(1040.0f, 0.05f, 0.10f);
        audio.play_tone(1560.0f, 0.04f, 0.06f);
        break;
    case GameEvent::EnemyDestroyed:
        audio.play_noise(0.14f, 0.50f);
        audio.play_tone(340.0f, 0.10f, 0.22f);
        break;
    case GameEvent::WaveAdvanced:
        audio.play_tone(523.0f, 0.30f, 0.22f);
        audio.play_tone(659.0f, 0.30f, 0.20f);
        audio.play_tone(784.0f, 0.36f, 0.18f);
        break;
    case GameEvent::PlayerHit:
        audio.play_noise(0.22f, 0.60f);
        audio.play_tone(190.0f, 0.24f, 0.30f);
        break;
    case GameEvent::RoundEnded:
        audio.play_tone(220.0f, 0.5f, 0.32f);
        audio.play_tone(165.0f, 0.6f, 0.28f);
        break;
    }
}

static void usage(const char *program)
{
    printf("usage: %s [--self-test] [--help]\n"
           "  env R36S_FRAMES          exit after N frames\n"
           "  env R36S_SCREENSHOT      save the last frame as BMP\n"
           "  env R36S_AUTOPLAY=1      drive the game without input\n"
           "  env R36S_AUDIO=0         disable audio\n"
           "  env R36S_DEBUG_STATE     title|help|play|pause|over|fx|sfx\n"
           "  env R36S_STAR_RIFT_MUSIC           background music WAV path\n"
           "  env R36S_STAR_RIFT_RENDER_SCALE    3D resolution percent (25-100, default 100)\n"
           "  env R36S_FIXED_DELTA_MS  force a fixed simulation step\n",
           program);
}

static void debug_scenario(Game *game, const char *name, r36s::Audio *audio,
                           bool audio_ok)
{
    if (std::string_view{name} == "help") {
        game->menu.show_help();
    } else if (std::string_view{name} == "play") {
        game_start_round(game);
    } else if (std::string_view{name} == "pause") {
        game_start_round(game);
        game->state = GameState::Pause;
    } else if (std::string_view{name} == "over") {
        game_start_round(game);
        game->score = 120;
        game->wave = 3;
        game->lives = 0;
        game->state = GameState::Over;
        if (game->score > game->best) {
            game->best = game->score;
        }
    } else if (std::string_view{name} == "fx") {
        game_start_round(game);
        game->score = 180;
        game->wave = 3;
        game->spawn_timer = 1000.0f;
        game_debug_enemy(game, r36s::Vec3{-3.0f, 0.9f, -18.0f});
        game_debug_enemy(game, r36s::Vec3{2.4f, -0.7f, -30.0f});
        game_debug_enemy(game, r36s::Vec3{-4.4f, 1.9f, -42.0f});
        game_debug_enemy(game, r36s::Vec3{1.2f, 2.2f, -52.0f});
        game->invulnerable = 0.0f;
        game_debug_burst(game, r36s::Vec3{0.0f, -0.8f, -5.0f}, 36,
                         r36s::Color{1.0f, 0.62f, 0.24f, 1.0f});
        game_debug_burst(game, r36s::Vec3{-3.0f, 0.9f, -18.0f}, 24,
                         r36s::Color{0.95f, 0.30f, 0.28f, 1.0f});
        game->shake_time = 0.35f;
        if (audio_ok) {
            audio->play_noise(0.18f, 0.50f);
            audio->play_tone(523.0f, 0.30f, 0.20f);
            audio->play_tone(784.0f, 0.30f, 0.18f);
        }
    } else if (std::string_view{name} == "sfx") {
        game_start_round(game);
        if (audio_ok) {
            audio->play_tone(1040.0f, 0.05f, 0.12f);
            SDL_Delay(300);
            audio->play_noise(0.14f, 0.55f);
            audio->play_tone(340.0f, 0.12f, 0.25f);
            SDL_Delay(500);
            audio->play_noise(0.22f, 0.60f);
            audio->play_tone(190.0f, 0.24f, 0.30f);
            SDL_Delay(600);
        }
    }
}

int main(int argc, char **argv)
{
    for (int index = 1; index < argc; ++index) {
        if (std::string_view{argv[index]} == "--self-test") {
            const int failures = game_self_test();
            printf("self-test: %s\n", failures == 0 ? "ok" : "failed");
            return failures == 0 ? 0 : 1;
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
    if (!display.open("星舰突击", SCREEN_WIDTH,
                           SCREEN_HEIGHT, fullscreen)) {
        return 1;
    }
    r36s::Gfx gfx;
    if (!gfx.init(&display, nullptr, 16)) {
        return 1;
    }
    Scene scene;
    const int render_scale = r36s::env_int("R36S_STAR_RIFT_RENDER_SCALE", 100, 25, 100);
    if (!scene.init(display, render_scale)) {
        fprintf(stderr, "3D scene initialization failed\n");
        return 1;
    }
    const r36s::RunOptions options = r36s::run_options();
    r36s::GameLoop loop(options, display);
    r36s::Sound music;
    r36s::Audio audio;
    const bool audio_ok = options.audio && audio.open();

    Game game;
    const auto seed = options.persist_saves ? static_cast<std::uint32_t>(SDL_GetPerformanceCounter())
                                            : 0x9E3779B9u;
    game_init(game, seed);
    const auto score_path = r36s::save_path("r36s-star-rift.sav");
    int saved_best = r36s::load_high_score(score_path, score_signature, 100000000).value_or(0);
    game.best = saved_best;
    const auto save_best = [&] {
        if (options.persist_saves && game.best > saved_best &&
            r36s::save_high_score(score_path, score_signature, game.best)) {
            saved_best = game.best;
        }
    };
    const char *debug_state = options.debug_state;
    if (debug_state != nullptr) {
        /* Debug scenarios fabricate scores; never let them reach the save. */
        debug_scenario(&game, debug_state, &audio, audio_ok);
    }

    if (audio_ok && (debug_state == nullptr || std::string_view{debug_state} != "sfx")) {
        r36s::run_music(audio, "R36S_STAR_RIFT_MUSIC", 0.20f, music);
    }

    game.autoplay = options.autoplay;

    const auto result = loop.run([&](const r36s::Input &input, const r36s::Clock &clock, float delta) {
        const auto events = game_update(game, input, delta);
        for (const auto event : events.values()) {
            if (event == GameEvent::RoundEnded) {
                save_best();
            }
            if (audio_ok) {
                play_effect(audio, event);
            }
        }
        scene.render(game, gfx, clock, delta);
        return game.quit_requested;
    });

    if (game.autoplay) {
        fprintf(stderr, "autoplay: score=%d lives=%d wave=%d frames=%d\n",
                game.score, game.lives, game.wave, result.frames);
    }
    save_best();

    return result.screenshot_ok ? 0 : 1;
}
