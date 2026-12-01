#include "r36s_runtime.hpp"
#include "sdl_font.hpp"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

constexpr int SCREEN_WIDTH = 640;
constexpr int SCREEN_HEIGHT = 480;
constexpr int MAX_BUTTONS = 64;
constexpr int MAX_AXES = 16;

static const SDL_Color COLOR_BG = {18, 21, 24, 255};
static const SDL_Color COLOR_PANEL = {31, 36, 41, 255};
static const SDL_Color COLOR_BORDER = {82, 91, 99, 255};
static const SDL_Color COLOR_TEXT = {228, 232, 235, 255};
static const SDL_Color COLOR_MUTED = {139, 148, 156, 255};
static const SDL_Color COLOR_ACTIVE = {27, 180, 145, 255};
static const SDL_Color COLOR_ACCENT = {242, 183, 64, 255};
static const SDL_Color COLOR_ALERT = {221, 78, 73, 255};

struct InputState {
    r36s::SdlPtr<SDL_Joystick, SDL_JoystickClose> handle;
    SDL_JoystickID instance_id{-1};
    int button_count;
    int axis_count;
    std::array<bool, MAX_BUTTONS> buttons{};
    std::array<Sint16, MAX_AXES> axes{};
    char name[96];
    char last_event[96];
};

static void set_color(SDL_Renderer *renderer, SDL_Color color)
{
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
}

static void draw_text_center(const r36s::SdlFont &font, int center_x, int y, int pixels,
                             const char *text, SDL_Color color)
{
    font.draw(text, pixels, center_x - font.text_width(text, pixels) / 2, y, color);
}

static void fill_circle(SDL_Renderer *renderer, int center_x, int center_y, int radius)
{
    for (int y = -radius; y <= radius; ++y) {
        int x = radius;
        while (x > 0 && x * x + y * y > radius * radius) {
            --x;
        }
        SDL_RenderDrawLine(renderer, center_x - x, center_y + y, center_x + x, center_y + y);
    }
}

static void draw_circle_outline(SDL_Renderer *renderer, int center_x, int center_y, int radius)
{
    int x = radius;
    int y = 0;
    int error = 1 - radius;

    while (x >= y) {
        SDL_RenderDrawPoint(renderer, center_x + x, center_y + y);
        SDL_RenderDrawPoint(renderer, center_x + y, center_y + x);
        SDL_RenderDrawPoint(renderer, center_x - y, center_y + x);
        SDL_RenderDrawPoint(renderer, center_x - x, center_y + y);
        SDL_RenderDrawPoint(renderer, center_x - x, center_y - y);
        SDL_RenderDrawPoint(renderer, center_x - y, center_y - x);
        SDL_RenderDrawPoint(renderer, center_x + y, center_y - x);
        SDL_RenderDrawPoint(renderer, center_x + x, center_y - y);
        ++y;
        if (error < 0) {
            error += 2 * y + 1;
        } else {
            --x;
            error += 2 * (y - x) + 1;
        }
    }
}

static void draw_panel(SDL_Renderer *renderer, SDL_Rect rect)
{
    set_color(renderer, COLOR_PANEL);
    SDL_RenderFillRect(renderer, &rect);
    set_color(renderer, COLOR_BORDER);
    SDL_RenderDrawRect(renderer, &rect);
}

static bool button_pressed(const InputState *input, int raw_button)
{
    return raw_button >= 0 && raw_button < MAX_BUTTONS && input->buttons[raw_button];
}

static void draw_button_box(SDL_Renderer *renderer, const r36s::SdlFont &font,
                            const InputState *input,
                            int x, int y, int width, int height,
                            const char *label, int raw_button)
{
    const bool active = button_pressed(input, raw_button);
    SDL_Rect rect = {x, y, width, height};
    set_color(renderer, active ? COLOR_ACTIVE : COLOR_PANEL);
    SDL_RenderFillRect(renderer, &rect);
    set_color(renderer, active ? COLOR_TEXT : COLOR_BORDER);
    SDL_RenderDrawRect(renderer, &rect);
    const bool compact = height < 36;
    const int label_size = compact ? 14 : (width <= 52 ? 16 : 18);
    draw_text_center(font, x + width / 2, y + (compact ? 0 : 3), label_size, label, COLOR_TEXT);

    char raw[12];
    snprintf(raw, sizeof(raw), "B%d", raw_button);
    draw_text_center(font, x + width / 2, y + height - 16, 11, raw,
                     active ? COLOR_TEXT : COLOR_MUTED);
}

