#include "game.hpp"
#include "scene.hpp"
#include "r36s_game_loop.hpp"
#include "r36s_save.hpp"

#include <cstdio>

namespace {
void usage(const char *program)
{
    std::printf("usage: %s [--self-test|--help]\n"
                "R36S_FRAMES, R36S_SCREENSHOT, R36S_AUTOPLAY, R36S_AUDIO, R36S_FIXED_DELTA_MS\n"
                "R36S_DEBUG_STATE=title|harbor|help|play|pause|over|low|wreck|abyss|won|fx|sfx\n"
                "R36S_SAVE_DIR, R36S_DEEP_SALVAGE_MUSIC\n", program);
}
void sound_events(r36s::Audio &audio, const salvage::Events &events)
{
    if (events.pickups) {
        audio.play_tone(740, 0.12f, 0.22f);
        audio.play_tone(1110, 0.18f, 0.12f);
    }
    if (events.sonar) audio.play_tone(920, 0.42f, 0.12f);
    if (events.hit) {
        audio.play_noise(0.15f, 0.28f);
        audio.play_tone(130, 0.18f, 0.20f);
    }
    if (events.warning) {
        audio.play_tone(460, 0.28f, 0.17f);
        audio.play_tone(690, 0.16f, 0.11f);
    }
    if (events.departed || events.dropped) audio.play_tone(260, 0.22f, 0.14f);
    if (events.settled || events.upgraded) {
        audio.play_tone(440, 0.35f, 0.18f);
        audio.play_tone(660, 0.50f, 0.13f);
    }
}
}

int main(int argc, char **argv)
{
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument{argv[index]};
        if (argument == "--self-test") return salvage::game_self_test();
        if (argument == "--help" || argument == "-h") { usage(argv[0]); return 0; }
        std::fprintf(stderr, "unknown argument: %s\n", argv[index]);
        return 2;
    }
    const r36s::SdlSession sdl;
    if (!sdl) return 1;
    bool fullscreen = false;
#ifdef R36S_TARGET
    fullscreen = true;
#endif
    r36s::Display display;
    if (!display.open("深海打捞 · Deep Salvage", salvage::screen_width, salvage::screen_height, fullscreen)) return 1;
    r36s::Gfx gfx;
    const std::unique_ptr<char, decltype(&SDL_free)> base_path{SDL_GetBasePath(), SDL_free};
    const auto font_path = std::filesystem::path{base_path ? base_path.get() : "."} / "deep-font.bin";
    const char *font_override = r36s::env_string("R36S_FONT_PATH");
    if (!gfx.init(&display, font_override ? font_override : font_path.c_str())) return 1;
    const auto options = r36s::run_options();
    r36s::GameLoop loop(options, display);
    r36s::Sound music;
    r36s::Audio audio;
    const bool audio_ok = options.audio && audio.open();
    if (audio_ok) {
        std::printf("audio: %s\n", SDL_GetCurrentAudioDriver());
        if (!r36s::run_music(audio, "R36S_DEEP_SALVAGE_MUSIC", 0.27f, music)) return 1;
    }
    salvage::Game game;
    const auto save_path = r36s::save_path("r36s-deep-salvage.sav");
    // Bounded captures and unattended play always begin with an independent profile.
    if (options.persist_saves) game.profile = salvage::load_profile(save_path);
    if (options.debug_state) salvage::debug_state(game, options.debug_state);
    auto saved_profile = game.profile;
    bool save_ok = true;
    const auto persist = [&] {
        if (options.persist_saves && game.profile != saved_profile) {
            if (salvage::save_profile(save_path, game.profile)) saved_profile = game.profile;
            else {
                save_ok = false;
                game.notice = "存档写入失败，请检查存档目录";
                game.notice_time = 8;
                std::fprintf(stderr, "save failed: %s\n", save_path.c_str());
            }
        }
    };
    if (audio_ok && options.debug_state && std::string_view{options.debug_state} == "sfx") {
        salvage::Events events;
        events.pickups = 1;
        events.sonar = true;
        events.hit = true;
        sound_events(audio, events);
    }
    const auto result = loop.run([&](const r36s::Input &input, const r36s::Clock &clock, float delta) {
        const auto events = salvage::game_update(game, input, delta, options.autoplay);
        if (audio_ok) sound_events(audio, events);
        if (events.profile_changed) persist();
        salvage::scene_render(game, gfx, clock, options.autoplay);
        return game.quit;
    });
    persist();
    std::printf("deep-salvage: frames=%d dives=%d relics=%d credits=%d cargo=%d oxygen=%.1f state=%d\n",
                result.frames, game.profile.dives, game.profile.relics, game.profile.credits,
                game.cargo_weight, game.oxygen, std::to_underlying(game.state));
    return result.screenshot_ok && save_ok ? 0 : 1;
}
