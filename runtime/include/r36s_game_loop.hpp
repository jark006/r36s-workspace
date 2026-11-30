#ifndef R36S_GAME_LOOP_HPP
#define R36S_GAME_LOOP_HPP

#include "r36s_runtime.hpp"

namespace r36s {

struct GameResult {
    int frames;
    bool screenshot_ok;
};

class GameLoop {
public:
    GameLoop(const RunOptions &options, const Display &display);
    GameLoop(const GameLoop &) = delete;
    GameLoop &operator=(const GameLoop &) = delete;

    // The callback updates and draws a frame, then returns whether to quit.
    template <typename Frame>
    GameResult run(Frame frame)
    {
        clock_.reset();
        int frames = 0;
        bool screenshot_ok = true;
        bool quit;
        do {
            const bool window_quit = poll_quit();
            const auto &input = input_.end_frame();
            const float delta = run_delta(options_, clock_);
            const bool game_quit = frame(input, clock_, delta);
            const bool last_frame = ++frames == options_.frames;
            if (last_frame && options_.screenshot != nullptr) {
                screenshot_ok = display_screenshot(options_.screenshot,
                                                        display_.width, display_.height);
                if (!screenshot_ok) {
                    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "screenshot failed: %s", SDL_GetError());
                }
            }
            SDL_GL_SwapWindow(display_.window);
            quit = window_quit || input.pressed[Action::Quit] || game_quit || last_frame;
        } while (!quit);
        return {frames, screenshot_ok};
    }

private:
    bool poll_quit();

    RunOptions options_;
    const Display &display_;
    Clock clock_{};
    InputDevice input_;
};

} // namespace r36s

#endif
