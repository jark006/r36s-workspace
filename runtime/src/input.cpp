#include "r36s_runtime.hpp"

#include <cmath>
#include <optional>

namespace r36s {

constexpr float DEFAULT_DEADZONE = 0.18f;

static std::optional<Action> action_for_button(int button)
{
    switch (button) {
    case 1: return Action::Confirm;    /* A */
    case 0: return Action::Back;       /* B */
    case 13: return Action::Pause;     /* Start */
    case 12: return Action::Menu;      /* Select */
    case 4: return Action::ShoulderL; /* L1 */
    case 5: return Action::ShoulderR; /* R1 */
    case 8: return Action::Up;
    case 9: return Action::Down;
    case 10: return Action::Left;
    case 11: return Action::Right;
    default: return std::nullopt;
    }
}

static std::optional<Action> action_for_key(SDL_Keycode key)
{
    switch (key) {
    case SDLK_UP:
    case SDLK_w: return Action::Up;
    case SDLK_DOWN:
    case SDLK_s: return Action::Down;
    case SDLK_LEFT:
    case SDLK_a: return Action::Left;
    case SDLK_RIGHT:
    case SDLK_d: return Action::Right;
    case SDLK_z:
    case SDLK_SPACE: return Action::Confirm;
    case SDLK_x:
    case SDLK_BACKSPACE: return Action::Back;
    case SDLK_RETURN: return Action::Pause;
    case SDLK_TAB: return Action::Menu;
    case SDLK_q: return Action::ShoulderL;
    case SDLK_e: return Action::ShoulderR;
    case SDLK_ESCAPE: return Action::Quit;
    default: return std::nullopt;
    }
}

InputDevice::InputDevice(int joystick_index)
    : initialized_(SDL_InitSubSystem(SDL_INIT_JOYSTICK) == 0)
{
    open_joystick(joystick_index);
}

InputDevice::~InputDevice()
{
    joystick_.reset();
    if (initialized_) {
        SDL_QuitSubSystem(SDL_INIT_JOYSTICK);
    }
}

void InputDevice::open_joystick(int index)
{
    joystick_.reset();
    instance_id_ = -1;
    axes_.fill(0);
    buttons_.fill(false);
    if (initialized_ && index >= 0 && index < SDL_NumJoysticks()) {
        joystick_.reset(SDL_JoystickOpen(index));
        if (joystick_) {
            instance_id_ = SDL_JoystickInstanceID(joystick_.get());
        }
    }
}

void InputDevice::handle_event(const SDL_Event &event)
{
    switch (event.type) {
    case SDL_JOYDEVICEADDED:
        if (joystick_ == nullptr) {
            open_joystick(event.jdevice.which);
        }
        break;
    case SDL_JOYDEVICEREMOVED:
        if (event.jdevice.which == instance_id_) {
            open_joystick(0);
        }
        break;
    case SDL_JOYAXISMOTION:
        if (instance_id_ >= 0 && event.jaxis.which == instance_id_ &&
            event.jaxis.axis < axes_.size()) {
            axes_[event.jaxis.axis] = event.jaxis.value;
        }
        break;
    case SDL_JOYBUTTONDOWN:
    case SDL_JOYBUTTONUP:
        if (instance_id_ >= 0 && event.jbutton.which == instance_id_ &&
            event.jbutton.button < buttons_.size()) {
            buttons_[event.jbutton.button] =
                event.type == SDL_JOYBUTTONDOWN;
        }
        break;
    case SDL_WINDOWEVENT:
        if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
            keyboard_ = {};
        }
        break;
    case SDL_KEYDOWN:
    case SDL_KEYUP: {
        if (const auto action = action_for_key(event.key.keysym.sym)) {
            keyboard_[*action] = event.type == SDL_KEYDOWN;
        }
        break;
    }
    default:
        break;
    }
}

static float axis_value(Sint16 value, float deadzone)
{
    const float normalized = static_cast<float>(value) / (value < 0 ? 32768.0f : 32767.0f);
    return std::abs(normalized) < deadzone ? 0.0f : normalized;
}

const Input &InputDevice::end_frame()
{
    Actions gamepad;
    for (std::size_t button = 0; button < buttons_.size(); ++button) {
        if (!buttons_[button]) {
            continue;
        }
        if (const auto action = action_for_button(static_cast<int>(button))) {
            gamepad[*action] = true;
        }
    }
    gamepad[Action::Quit] = buttons_[13] && (buttons_[12] || buttons_[16]);

    for (int index = 0; index < std::to_underlying(Action::Count); ++index) {
        const auto action = static_cast<Action>(index);
        const bool down = gamepad[action] || keyboard_[action];
        input_.pressed[action] = down && !input_.down[action];
        input_.released[action] = !down && input_.down[action];
        input_.down[action] = down;
    }

    /* Sticks are reported in screen space: +x right, +y down. The R36S
     * GO-Super Gamepad already matches this; flip the signs here if another
     * controller reports them inverted. */
    input_.move_x = axis_value(axes_[0], DEFAULT_DEADZONE);
    input_.move_y = axis_value(axes_[1], DEFAULT_DEADZONE);
    input_.look_x = axis_value(axes_[2], DEFAULT_DEADZONE);
    input_.look_y = axis_value(axes_[3], DEFAULT_DEADZONE);

    const float key_x = (input_.down[Action::Right] ? 1.0f : 0.0f) -
                        (input_.down[Action::Left] ? 1.0f : 0.0f);
    const float key_y = (input_.down[Action::Down] ? 1.0f : 0.0f) -
                        (input_.down[Action::Up] ? 1.0f : 0.0f);
    if (key_x != 0.0f || key_y != 0.0f) {
        input_.move_x = key_x;
        input_.move_y = key_y;
    }
    return input_;
}

} // namespace r36s
