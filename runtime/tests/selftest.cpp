#include "r36s_runtime.hpp"
#include "r36s_menu.hpp"
#include "font.hpp"
#include "r36s_save.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

static int failures = 0;

static void check(bool condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "selftest: FAILED %s\n", message);
        ++failures;
    }
}

static void test_environment()
{
    SDL_setenv("R36S_TEST_INT", "42", 1);
    SDL_setenv("R36S_TEST_BAD", "not-a-number", 1);
    SDL_setenv("R36S_TEST_FLAG", "1", 1);
    check(r36s::env_int("R36S_TEST_INT", 0, 0, 100) == 42, "env_int value");
    check(r36s::env_int("R36S_TEST_INT", 7, 0, 10) == 7, "env_int range fallback");
    check(r36s::env_int("R36S_TEST_BAD", 9, 0, 100) == 9, "env_int parse fallback");
    check(r36s::env_int("R36S_TEST_MISSING", 3, 0, 100) == 3, "env_int missing");
    check(r36s::env_flag("R36S_TEST_FLAG"), "env_flag on");
    SDL_setenv("R36S_TEST_FLAG", "0", 1);
    check(!r36s::env_flag("R36S_TEST_FLAG"), "env_flag off");
    check(r36s::env_string("R36S_TEST_MISSING") == nullptr, "env_string missing");
}

static void test_save()
{
    constexpr char payload[] = "r36s-runtime-save-test";
    const auto bytes = std::as_bytes(std::span{payload});
    const std::filesystem::path path{"r36s-runtime-selftest.bin"};
    check(r36s::save_write_at(path, bytes), "save write at");
    std::array<std::byte, 64> buffer{};
    check(r36s::save_read_at(path, buffer) == bytes.size(), "save read at");
    check(std::ranges::equal(std::span{buffer}.first(bytes.size()), bytes), "save content");
    check(!r36s::save_read_at(path, std::span{buffer}.first<4>()), "save read capacity");
    std::filesystem::remove(path);
    check(!r36s::save_read_at(path, buffer), "save missing");

    char directory[] = "r36s-test-save.XXXXXX";
    if (mkdtemp(directory) == nullptr) {
        check(false, "create test save directory");
        return;
    }
    check(SDL_setenv("R36S_SAVE_DIR", directory, 1) == 0, "set save directory");
    const auto score_path = r36s::save_path("save.bin");
    check(score_path == std::filesystem::path{directory} / "save.bin", "save override path");
    constexpr r36s::ScoreSignature magic{'S', 'T', 'A', 'R'};
    // Independent v1 fixture with a nontrivial little-endian score.
    const std::array<unsigned char, 12> legacy{'S', 'T', 'A', 'R', 1, 0, 0, 0, 0x34, 0x12, 0, 0};
    check(r36s::save_write_at(score_path, std::as_bytes(std::span{legacy})), "legacy save fixture");
    check(r36s::load_high_score(score_path, magic) == 0x1234, "legacy score read");
    check(!r36s::load_high_score(score_path, magic, 100), "score maximum");
    check(r36s::save_high_score(score_path, magic, 0x1234), "write v1 score");
    check(r36s::save_read_at(score_path, buffer) == legacy.size() &&
          std::ranges::equal(std::span{buffer}.first(legacy.size()), std::as_bytes(std::span{legacy})),
          "preserve v1 save bytes");
    SDL_setenv("R36S_SAVE_DIR", "", 1);
    std::filesystem::remove(score_path);
    std::filesystem::remove(directory);
}

static void test_run_options()
{
    SDL_setenv("R36S_FRAMES", "", 1);
    r36s::RunOptions options = r36s::run_options();
    check(options.frames == 0, "default frame limit");
    SDL_setenv("R36S_FRAMES", "5", 1);
    SDL_setenv("R36S_FIXED_DELTA_MS", "16", 1);
    options = r36s::run_options();
    check(options.frames == 5 && options.fixed_delta_ms == 16, "shared run settings");
    r36s::Clock clock;
        check(std::abs(r36s::run_delta(options, clock) - 0.016f) < 0.0001f, "fixed delta");
}

static void test_input()
{
    const r36s::SdlSession sdl{SDL_INIT_JOYSTICK};
    const int joystick = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 4, 17, 0);
    if (joystick < 0) {
        check(false, "virtual joystick");
        return;
    }
    r36s::InputDevice input{joystick};
    const auto instance = SDL_JoystickGetDeviceInstanceID(joystick);
    SDL_Event event = {.type = SDL_JOYAXISMOTION};
    event.jaxis.which = instance + 1;
    event.jaxis.value = -32768;
    input.handle_event(event);
    const auto &frame_0 = input.end_frame();
    check(frame_0.move_x == 0.0f, "other pad ignored");
    event.jaxis.which = instance;
    input.handle_event(event);
    const auto &frame_1 = input.end_frame();
    check(frame_1.move_x == -1.0f, "negative axis limit");
    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = SDLK_RIGHT;
    input.handle_event(event);
    const auto &frame_2 = input.end_frame();
    check(frame_2.move_x == 1.0f && frame_2.pressed[r36s::Action::Right], "keyboard pressed");
    event.type = SDL_WINDOWEVENT;
    event.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    input.handle_event(event);
    const auto &frame_3 = input.end_frame();
    check(frame_3.move_x == -1.0f && frame_3.released[r36s::Action::Right], "keyboard focus lost");
    SDL_JoystickDetachVirtual(joystick);
}

