#include "r36s_menu.hpp"

#include <cstdio>

namespace r36s {
namespace {

enum class Choice { Start, Resume, Help, Restart, Title, Exit, Back, Accept };
struct Row {
    Choice choice;
    std::string_view label;
};

std::span<const Row> rows(GameScreen screen, MenuDialog dialog)
{
    using enum Choice;
    static constexpr std::array title{Row{Start, "开始游戏"}, Row{Help, "操作说明"},
                                      Row{Exit, "退出游戏"}};
    static constexpr std::array pause{Row{Resume, "继续游戏"}, Row{Restart, "重新开始"},
                                      title[1], Row{Title, "返回主菜单"}, title[2]};
    static constexpr std::array over{Row{Start, "再玩一次"}, pause[3], title[2]};
    static constexpr std::array help{Row{Back, "返回"}};
    static constexpr Row cancel{Back, "取消"};
    static constexpr std::array restart{cancel, Row{Accept, pause[1].label}};
    static constexpr std::array abandon{cancel, Row{Accept, pause[3].label}};
    static constexpr std::array quit{cancel, Row{Accept, title[2].label}};
    switch (dialog) {
    case MenuDialog::Help: return help;
    case MenuDialog::Restart: return restart;
    case MenuDialog::ReturnToTitle: return abandon;
    case MenuDialog::Quit: return quit;
    case MenuDialog::None: break;
    }
    switch (screen) {
    case GameScreen::Title: return title;
    case GameScreen::Pause: return pause;
    case GameScreen::Over: return over;
    case GameScreen::Play: return {};
    }
    return {};
}

} // namespace

void GameMenu::open(MenuDialog dialog)
{
    dialog_ = dialog;
    dialog_selected_ = 0;
    held_direction_ = 0;
}

void GameMenu::move(float axis, float delta, std::size_t count)
{
    if (count < 2) {
        return;
    }
    const int direction = axis < -0.55f ? -1 : axis > 0.55f ? 1 : 0;
    if (direction == 0) {
        held_direction_ = 0;
        return;
    }
    if (direction == held_direction_) {
        repeat_after_ -= delta;
        if (repeat_after_ > 0.0f) {
            return;
        }
        repeat_after_ = 0.11f;
    } else {
        held_direction_ = direction;
        repeat_after_ = 0.33f;
    }
    auto &selection = dialog_ == MenuDialog::None ? selected_ : dialog_selected_;
    selection = (selection + (direction < 0 ? count - 1 : 1)) % count;
}

MenuCommand GameMenu::update(GameScreen screen, const Input &input, float delta)
{
    if (screen == GameScreen::Play) {
        return MenuCommand::None;
    }
    if (input.pressed[Action::Back]) {
        if (dialog_ != MenuDialog::None) {
            open(MenuDialog::None);
            return MenuCommand::None;
        }
        switch (screen) {
        case GameScreen::Title: return MenuCommand::Exit;
        case GameScreen::Pause: return MenuCommand::Resume;
        case GameScreen::Over: return MenuCommand::Title;
        case GameScreen::Play: break;
        }
    }
    if (screen == GameScreen::Pause && dialog_ == MenuDialog::None && input.pressed[Action::Pause]) {
        return MenuCommand::Resume;
    }

    const auto choices = rows(screen, dialog_);
    move(input.move_y, delta, choices.size());
    if (!input.pressed[Action::Confirm] || choices.empty()) {
        return MenuCommand::None;
    }
    switch (choices[selected()].choice) {
    case Choice::Start: return MenuCommand::Start;
    case Choice::Resume: return MenuCommand::Resume;
    case Choice::Help:
        open(MenuDialog::Help);
        break;
    case Choice::Restart:
        open(MenuDialog::Restart);
        break;
    case Choice::Title:
        if (screen != GameScreen::Pause) {
            return MenuCommand::Title;
        }
        open(MenuDialog::ReturnToTitle);
        break;
    case Choice::Exit:
        if (screen != GameScreen::Pause) {
            return MenuCommand::Exit;
        }
        open(MenuDialog::Quit);
        break;
    case Choice::Back:
        open(MenuDialog::None);
        break;
    case Choice::Accept:
        switch (dialog_) {
        case MenuDialog::Restart: return MenuCommand::Start;
        case MenuDialog::ReturnToTitle: return MenuCommand::Title;
        case MenuDialog::Quit: return MenuCommand::Exit;
        case MenuDialog::None:
        case MenuDialog::Help: break;
        }
        break;
    }
    return MenuCommand::None;
}

void draw_game_menu(Gfx &gfx, GameScreen screen, const GameMenu &menu, const MenuCopy &copy,
                    Color accent, std::string_view summary)
{
    const auto choices = rows(screen, menu.dialog());
    if (choices.empty()) {
        return;
    }
    constexpr Color text{0.93f, 0.96f, 0.98f, 1};
    constexpr Color muted{0.68f, 0.74f, 0.82f, 1};
    constexpr Color panel{0.06f, 0.09f, 0.15f, 0.98f};
    constexpr Color row{0.12f, 0.17f, 0.24f, 1};
    std::string_view heading = copy.title;
    std::string_view detail = summary;
    if (screen == GameScreen::Pause) {
        heading = "游戏暂停";
    } else if (screen == GameScreen::Over) {
        heading = copy.result_title;
    }

    switch (menu.dialog()) {
    case MenuDialog::Help:
        heading = "操作说明";
        detail = copy.goal;
        break;
    case MenuDialog::Restart:
        heading = "重新开始？";
        detail = "本局进度将被清除。";
        break;
    case MenuDialog::ReturnToTitle:
        heading = "返回主菜单？";
        detail = "本局游戏将结束。";
        break;
    case MenuDialog::Quit:
        heading = "退出游戏？";
        detail = "本局游戏将结束。";
        break;
    case MenuDialog::None: break;
    }

    gfx.rect(0, 0, 640, 480, {0.01f, 0.02f, 0.04f, 0.63f});
    gfx.rect(84, 49, 472, 371, panel);
    gfx.rect(84, 49, 472, 3, accent);
    gfx.text_centered(320, 66, 2.08f, text, heading);
    gfx.text_centered(320, 124, 1, muted, detail);
    const bool help = menu.dialog() == MenuDialog::Help;
    if (help) {
        for (std::size_t index = 0; index < copy.help.size(); ++index) {
            gfx.text_centered(320, 173 + static_cast<float>(index) * 32, 1, text, copy.help[index]);
        }
    }
    const float first = help ? 330 : 166 + (5 - static_cast<float>(choices.size())) * 19;
    for (std::size_t index = 0; index < choices.size(); ++index) {
        const float y = first + static_cast<float>(index) * 39;
        const bool selected = menu.selected() == index;
        gfx.rect(128, y, 384, 34, row);
        if (selected) {
            gfx.rect(128, y, 384, 34, {accent.r, accent.g, accent.b, 0.24f});
            gfx.rect(128, y, 4, 34, accent);
        }
        gfx.text_centered(320, y + 3, 1, selected ? text : muted, choices[index].label);
    }
    std::string_view hint = "上下选择    A 确认    B 返回";
    if (help) {
        hint = "A 或 B 返回";
    } else if (menu.dialog() == MenuDialog::None && screen == GameScreen::Title) {
        hint = "上下选择    A 确认    B 退出";
    } else if (menu.dialog() == MenuDialog::None && screen == GameScreen::Pause) {
        hint = "上下选择    A 确认    B 继续";
    }
    gfx.text_centered(320, 383, 0.92f, muted, hint);
}

void draw_game_fps(Gfx &gfx, const Clock &clock, Color accent)
{
    char text[24];
    std::snprintf(text, sizeof(text), "%.0f FPS", clock.fps());
    gfx.rect(518, 450, 110, 28, {0.06f, 0.09f, 0.15f, 0.95f});
    gfx.text_centered(573, 451, 1, accent, text);
}

} // namespace r36s