static void draw_round_button(SDL_Renderer *renderer, const r36s::SdlFont &font,
                              const InputState *input,
                              int center_x, int center_y, const char *label,
                              int raw_button, SDL_Color idle_color)
{
    const bool active = button_pressed(input, raw_button);
    set_color(renderer, active ? COLOR_ACTIVE : idle_color);
    fill_circle(renderer, center_x, center_y, 24);
    set_color(renderer, active ? COLOR_TEXT : COLOR_BORDER);
    draw_circle_outline(renderer, center_x, center_y, 24);
    draw_text_center(font, center_x, center_y - 15, 19, label, COLOR_TEXT);
}

static int axis_position(Sint16 value, int radius)
{
    return (int)((value / 32767.0f) * radius);
}

static void draw_stick(SDL_Renderer *renderer, const r36s::SdlFont &font,
                       const InputState *input,
                       int center_x, int center_y, const char *label,
                       int x_axis, int y_axis, int raw_button)
{
    const int radius = 48;
    const Sint16 x_value = x_axis < MAX_AXES ? input->axes[x_axis] : 0;
    const Sint16 y_value = y_axis < MAX_AXES ? input->axes[y_axis] : 0;

    draw_text_center(font, center_x, center_y - 78, 13, label, COLOR_TEXT);
    set_color(renderer, COLOR_PANEL);
    fill_circle(renderer, center_x, center_y, radius);
    set_color(renderer, COLOR_BORDER);
    draw_circle_outline(renderer, center_x, center_y, radius);
    SDL_RenderDrawLine(renderer, center_x - radius + 6, center_y,
                       center_x + radius - 6, center_y);
    SDL_RenderDrawLine(renderer, center_x, center_y - radius + 6,
                       center_x, center_y + radius - 6);

    const int dot_x = center_x + axis_position(x_value, radius - 10);
    const int dot_y = center_y + axis_position(y_value, radius - 10);
    set_color(renderer, COLOR_ACCENT);
    fill_circle(renderer, dot_x, dot_y, 7);

    char values[48];
    snprintf(values, sizeof(values), "X%d %d  Y%d %d", x_axis, x_value, y_axis, y_value);
    draw_text_center(font, center_x, center_y + 53, 12, values, COLOR_MUTED);
    draw_button_box(renderer, font, input, center_x - 28, center_y + 78, 56, 31,
                    raw_button == 14 ? "L3" : "R3", raw_button);
}

static void close_joystick(InputState *input)
{
    input->handle.reset();
    input->instance_id = -1;
    input->button_count = 17;
    input->axis_count = 4;
    input->buttons.fill(0);
    input->axes.fill(0);
    snprintf(input->name, sizeof(input->name), "KEYBOARD SIMULATION");
}

static void open_first_joystick(InputState *input)
{
    close_joystick(input);
    if (SDL_NumJoysticks() < 1) {
        snprintf(input->last_event, sizeof(input->last_event), "NO CONTROLLER");
        return;
    }

    input->handle.reset(SDL_JoystickOpen(0));
    if (input->handle == nullptr) {
        snprintf(input->last_event, sizeof(input->last_event), "OPEN FAILED");
        return;
    }

    input->instance_id = SDL_JoystickInstanceID(input->handle.get());
    input->button_count = SDL_JoystickNumButtons(input->handle.get());
    input->axis_count = SDL_JoystickNumAxes(input->handle.get());
    snprintf(input->name, sizeof(input->name), "%s",
             SDL_JoystickName(input->handle.get()) != nullptr ? SDL_JoystickName(input->handle.get())
                                                     : "UNKNOWN CONTROLLER");
    snprintf(input->last_event, sizeof(input->last_event), "CONTROLLER CONNECTED");
}