static void test_font()
{
    r36s::Font font;
    check(!font.open(R36S_RUNTIME_ASSET_DIR "/fonts/GoNotoKurrent-OFL.txt"), "reject non-TTF file");
    if (!font.open(R36S_RUNTIME_ASSET_DIR "/fonts/GoNotoKurrent-Regular.ttf")) {
        check(false, "load bundled TrueType");
        return;
    }
    int uploads = 0;
    int placements = 0;
    int cjk_height = 0;
    const auto upload = [&](const r36s::FontGlyph &glyph, std::span<const std::uint8_t> rgba, bool) {
        ++uploads;
        check(rgba.size() == static_cast<std::size_t>(glyph.w * glyph.h * 4) &&
              std::ranges::any_of(rgba, [](std::uint8_t value) { return value == 0; }),
              "padded TrueType glyph upload");
    };
    const auto place = [&](const r36s::FontGlyph &glyph, float, float) {
        ++placements;
        cjk_height = glyph.h;
    };
    font.draw("A 中", 17, 0, 0, upload, place);
    const int small_height = cjk_height;
    font.draw("A 中", 17, 0, 0, upload, place);
    check(uploads == 2 && placements == 4, "reuse glyph cache by size");
    font.draw("A 中", 47, 0, 0, upload, place);
    check(uploads == 4 && placements == 6 && cjk_height > small_height * 2,
          "large titles render from the TrueType outline");
    check(font.text_width("废铁磁暴", 47) == 188 && font.baseline(17) <= font.line_height(17),
          "measure actual TrueType pixel size");

    std::string_view cursor = "\xE4\xB8\xAD";
    check(r36s::next_codepoint(cursor) == 0x4E2Du, "utf8 cjk");
    cursor = "A";
    check(r36s::next_codepoint(cursor) == 'A', "utf8 ascii");
    cursor = "\xFF";
    check(r36s::next_codepoint(cursor) == 0xFFFDu, "utf8 invalid");
    cursor = "\xE4\xB8";
    check(r36s::next_codepoint(cursor) == 0xFFFDu, "utf8 truncated");
    cursor = "\xED\xA0\x80";
    check(r36s::next_codepoint(cursor) == 0xFFFDu, "utf8 surrogate");
    cursor = "\xC0\x80";
    check(r36s::next_codepoint(cursor) == 0xFFFDu, "utf8 overlong");
}

static void transform_point(const r36s::Mat4 *matrix, float x, float y, float z,
                            float out[3])
{
    out[0] = matrix->m[0] * x + matrix->m[4] * y + matrix->m[8] * z +
             matrix->m[12];
    out[1] = matrix->m[1] * x + matrix->m[5] * y + matrix->m[9] * z +
             matrix->m[13];
    out[2] = matrix->m[2] * x + matrix->m[6] * y + matrix->m[10] * z +
             matrix->m[14];
}

