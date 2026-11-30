#ifndef R36S_MENU_HPP
#define R36S_MENU_HPP

#include "r36s_runtime.hpp"

namespace r36s {

enum class GameScreen { Title, Play, Pause, Over };
enum class MenuDialog { None, Help, Restart, ReturnToTitle, Quit };
enum class MenuCommand { None, Start, Resume, Title, Exit };

class GameMenu {
public:
    MenuCommand update(GameScreen screen, const Input &input, float delta);
    void show_help() { open(MenuDialog::Help); }
    MenuDialog dialog() const { return dialog_; }
    std::size_t selected() const { return dialog_ == MenuDialog::None ? selected_ : dialog_selected_; }

private:
    void open(MenuDialog dialog);
    void move(float direction, float delta, std::size_t count);

    MenuDialog dialog_{};
    std::size_t selected_{};
    std::size_t dialog_selected_{};
    int held_direction_{};
    float repeat_after_{};
};

struct MenuCopy {
    std::string_view title;
    std::string_view goal;
    std::string_view result_title;
    std::span<const std::string_view> help;
};

void draw_game_menu(Gfx &gfx, GameScreen screen, const GameMenu &menu, const MenuCopy &copy,
                    Color accent, std::string_view summary);

void draw_game_fps(Gfx &gfx, const Clock &clock, Color accent);

} // namespace r36s

#endif