static int keyboard_button(SDL_Keycode key)
{
    switch (key) {
    case SDLK_z: return 0;
    case SDLK_x: return 1;
    case SDLK_s: return 2;
    case SDLK_a: return 3;
    case SDLK_q: return 4;
    case SDLK_w: return 5;
    case SDLK_1: return 6;
    case SDLK_2: return 7;
    case SDLK_UP: return 8;
    case SDLK_DOWN: return 9;
    case SDLK_LEFT: return 10;
    case SDLK_RIGHT: return 11;
    case SDLK_BACKSPACE: return 12;
    case SDLK_RETURN: return 13;
    case SDLK_c: return 14;
    case SDLK_v: return 15;
    case SDLK_TAB: return 16;
    default: return -1;
    }
}

static void update_keyboard_axis(InputState *input, SDL_Keycode key, bool pressed)
{
    const Sint16 value = pressed ? 32767 : 0;
    switch (key) {
    case SDLK_f: input->axes[0] = pressed ? -32767 : 0; break;
    case SDLK_h: input->axes[0] = value; break;
    case SDLK_t: input->axes[1] = pressed ? -32767 : 0; break;
    case SDLK_g: input->axes[1] = value; break;
    case SDLK_j: input->axes[2] = pressed ? -32767 : 0; break;
    case SDLK_l: input->axes[2] = value; break;
    case SDLK_i: input->axes[3] = pressed ? -32767 : 0; break;
    case SDLK_k: input->axes[3] = value; break;
    default: break;
    }
}

static void handle_event(InputState *input, const SDL_Event *event, bool *running)
{
    switch (event->type) {
    case SDL_QUIT:
        *running = false;
        break;
    case SDL_JOYDEVICEADDED:
        if (input->handle == nullptr) {
            open_first_joystick(input);
        }
        break;
    case SDL_JOYDEVICEREMOVED:
        if (event->jdevice.which == input->instance_id) {
            open_first_joystick(input);
        }
        break;
    case SDL_JOYBUTTONDOWN:
    case SDL_JOYBUTTONUP: {
        if (input->instance_id < 0 || event->jbutton.which != input->instance_id) break;
        const int button = event->jbutton.button;
        const bool pressed = event->type == SDL_JOYBUTTONDOWN;
        if (button >= 0 && button < MAX_BUTTONS) {
            input->buttons[button] = pressed;
        }
        snprintf(input->last_event, sizeof(input->last_event), "BUTTON %d %s",
                 button, pressed ? "DOWN" : "UP");
        break;
    }
    case SDL_JOYAXISMOTION: {
        if (input->instance_id < 0 || event->jaxis.which != input->instance_id) break;
        const int axis = event->jaxis.axis;
        if (axis >= 0 && axis < MAX_AXES) {
            input->axes[axis] = event->jaxis.value;
        }
        snprintf(input->last_event, sizeof(input->last_event), "AXIS %d VALUE %d",
                 axis, event->jaxis.value);
        break;
    }
    case SDL_KEYDOWN:
    case SDL_KEYUP: {
        const bool pressed = event->type == SDL_KEYDOWN;
        const SDL_Keycode key = event->key.keysym.sym;
        if (key == SDLK_ESCAPE && pressed) {
            *running = false;
        }
        const int button = keyboard_button(key);
        if (button >= 0) {
            input->buttons[button] = pressed;
            snprintf(input->last_event, sizeof(input->last_event), "KEYBOARD B%d %s",
                     button, pressed ? "DOWN" : "UP");
        }
        update_keyboard_axis(input, key, pressed);
        break;
    }
    default:
        break;
    }

    if (button_pressed(input, 13) && (button_pressed(input, 12) || button_pressed(input, 16))) {
        *running = false;
    }
}

static bool save_screenshot(SDL_Renderer *renderer, const char *path)
{
    int output_width = 0;
    int output_height = 0;
    if (SDL_GetRendererOutputSize(renderer, &output_width, &output_height) != 0) {
        fprintf(stderr, "Screenshot size query failed: %s\n", SDL_GetError());
        return false;
    }

    r36s::SdlPtr<SDL_Surface, SDL_FreeSurface> surface{SDL_CreateRGBSurfaceWithFormat(
        0, output_width, output_height, 32, SDL_PIXELFORMAT_ARGB8888)};
    if (surface == nullptr) {
        fprintf(stderr, "Screenshot surface creation failed: %s\n", SDL_GetError());
        return false;
    }

    bool saved = false;
    if (SDL_RenderReadPixels(renderer, nullptr, surface->format->format,
                             surface->pixels, surface->pitch) != 0) {
        fprintf(stderr, "Screenshot read failed: %s\n", SDL_GetError());
    } else if (SDL_SaveBMP(surface.get(), path) != 0) {
        fprintf(stderr, "Screenshot save failed: %s\n", SDL_GetError());
    } else {
        saved = true;
    }
    return saved;
}