static void test_math()
{
    const r36s::Mat4 identity;
    check(identity.m[0] == 1.0f && identity.m[5] == 1.0f &&
              identity.m[10] == 1.0f && identity.m[15] == 1.0f,
          "mat4 identity");
    check(identity.m[1] == 0.0f && identity.m[4] == 0.0f, "mat4 identity zeros");

    r36s::Vec3 offset = {1.0f, 2.0f, 3.0f};
    const auto translation = r36s::Mat4::translation(offset);
    float point[3];
    transform_point(&translation, 0.0f, 0.0f, 0.0f, point);
    check(point[0] == 1.0f && point[1] == 2.0f && point[2] == 3.0f,
          "mat4 translation");

    const auto rotate = r36s::Mat4::rotation_z(1.5707963f);
    transform_point(&rotate, 1.0f, 0.0f, 0.0f, point);
    check(std::abs(point[0]) < 0.001f && std::abs(point[1] - 1.0f) < 0.001f,
          "mat4 rotation z");

    const auto scale = r36s::Mat4::scale(2.0f, 3.0f, 4.0f);
    transform_point(&scale, 1.0f, 1.0f, 1.0f, point);
    check(point[0] == 2.0f && point[1] == 3.0f && point[2] == 4.0f,
          "mat4 scale");

    /* Translation applied before scale by right multiplication. */
    const auto combined = translation * scale;
    transform_point(&combined, 1.0f, 1.0f, 1.0f, point);
    check(point[0] == 3.0f && point[1] == 5.0f && point[2] == 7.0f,
          "mat4 multiply order");

    /* Aliasing the left operand must not corrupt the result. */
    r36s::Mat4 alias = translation;
    alias = alias * scale;
    transform_point(&alias, 1.0f, 1.0f, 1.0f, point);
    check(point[0] == 3.0f && point[1] == 5.0f && point[2] == 7.0f,
          "mat4 multiply alias");

    const auto projection = r36s::Mat4::perspective(1.0f, 4.0f / 3.0f, 0.1f, 100.0f);
    check(projection.m[11] == -1.0f, "mat4 perspective w");
    check(projection.m[0] > 0.0f && projection.m[5] > 0.0f,
          "mat4 perspective focal");

    r36s::Vec3 eye = {0.0f, 0.0f, 5.0f};
    r36s::Vec3 center = {0.0f, 0.0f, 0.0f};
    r36s::Vec3 up = {0.0f, 1.0f, 0.0f};
    const auto view = r36s::Mat4::look_at(eye, center, up);
    transform_point(&view, 0.0f, 0.0f, 0.0f, point);
    check(std::abs(point[0]) < 0.001f && std::abs(point[1]) < 0.001f &&
              std::abs(point[2] + 5.0f) < 0.001f,
          "mat4 look at center");
    transform_point(&view, 0.0f, 0.0f, 5.0f, point);
    check(std::abs(point[2]) < 0.001f, "mat4 look at eye");
}

static void test_clock()
{
    r36s::Clock clock;
    const double delta = clock.tick();
    check(delta >= 0.0 && delta <= 0.25, "clock delta range");
    check(clock.milliseconds() >= 0.0, "clock ms");
    check(clock.fps() > 0.0, "clock fps");
}

static void test_game_menu()
{
    using namespace r36s;
    GameMenu menu;
    const auto press = [&menu](GameScreen screen, Action action) {
        Input input;
        input.pressed[action] = true;
        return menu.update(screen, input, 0.016f);
    };
    const auto move = [&menu](GameScreen screen, float direction, float delta) {
        Input input;
        input.move_y = direction;
        menu.update(screen, input, delta);
    };

    move(GameScreen::Title, -1, 0.016f);
    check(press(GameScreen::Title, Action::Confirm) == MenuCommand::Exit, "title wraps to Exit");
    move(GameScreen::Title, 1, 0.016f);
    move(GameScreen::Title, 1, 0.34f);
    check(menu.selected() == 1, "holding direction repeats");
    press(GameScreen::Title, Action::Confirm);
    check(menu.dialog() == MenuDialog::Help, "title opens controls");
    press(GameScreen::Title, Action::Back);
    check(menu.dialog() == MenuDialog::None && menu.selected() == 1, "help restores selection");

    menu = {};
    check(press(GameScreen::Pause, Action::Pause) == MenuCommand::Resume, "Start resumes play");
    move(GameScreen::Pause, 1, 0.016f);
    press(GameScreen::Pause, Action::Confirm);
    check(menu.dialog() == MenuDialog::Restart && menu.selected() == 0, "restart starts on Cancel");
    check(press(GameScreen::Pause, Action::Confirm) == MenuCommand::None &&
              menu.dialog() == MenuDialog::None && menu.selected() == 1,
          "cancel restores pause selection");
    press(GameScreen::Pause, Action::Confirm);
    move(GameScreen::Pause, 1, 0.016f);
    check(press(GameScreen::Pause, Action::Confirm) == MenuCommand::Start, "confirm restart");

    menu = {};
    move(GameScreen::Pause, 1, 0.016f);
    move(GameScreen::Pause, 1, 0.34f);
    move(GameScreen::Pause, 1, 0.12f);
    press(GameScreen::Pause, Action::Confirm);
    check(menu.dialog() == MenuDialog::ReturnToTitle && menu.selected() == 0,
          "return to title starts on Cancel");
    move(GameScreen::Pause, 1, 0.016f);
    check(press(GameScreen::Pause, Action::Confirm) == MenuCommand::Title, "confirm return to title");

    menu = {};
    check(press(GameScreen::Over, Action::Confirm) == MenuCommand::Start, "result allows retry");
    check(press(GameScreen::Over, Action::Back) == MenuCommand::Title, "result returns to title");
}

int main()
{
    test_environment();
    test_run_options();
    test_input();
    test_math();
    test_save();
    test_font();
    test_clock();
    test_game_menu();
    printf("self-test: %s\n", failures == 0 ? "ok" : "failed");
    return failures == 0 ? 0 : 1;
}
