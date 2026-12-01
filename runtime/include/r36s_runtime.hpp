/*
 * r36s-runtime: shared SDL2/OpenGL ES layer for R36S handheld games.
 *
 * The library assumes a single-threaded game loop: poll events, feed them to
 * InputDevice::handle_event, advance the game, then render with
 * r36s::Gfx::begin and r36s::Gfx::end, then swap the window.
 *
 * Rendering is a batched 2D quad pipeline with one bitmap font texture, plus
 * an optional 3D forward pass (see r36s::Render3d) that can share the frame
 * with the HUD.
 */

#ifndef R36S_RUNTIME_HPP
#define R36S_RUNTIME_HPP

#include "r36s_sdl.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <utility>

#define R36S_RUNTIME_VERSION_MAJOR 0
#define R36S_RUNTIME_VERSION_MINOR 2
#define R36S_RUNTIME_VERSION_PATCH 0

namespace r36s {

/* ------------------------------------------------------------------ */
/* Environment helpers                                                 */
/* ------------------------------------------------------------------ */

/* Parses an integer environment variable, returning fallback when unset,
 * empty or outside [minimum, maximum]. */
int env_int(const char *name, int fallback, int minimum, int maximum);
/* True when the variable is set and its value is not "0". */
bool env_flag(const char *name);
/* Returns the raw value, or nullptr when unset or empty. */
const char *env_string(const char *name);

/* ------------------------------------------------------------------ */
/* Clock                                                               */
/* ------------------------------------------------------------------ */

class Clock {
public:
    Clock();
    void reset();
    // Seconds since the previous tick, clamped to 0.25 s.
    double tick();
    double milliseconds() const { return smoothed_ms_; }
    double fps() const { return 1000.0 / smoothed_ms_; }

private:
    uint64_t frequency_{};
    uint64_t last_stamp_{};
    double smoothed_ms_{16.0};
};

/* Common game and capture settings. */
struct RunOptions {
    int frames;
    int fixed_delta_ms;
    bool autoplay;
    bool audio;
    bool persist_saves;
    const char *screenshot;
    const char *debug_state;
};

RunOptions run_options();
float run_delta(const RunOptions &options, Clock &clock);

/* ------------------------------------------------------------------ */
/* Input                                                               */
/* ------------------------------------------------------------------ */

enum class Action {
    Up,
    Down,
    Left,
    Right,
    Confirm,
    Back,
    Pause,
    Menu,
    ShoulderL,
    ShoulderR,
    Quit,
    Count
};

class Actions {
public:
    bool &operator[](Action action) { return values_[std::to_underlying(action)]; }
    bool operator[](Action action) const { return values_[std::to_underlying(action)]; }

private:
    std::array<bool, std::to_underlying(Action::Count)> values_{};
};

struct Input {
    Actions down;
    Actions pressed;
    Actions released;

    // Sticks in screen space, with +x right and +y down.
    float move_x{};
    float move_y{};
    float look_x{};
    float look_y{};
};

class InputDevice {
public:
    explicit InputDevice(int joystick_index = 0);
    ~InputDevice();
    InputDevice(const InputDevice &) = delete;
    InputDevice &operator=(const InputDevice &) = delete;

    void handle_event(const SDL_Event &event);
    // Call after polling events to obtain this frame's input.
    const Input &end_frame();

private:
    void open_joystick(int index);

    bool initialized_;
    SdlPtr<SDL_Joystick, SDL_JoystickClose> joystick_;
    SDL_JoystickID instance_id_{-1};
    std::array<Sint16, 8> axes_{};
    std::array<bool, 32> buttons_{};
    Actions keyboard_;
    Input input_;
};

/* ------------------------------------------------------------------ */
/* Display                                                             */
/* ------------------------------------------------------------------ */

class Display {
public:
    Display() = default;
    ~Display();
    Display(const Display &) = delete;
    Display &operator=(const Display &) = delete;

    /* On the R36S pass fullscreen = true. KMSDRM scales to the panel. */
    bool open(const char *title, int width, int height, bool fullscreen);
    void close();

    SDL_Window *window{};
    int width{};
    int height{};

private:
    SDL_GLContext context_{};
};

/* Saves the current GLES framebuffer as an opaque BMP before swapping. */
bool display_screenshot(const char *path, int width, int height);

/* ------------------------------------------------------------------ */
/* Graphics                                                            */
/* ------------------------------------------------------------------ */

struct Color {
    float r;
    float g;
    float b;
    float a;
};

struct RenderTarget;
struct RenderTargetDeleter {
    void operator()(RenderTarget *target) const;
};
using RenderTargetPtr = std::unique_ptr<RenderTarget, RenderTargetDeleter>;

class Gfx {
public:
    Gfx();
    ~Gfx();
    Gfx(const Gfx &) = delete;
    Gfx &operator=(const Gfx &) = delete;

    /* Loads a TrueType face from font_path, $R36S_FONT_PATH or the bundled TTF.
     * Text scales multiply the base pixel size before rasterization. */
    bool init(const Display *display, const char *font_path, int font_size = 17);
    void shutdown();

    /* Selects the window framebuffer and starts a 2D batch. */
    void begin();
    void clear(Color color);
    void rect(float x, float y, float w, float h,
        Color color);
    /* Draws a rectangle centered at (center_x, center_y), rotated clockwise by
     * angle radians. */
    void rect_rotated(float center_x, float center_y,
        float width, float height, float angle,
        Color color);
    /* Shifts subsequent draws, e.g. for screen shake. Flushes pending quads so
     * earlier geometry keeps the previous offset. Reset to (0, 0) before HUD. */
    void set_offset(float dx, float dy);
    void text(float x, float y, float scale,
        Color color, std::string_view text);
    /* Copies the target's RGB into the given rectangle in draw order.
     * Call between begin and end, after rendering the target in the same context. */
    void draw_target(const RenderTarget *target,
        float x, float y, float width, float height);
    float text_width(float scale, std::string_view text) const;
    void text_centered(float center_x, float y, float scale, Color color, std::string_view text);
    void text_right(float right_x, float y, float scale, Color color, std::string_view text);
    void end();