static bool render(SDL_Renderer *renderer, const r36s::SdlFont &font,
                   const InputState *input, const char *screenshot_path)
{
    set_color(renderer, COLOR_BG);
    SDL_RenderClear(renderer);

    draw_text_center(font, SCREEN_WIDTH / 2, 0, 29, "R36S BUTTON CHECK", COLOR_TEXT);

    set_color(renderer, input->handle != nullptr ? COLOR_ACTIVE : COLOR_ALERT);
    fill_circle(renderer, 19, 39, 5);
    font.draw(input->name, 12, 31, 29, COLOR_MUTED);

    draw_button_box(renderer, font, input, 12, 54, 76, 42, "L2", 6);
    draw_button_box(renderer, font, input, 100, 54, 76, 42, "L1", 4);
    draw_button_box(renderer, font, input, 188, 54, 76, 42, "SELECT", 12);
    draw_button_box(renderer, font, input, 276, 54, 76, 42, "START", 13);
    draw_button_box(renderer, font, input, 364, 54, 76, 42, "FN", 16);
    draw_button_box(renderer, font, input, 452, 54, 76, 42, "R1", 5);
    draw_button_box(renderer, font, input, 540, 54, 76, 42, "R2", 7);

    SDL_Rect dpad_panel = {12, 110, 176, 243};
    draw_panel(renderer, dpad_panel);
    draw_text_center(font, 100, 113, 13, "D-PAD", COLOR_MUTED);
    draw_button_box(renderer, font, input, 74, 143, 52, 48, "UP", 8);
    draw_button_box(renderer, font, input, 74, 251, 52, 48, "DOWN", 9);
    draw_button_box(renderer, font, input, 20, 197, 52, 48, "LEFT", 10);
    draw_button_box(renderer, font, input, 128, 197, 52, 48, "RIGHT", 11);

    SDL_Rect sticks_panel = {199, 110, 242, 243};
    draw_panel(renderer, sticks_panel);
    draw_stick(renderer, font, input, 260, 207, "LEFT STICK", 0, 1, 14);
    draw_stick(renderer, font, input, 380, 207, "RIGHT STICK", 2, 3, 15);

    SDL_Rect face_panel = {452, 110, 176, 243};
    draw_panel(renderer, face_panel);
    draw_text_center(font, 540, 113, 13, "FACE BUTTONS", COLOR_MUTED);
    draw_round_button(renderer, font, input, 540, 166, "X", 2, COLOR_PANEL);
    draw_round_button(renderer, font, input, 540, 286, "B", 0, COLOR_PANEL);
    draw_round_button(renderer, font, input, 480, 226, "Y", 3, COLOR_PANEL);
    draw_round_button(renderer, font, input, 600, 226, "A", 1, COLOR_PANEL);

    SDL_Rect status_panel = {12, 365, 616, 101};
    draw_panel(renderer, status_panel);
    char status[96];
    snprintf(status, sizeof(status), "BUTTONS %d  AXES %d", input->button_count,
             input->axis_count);
    draw_text_center(font, SCREEN_WIDTH / 2, 370, 20, status, COLOR_TEXT);
    draw_text_center(font, SCREEN_WIDTH / 2, 398, 20, input->last_event, COLOR_ACCENT);

    char active[128] = "ACTIVE";
    size_t used = strlen(active);
    for (int i = 0; i < input->button_count && i < MAX_BUTTONS; ++i) {
        if (input->buttons[i] && used + 5 < sizeof(active)) {
            const int written = snprintf(active + used, sizeof(active) - used, " B%d", i);
            if (written > 0) {
                used += static_cast<size_t>(written);
            }
        }
    }
    if (used == strlen("ACTIVE")) {
        snprintf(active, sizeof(active), "ACTIVE NONE");
    }
    draw_text_center(font, SCREEN_WIDTH / 2, 430, 12, active, COLOR_MUTED);
    draw_text_center(font, SCREEN_WIDTH / 2, 444, 12,
                     "EXIT: START + SELECT OR START + FN", COLOR_MUTED);

    const bool screenshot_ok = screenshot_path == nullptr || save_screenshot(renderer, screenshot_path);
    if (screenshot_path != nullptr && screenshot_ok) {
        printf("Screenshot saved: %s\n", screenshot_path);
    }
    SDL_RenderPresent(renderer);
    return screenshot_ok;
}

