#include "game.hpp"
#include "r36s_save.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace post {
namespace {

r36s::Input press(r36s::Action action)
{
    r36s::Input input{};
    input.pressed[action] = true;
    return input;
}

class TestDirectory {
public:
    TestDirectory()
    {
        const auto pattern = (std::filesystem::temp_directory_path() / "mountain-post-test-XXXXXX").string();
        auto name = std::vector<char>(pattern.begin(), pattern.end());
        name.push_back('\0');
        if (const char *created = mkdtemp(name.data())) {
            path = created;
        }
    }

    ~TestDirectory()
    {
        if (!path.empty()) {
            std::error_code error;
            std::filesystem::remove_all(path, error);
        }
    }

    std::filesystem::path path;
};

bool route_test()
{
    auto game = new_game();
    int deliveries = 0;
    int finishes = 0;
    int frames = 0;
    for (; frames < 2400 && game.view != View::Ending; ++frames) {
        const auto event = update(game, autoplay(game), 0.016f);
        deliveries += event == Event::Delivery;
        finishes += event == Event::Finish;
    }
    if (deliveries != 4 || finishes != 1 || game.progress != Progress{all_delivered, 3, true}) {
        return false;
    }
    const auto back = press(r36s::Action::Back);
    update(game, back, 0.016f);
    if (game.view != View::Satchel || !game.progress.has(game.page)) {
        return false;
    }
    std::printf("mountain-post: full route and four replies (%d frames)\n", frames);
    return true;
}

bool delivery_test()
{
    auto game = new_game();
    const auto confirm = press(r36s::Action::Confirm);
    const auto back = press(r36s::Action::Back);
    update(game, confirm, 0.016f);
    if (game.view != View::Satchel || game.page != 0) {
        return false;
    }
    update(game, press(r36s::Action::ShoulderR), 0.016f);
    update(game, confirm, 0.016f);
    if (game.view != View::Walk || game.active != 1) {
        return false;
    }
    game.area = Area::West;
    game.player = addresses[0].door;
    update(game, confirm, 0.016f);
    if (game.notice != Notice::WrongDoor || game.progress.delivered != 0) {
        return false;
    }
    game.player = addresses[1].door;
    if (update(game, confirm, 0.016f) != Event::Delivery || game.active != 2 ||
        game.view != View::Reply || game.progress != Progress{2, 1, false}) {
        return false;
    }
    update(game, back, 0.016f);
    update(game, confirm, 0.016f);
    return game.notice == Notice::Delivered && game.progress.delivered == 2;
}

bool movement_test()
{
    Game game{};
    game.view = View::Walk;
    game.player = {2, 408};
    r36s::Input left{};
    left.move_x = -1;
    update(game, left, 0.05f);
    if (game.area != Area::Office || game.player.x != 0) {
        return false;
    }
    game.player = {2, 330};
    update(game, left, 0.05f);
    if (game.area != Area::West || game.player.x < 630) {
        return false;
    }
    game.area = Area::East;
    game.player = {river_right + 2, bridge_bottom + 15};
    update(game, left, 0.05f);
    if (game.player.x != river_right + 2) {
        return false;
    }
    game.player.y = (bridge_top + bridge_bottom) / 2;
    update(game, left, 0.05f);
    return game.player.x < river_right;
}

bool save_test()
{
    const TestDirectory directory;
    if (directory.path.empty()) {
        return false;
    }
    const auto path = directory.path / "progress.sav";
    if (load_progress(path) != Progress{} || !save_progress(path, {4, 2, false})) {
        return false;
    }
    const auto saved = load_progress(path);
    const auto resumed = new_game(saved);
    if (saved != Progress{4, 2, false} || resumed.area != Area::East ||
        resumed.player.x != addresses[2].door.x || resumed.active != 3) {
        return false;
    }
    const Progress complete{all_delivered, 3, true};
    if (!save_progress(path, complete) || load_progress(path) != complete) {
        return false;
    }

    auto game = new_game(complete);
    const auto confirm = press(r36s::Action::Confirm);
    update(game, confirm, 0.016f);
    update(game, press(r36s::Action::Pause), 0.016f);
    r36s::Input up{};
    up.move_y = -1;
    update(game, up, 0.016f);
    update(game, confirm, 0.016f);
    if (game.view != View::Restart || game.progress != complete) {
        return false;
    }
    update(game, up, 0.016f);
    if (update(game, confirm, 0.016f) != Event::Restart || game.progress != Progress{} ||
        game.view != View::Satchel || game.area != Area::Office) {
        return false;
    }
    const std::array bad{std::byte{'M'}, std::byte{'P'}, std::byte{'S'}, std::byte{'T'},
                         std::byte{1}, std::byte{1}, std::byte{255}, std::byte{1}};
    return r36s::save_write_at(path, bad) && load_progress(path) == Progress{};
}

} // namespace

int self_test()
{
    const std::pair<const char *, bool (*)()> tests[]{
        {"route", route_test}, {"delivery", delivery_test},
        {"movement", movement_test}, {"save", save_test},
    };
    for (const auto &[name, run] : tests) {
        if (!run()) {
            std::fprintf(stderr, "mountain-post: %s test failed\n", name);
            return 1;
        }
    }
    std::puts("mountain-post: self-test passed");
    return 0;
}

} // namespace post