    int draw_calls() const;
    /* Reads the current back buffer and writes a 32-bit BMP. */
    bool screenshot(const char *path);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/* ------------------------------------------------------------------ */
/* 3D renderer                                                         */
/* ------------------------------------------------------------------ */

struct Vec3 {
    float x{};
    float y{};
    float z{};

    constexpr Vec3 operator+(Vec3 other) const
    {
        return {x + other.x, y + other.y, z + other.z};
    }

    constexpr Vec3 operator-(Vec3 other) const
    {
        return {x - other.x, y - other.y, z - other.z};
    }

    constexpr Vec3 operator*(float factor) const
    {
        return {x * factor, y * factor, z * factor};
    }
};

constexpr float dot(Vec3 a, Vec3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

constexpr Vec3 cross(Vec3 a, Vec3 b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

float length(Vec3 value);
Vec3 normalized(Vec3 value);

// Column-major storage for GLES uniforms. Default construction is identity.
struct Mat4 {
    std::array<float, 16> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

    Mat4 operator*(const Mat4 &right) const;
    static Mat4 perspective(float vertical_fov_radians, float aspect, float near_plane, float far_plane);
    static Mat4 look_at(Vec3 eye, Vec3 center, Vec3 up);
    static Mat4 translation(Vec3 offset);
    static Mat4 scale(float x, float y, float z);
    static Mat4 rotation_x(float radians);
    static Mat4 rotation_y(float radians);
    static Mat4 rotation_z(float radians);
};

/* One flat-shaded vertex: position, face normal and color. Duplicate vertices
 * per face instead of sharing them so the normal stays constant per face. */
struct Vertex3d {
    float x;
    float y;
    float z;
    float nx;
    float ny;
    float nz;
    float r;
    float g;
    float b;
};

struct Mesh3d {
    unsigned int buffer{};
    int vertex_count{};
};

enum class Blend {
    Opaque,
    Alpha,
    Additive
};

class Render3d {
public:
    Render3d();
    ~Render3d();
    Render3d(const Render3d &) = delete;
    Render3d &operator=(const Render3d &) = delete;

    /* The 3D pass owns depth testing and blending. Draw 3D first, then call
     * Gfx::begin for the HUD; the 2D layer re-establishes its own pipeline
     * state, so the two passes can share one frame. */
    bool init(const Display *display);
    void shutdown();
    /* Allocates an RGBA texture and a 16-bit depth buffer. Returns nullptr on error.
     * Create and destroy outside the frame loop with the renderer's context current.
     * linear selects bilinear sampling when compositing the target. */
    RenderTargetPtr create_target(int width, int height, bool linear);
    /* Selects the window framebuffer, enables depth testing, resets blending to
     * opaque and stores the camera and light. light_direction points toward the light. */
    void begin(const Mat4 *view_projection,
        Vec3 light_direction);
    /* The same pass rendered into target. nullptr selects the window framebuffer. */
    void begin_target(const RenderTarget *target,
        const Mat4 *view_projection, Vec3 light_direction);
    void clear(Color color);
    /* Fades geometry toward color between start and end view depth. Fog is
     * disabled when end <= start. */
    void set_fog(Color color,
        float start, float end);
    void set_blend(Blend blend);
    bool upload_mesh(std::span<const Vertex3d> vertices, Mesh3d &mesh);
    void free_mesh(Mesh3d *mesh);
    void draw_mesh(const Mesh3d *mesh,
        const Mat4 *model, Color tint);
    /* Streams a one-shot triangle list, e.g. billboards for bolts and particles.
     * Pass lit = false for effect geometry; vertex normals are then ignored. */
    void draw_triangles(std::span<const Vertex3d> vertices, const Mat4 &model, Color tint, bool lit);
    int draw_calls() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/* ------------------------------------------------------------------ */
/* Audio                                                               */
/* ------------------------------------------------------------------ */

class Sound {
public:
    Sound();
    ~Sound();
    Sound(const Sound &) = delete;
    Sound &operator=(const Sound &) = delete;

private:
    friend class Audio;
    struct Data;
    std::unique_ptr<Data> data_;
};

class Audio {
public:
    Audio();
    ~Audio();
    Audio(const Audio &) = delete;
    Audio &operator=(const Audio &) = delete;

    /* Opens a 48 kHz S16 stereo callback device with a 16-voice mixer.
     * Returns false when no audio backend exists. */
    bool open();
    void close();
    /* Effects prefer free voices, then steal the voice closest to finishing. */
    bool play_tone(float frequency_hz, float seconds, float volume);
    bool play_noise(float seconds, float volume);
    /* Loads and resamples 16-bit PCM WAV (1 or 2 channels). */
    bool load_wav(const char *path, Sound &sound);
    /* The mixer retains PCM for each active voice. */
    bool play_sound(const Sound &sound, float volume, bool loop);
    void flush();
    int active_voices() const;

private:
    struct Mixer;
    SDL_AudioDeviceID device_{};
    SDL_AudioSpec spec_{};
    std::unique_ptr<Mixer> mixer_;

    bool start_voice(double frequency_hz, double seconds, float volume, bool noise);
};

/* Loads and starts looping music. */
bool run_music(Audio &audio, const char *variable, float volume, Sound &sound);

} // namespace r36s

#endif