static int self_test()
{
    InputState input{};
    input.instance_id = 7;
    bool running = true;
    SDL_Event event = {.type = SDL_JOYBUTTONDOWN};
    event.jbutton.which = 8;
    event.jbutton.button = 13;
    handle_event(&input, &event, &running);
    if (input.buttons[13]) return 1;

    event.jbutton.which = 7;
    handle_event(&input, &event, &running);
    if (!input.buttons[13] || !running) return 1;

    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = SDLK_f;
    handle_event(&input, &event, &running);
    if (input.axes[0] != -32767) return 1;
    event.key.keysym.sym = SDLK_TAB;
    handle_event(&input, &event, &running);
    if (!input.buttons[16] || running) return 1;

    input.buttons[16] = false;
    running = true;
    event.key.keysym.sym = SDLK_BACKSPACE;
    handle_event(&input, &event, &running);
    if (!input.buttons[12] || running) return 1;
    puts("self-test: ok");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && std::string_view{argv[1]} == "--self-test") return self_test();
    if (argc != 1) {
        fprintf(stderr, "usage: %s [--self-test]\n", argv[0]);
        return argc == 2 && std::string_view{argv[1]} == "--help" ? 0 : 2;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");

    const r36s::SdlSession sdl{SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_EVENTS};
    if (!sdl) {
        return 1;
    }

    Uint32 window_flags = SDL_WINDOW_SHOWN;
#ifdef R36S_TARGET
    window_flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
#endif
    r36s::SdlPtr<SDL_Window, SDL_DestroyWindow> window{SDL_CreateWindow("按键检测", SDL_WINDOWPOS_CENTERED,
                                          SDL_WINDOWPOS_CENTERED, SCREEN_WIDTH,
                                          SCREEN_HEIGHT, window_flags)};
    if (window == nullptr) {
        fprintf(stderr, "Window creation failed: %s\n", SDL_GetError());
        return 1;
    }

    r36s::SdlPtr<SDL_Renderer, SDL_DestroyRenderer> renderer{SDL_CreateRenderer(
        window.get(), -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC)};
    if (renderer == nullptr) {
        renderer.reset(SDL_CreateRenderer(window.get(), -1, SDL_RENDERER_SOFTWARE));
    }
    if (renderer == nullptr) {
        fprintf(stderr, "Renderer creation failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_RenderSetLogicalSize(renderer.get(), SCREEN_WIDTH, SCREEN_HEIGHT);
    r36s::SdlFont font{*renderer};
    if (!font.open()) {
        fprintf(stderr, "Font initialization failed: %s\n", SDL_GetError());
        return 1;
    }

    InputState input{};
    input.instance_id = -1;
    open_first_joystick(&input);
    SDL_JoystickEventState(SDL_ENABLE);
    printf("Controller: %s; buttons=%d; axes=%d\n", input.name,
           input.button_count, input.axis_count);

    const r36s::RunOptions options = r36s::run_options();
    int frame_count = 0;
    bool screenshot_ok = true;
    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event) != 0) {
            handle_event(&input, &event, &running);
        }
        ++frame_count;
        const bool final_test_frame = options.frames > 0 && frame_count >= options.frames;
        screenshot_ok = render(renderer.get(), font, &input, final_test_frame ? options.screenshot : nullptr);
        if (final_test_frame) {
            running = false;
        }
        SDL_Delay(8);
    }

    if (!screenshot_ok) fprintf(stderr, "screenshot failed\n");
    return screenshot_ok ? 0 : 1;
}
