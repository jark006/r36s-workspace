/*
 * R36S SDL2 audio capability probe.
 *
 * Answers four questions before a game depends on sound:
 *   1. Which SDL audio driver and device does the firmware expose?
 *   2. Can a callback-mode device open, and at which spec?
 *   3. Does the callback fire at the real-time rate (no starvation)?
 *   4. How long does queued audio take to drain, i.e. how much latency
 *      does the device buffer add?
 *
 * The same tone is written to an optional WAV file so the waveform can be
 * checked on a host even when the probe runs headless over SSH.
 */

#include "r36s_runtime.hpp"
#include <algorithm>
#include <charconv>
#include <fstream>
#include <optional>
#include <vector>

#include <cinttypes>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

constexpr int DESIRED_FREQUENCY = 48000;
constexpr int DESIRED_SAMPLES = 1024;
constexpr int TONE_COUNT = 3;
constexpr int DEFAULT_SECONDS = 3;
constexpr int WAV_SECONDS = 2;
constexpr int QUEUE_SECONDS = 2;

constexpr double PI_VALUE = 3.14159265358979323846;
constexpr double TONE_DURATION = 0.4;
constexpr double SILENCE_DURATION = 0.3;
constexpr double FADE_SECONDS = 0.008;
constexpr double PEAK_AMPLITUDE = 0.35;

static const double TONE_FREQUENCIES[TONE_COUNT] = {440.0, 660.0, 880.0};

struct CallbackState {
    double sample_rate;
    int channels;
    uint64_t frame_index;
    uint64_t callbacks;
    uint64_t frames_written;
    bool seen_callback;
    uint64_t first_callback_stamp;
    uint64_t last_callback_stamp;
    uint64_t interval_min;
    uint64_t interval_max;
    uint64_t interval_sum;
    uint64_t interval_count;
};

static double cycle_seconds()
{
    return TONE_DURATION * TONE_COUNT + SILENCE_DURATION;
}

static double tone_frequency_at(double seconds)
{
    const double position = fmod(seconds, cycle_seconds());
    if (position < 0.0) {
        return 0.0;
    }
    if (position >= TONE_DURATION * TONE_COUNT) {
        return 0.0;
    }
    return TONE_FREQUENCIES[(int)(position / TONE_DURATION)];
}

static double tone_amplitude_at(double seconds)
{
    const double position = fmod(seconds, cycle_seconds());
    if (position < 0.0 || position >= TONE_DURATION * TONE_COUNT) {
        return 0.0;
    }
    const int index = (int)(position / TONE_DURATION);
    const double local = position - TONE_DURATION * static_cast<double>(index);
    double envelope = 1.0;
    if (local < FADE_SECONDS) {
        envelope = local / FADE_SECONDS;
    } else if (local > TONE_DURATION - FADE_SECONDS) {
        envelope = (TONE_DURATION - local) / FADE_SECONDS;
    }
    if (envelope <= 0.0) {
        return 0.0;
    }
    return sin(2.0 * PI_VALUE * TONE_FREQUENCIES[index] * seconds) *
           PEAK_AMPLITUDE * envelope;
}

static double ticks_to_ms(uint64_t ticks, uint64_t frequency)
{
    return static_cast<double>(ticks) * 1000.0 / static_cast<double>(frequency);
}

static void audio_callback(void *userdata, Uint8 *stream, int length)
{
    CallbackState *state = (CallbackState *)userdata;
    const uint64_t stamp = SDL_GetPerformanceCounter();
    if (!state->seen_callback) {
        state->seen_callback = true;
        state->first_callback_stamp = stamp;
    } else {
        const uint64_t interval = stamp - state->last_callback_stamp;
        if (interval < state->interval_min) state->interval_min = interval;
        if (interval > state->interval_max) state->interval_max = interval;
        state->interval_sum += interval;
        ++state->interval_count;
    }
    state->last_callback_stamp = stamp;

    const int frame_bytes = (int)sizeof(Sint16) * state->channels;
    const int frames = frame_bytes > 0 ? length / frame_bytes : 0;
    Sint16 *out = (Sint16 *)stream;
    for (int frame = 0; frame < frames; ++frame) {
        const double seconds =
            (double)(state->frame_index + static_cast<uint64_t>(frame)) / state->sample_rate;
        const Sint16 value = (Sint16)lrint(tone_amplitude_at(seconds) * 32767.0);
        for (int channel = 0; channel < state->channels; ++channel) {
            out[frame * state->channels + channel] = value;
        }
    }
    state->frame_index += static_cast<uint64_t>(frames);
    state->frames_written += static_cast<uint64_t>(frames);
    ++state->callbacks;
}

static void print_audio_environment()
{
    const int driver_count = SDL_GetNumAudioDrivers();
    printf("audio drivers (%d):", driver_count);
    for (int index = 0; index < driver_count; ++index) {
        printf(" %s", SDL_GetAudioDriver(index));
    }
    printf("\n");
    const char *current = SDL_GetCurrentAudioDriver();
    printf("current driver: %s\n", current != nullptr ? current : "(none)");

    const int device_count = SDL_GetNumAudioDevices(0);
    printf("playback devices (%d):", device_count);
    for (int index = 0; index < device_count; ++index) {
        const char *name = SDL_GetAudioDeviceName(index, 0);
        printf(" [%d] %s", index, name != nullptr ? name : "(unnamed)");
    }
    printf("\n");
}

class AudioDevice {
public:
    explicit AudioDevice(SDL_AudioDeviceID id) : id_(id) {}
    ~AudioDevice() { close(); }
    AudioDevice(const AudioDevice &) = delete;
    AudioDevice &operator=(const AudioDevice &) = delete;
    SDL_AudioDeviceID id() const { return id_; }
    void close()
    {
        if (id_) {
            SDL_CloseAudioDevice(id_);
            id_ = 0;
        }
    }

private:
    SDL_AudioDeviceID id_;
};

class ProbeDisplay {
public:
    bool open()
    {
#ifdef R36S_TARGET
        constexpr bool fullscreen = true;
#else
        constexpr bool fullscreen = false;
#endif
        if (!display_.open("R36S Audio Probe", 640, 480, fullscreen) || !gfx_.init(&display_, nullptr)) {
            return false;
        }
        input_.emplace();
        return true;
    }

    bool update(std::string_view phase, float progress)
    {
        if (!input_) {
            return true;
        }
        const auto now = SDL_GetTicks64();
        if (now < next_frame_) {
            return true;
        }
        next_frame_ = now + 50;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            canceled_ |= event.type == SDL_QUIT;
            input_->handle_event(event);
        }
        const auto &buttons = input_->end_frame().pressed;
        canceled_ |= buttons[r36s::Action::Back] || buttons[r36s::Action::Quit];
        if (canceled_) {
            return false;
        }

        const float center_x = static_cast<float>(display_.width) * 0.5f;
        const float center_y = static_cast<float>(display_.height) * 0.5f;
        constexpr r36s::Color white{0.89f, 0.93f, 0.96f, 1};
        constexpr r36s::Color cyan{0.28f, 0.89f, 0.79f, 1};
        gfx_.begin();
        gfx_.clear({0.06f, 0.10f, 0.15f, 1});
        gfx_.text_centered(center_x, center_y - 70, 2, white, "R36S AUDIO PROBE");
        gfx_.text_centered(center_x, center_y - 22, 1.3f, cyan, phase);
        gfx_.rect(center_x - 120, center_y + 22, 240, 8, {0.16f, 0.25f, 0.30f, 1});
        if (progress > 0) {
            gfx_.rect(center_x - 120, center_y + 22, 240 * std::min(progress, 1.0f), 8, cyan);
        }
        gfx_.text_centered(center_x, center_y + 58, 1, white, "B / ESC   Stop test");
        gfx_.end();
        SDL_GL_SwapWindow(display_.window);
        return true;
    }

    bool canceled() const { return canceled_; }

private:
    r36s::Display display_;
    r36s::Gfx gfx_;
    std::optional<r36s::InputDevice> input_;
    Uint64 next_frame_{};
    bool canceled_{};
};

static bool run_callback_phase(double seconds, CallbackState *state,
                               SDL_AudioSpec *obtained, ProbeDisplay &display)
{
    if (!display.update("Playing callback tones", 0)) {
        return false;
    }
    SDL_AudioSpec want{};
    want.freq = DESIRED_FREQUENCY;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = DESIRED_SAMPLES;
    want.callback = audio_callback;
    want.userdata = state;

    const uint64_t open_start = SDL_GetPerformanceCounter();
    AudioDevice device{SDL_OpenAudioDevice(
        nullptr, 0, &want, obtained,
        SDL_AUDIO_ALLOW_FREQUENCY_CHANGE | SDL_AUDIO_ALLOW_SAMPLES_CHANGE)};
    const uint64_t open_stamp = SDL_GetPerformanceCounter();
    if (device.id() == 0) {
        fprintf(stderr, "audio: SDL_OpenAudioDevice(callback) failed: %s\n",
                SDL_GetError());
        return false;
    }

    printf("audio: callback device spec freq=%d format=0x%04x channels=%d samples=%d\n",
           obtained->freq, static_cast<unsigned>(obtained->format), obtained->channels,
           obtained->samples);
    printf("audio: open took %.2f ms\n",
           ticks_to_ms(open_stamp - open_start, SDL_GetPerformanceFrequency()));

    state->sample_rate = static_cast<double>(obtained->freq);
    state->channels = obtained->channels;
    state->interval_min = UINT64_MAX;

    const uint64_t unpause_stamp = SDL_GetPerformanceCounter();
    SDL_PauseAudioDevice(device.id(), 0);

    const uint64_t run_start = SDL_GetPerformanceCounter();
    const uint64_t run_limit = SDL_GetPerformanceFrequency() * (uint64_t)(seconds + 2.0);
    while (SDL_GetPerformanceCounter() - run_start < run_limit) {
        SDL_Delay(5);
        const double elapsed = ticks_to_ms(SDL_GetPerformanceCounter() - run_start,
                                           SDL_GetPerformanceFrequency());
        if (!display.update("Playing callback tones", static_cast<float>(elapsed / (seconds * 1000.0)))) {
            return false;
        }
        SDL_LockAudioDevice(device.id());
        const bool waiting_for_callback = state->callbacks == 0;
        SDL_UnlockAudioDevice(device.id());
        if (waiting_for_callback && elapsed > 1500.0) {
            break;
        }
        if (elapsed >= seconds * 1000.0) {
            break;
        }
    }
    const uint64_t run_stamp = SDL_GetPerformanceCounter();
    SDL_PauseAudioDevice(device.id(), 1);
    device.close();

    const double run_ms = ticks_to_ms(run_stamp - run_start, SDL_GetPerformanceFrequency());
    const double expected_frames = static_cast<double>(obtained->freq) * run_ms / 1000.0;
    const double ratio = expected_frames > 0.0
                             ? static_cast<double>(state->frames_written) / expected_frames
                             : 0.0;
    const double average_interval =
        state->interval_count > 0
            ? ticks_to_ms(state->interval_sum / state->interval_count,
                          SDL_GetPerformanceFrequency())
            : 0.0;

    printf("audio: first callback after %.2f ms\n",
           state->seen_callback
               ? ticks_to_ms(state->first_callback_stamp - unpause_stamp,
                             SDL_GetPerformanceFrequency())
               : -1.0);
    printf("audio: callbacks=%" PRIu64 " frames=%" PRIu64 " expected=%.0f ratio=%.3f\n",
           state->callbacks, state->frames_written, expected_frames, ratio);
    printf("audio: callback interval avg=%.2f ms min=%.2f ms max=%.2f ms\n",
           average_interval,
           state->interval_count > 0
               ? ticks_to_ms(state->interval_min, SDL_GetPerformanceFrequency())
               : 0.0,
           ticks_to_ms(state->interval_max, SDL_GetPerformanceFrequency()));

    if (!state->seen_callback) {
        fprintf(stderr, "audio: no callback was ever invoked\n");
        return false;
    }
    if (ratio < 0.9 || ratio > 1.15) {
        fprintf(stderr, "audio: frame rate ratio outside 0.9..1.15, "
                        "device may be starved or resampled\n");
        return false;
    }
    return true;
}

static bool run_queue_phase(const SDL_AudioSpec *reference, ProbeDisplay &display)
{
    if (!display.update("Playing queued tones", 0)) {
        return false;
    }
    SDL_AudioSpec want{};
    SDL_AudioSpec obtained{};
    want.freq = reference->freq > 0 ? reference->freq : DESIRED_FREQUENCY;
    want.format = AUDIO_S16SYS;
    want.channels = reference->channels > 0 ? reference->channels : 2;
    want.samples = reference->samples > 0 ? reference->samples : DESIRED_SAMPLES;
    want.callback = nullptr;
    want.userdata = nullptr;

    AudioDevice device{SDL_OpenAudioDevice(
        nullptr, 0, &want, &obtained,
        SDL_AUDIO_ALLOW_FREQUENCY_CHANGE | SDL_AUDIO_ALLOW_SAMPLES_CHANGE)};
    if (device.id() == 0) {
        fprintf(stderr, "audio: SDL_OpenAudioDevice(queue) failed: %s\n",
                SDL_GetError());
        return false;
    }

    const uint64_t total_frames =
        (uint64_t)(static_cast<double>(obtained.freq) * static_cast<double>(QUEUE_SECONDS));
    const size_t byte_count =
        static_cast<size_t>(total_frames) * static_cast<size_t>(obtained.channels) * sizeof(Sint16);
    std::vector<Sint16> buffer(byte_count / sizeof(Sint16));
    for (uint64_t frame = 0; frame < total_frames; ++frame) {
        const double seconds = static_cast<double>(frame) / static_cast<double>(obtained.freq);
        const Sint16 value = (Sint16)lrint(tone_amplitude_at(seconds) * 32767.0);
        for (int channel = 0; channel < obtained.channels; ++channel) {
            buffer[frame * static_cast<uint64_t>(obtained.channels) + static_cast<uint64_t>(channel)] = value;
        }
    }

    if (SDL_QueueAudio(device.id(), buffer.data(), (Uint32)byte_count) != 0) {
        fprintf(stderr, "audio: SDL_QueueAudio failed: %s\n", SDL_GetError());
        return false;
    }

    const uint64_t unpause_stamp = SDL_GetPerformanceCounter();
    SDL_PauseAudioDevice(device.id(), 0);

    Uint32 queued = SDL_GetQueuedAudioSize(device.id());
    const Uint32 initial = queued;
    uint64_t first_decrease_stamp = 0;
    uint64_t drain_stamp = 0;
    const uint64_t limit = SDL_GetPerformanceFrequency() * (uint64_t)(QUEUE_SECONDS + 6);

    while (SDL_GetPerformanceCounter() - unpause_stamp < limit) {
        SDL_Delay(2);
        const Uint32 current = SDL_GetQueuedAudioSize(device.id());
        const uint64_t now = SDL_GetPerformanceCounter();
        if (first_decrease_stamp == 0 && current < initial) {
            first_decrease_stamp = now;
        }
        if (current == 0) {
            drain_stamp = now;
            break;
        }
        const float progress = initial ? 1.0f - static_cast<float>(current) / initial : 0.0f;
        if (!display.update("Playing queued tones", progress)) {
            return false;
        }
        queued = current;
    }
    SDL_PauseAudioDevice(device.id(), 1);
    device.close();

    if (drain_stamp == 0) {
        fprintf(stderr, "audio: queued audio did not drain (last=%u bytes)\n", queued);
        return false;
    }
    const double frequency = (double)SDL_GetPerformanceFrequency();
    const double start_latency_ms =
        first_decrease_stamp != 0
            ? ticks_to_ms(first_decrease_stamp - unpause_stamp, static_cast<uint64_t>(frequency))
            : -1.0;
    const double drain_ms = ticks_to_ms(drain_stamp - unpause_stamp, static_cast<uint64_t>(frequency));
    printf("audio: queue mode freq=%d channels=%d samples=%d queued=%u bytes\n",
           obtained.freq, obtained.channels, obtained.samples, initial);
    printf("audio: first consumption after %.2f ms\n", start_latency_ms);
    printf("audio: drain %.2f ms for %.2f s of audio (extra %.2f ms)\n",
           drain_ms, static_cast<double>(QUEUE_SECONDS), drain_ms - static_cast<double>(QUEUE_SECONDS) * 1000.0);
    return true;
}

static void put_u16le(uint8_t *cursor, uint16_t value)
{
    cursor[0] = (uint8_t)(value & 0xFFu);
    cursor[1] = (uint8_t)((value >> 8) & 0xFFu);
}

static void put_u32le(uint8_t *cursor, uint32_t value)
{
    cursor[0] = (uint8_t)(value & 0xFFu);
    cursor[1] = (uint8_t)((value >> 8) & 0xFFu);
    cursor[2] = (uint8_t)((value >> 16) & 0xFFu);
    cursor[3] = (uint8_t)((value >> 24) & 0xFFu);
}

static void wav_header(uint8_t header[44], uint32_t frequency, uint16_t channels,
                       uint32_t data_bytes)
{
    memcpy(header, "RIFF", 4);
    put_u32le(header + 4, 36u + data_bytes);
    memcpy(header + 8, "WAVE", 4);
    memcpy(header + 12, "fmt ", 4);
    put_u32le(header + 16, 16u);
    put_u16le(header + 20, 1u);
    put_u16le(header + 22, channels);
    put_u32le(header + 24, frequency);
    put_u32le(header + 28, frequency * static_cast<uint32_t>(channels) * 2u);
    put_u16le(header + 32, (uint16_t)(channels * 2u));
    put_u16le(header + 34, 16u);
    memcpy(header + 36, "data", 4);
    put_u32le(header + 40, data_bytes);
}

static bool write_wav(const char *path, int frequency, int channels, double seconds)
{
    if (frequency <= 0 || channels <= 0 || channels > 8) {
        return false;
    }
    const uint64_t frames = (uint64_t)(static_cast<double>(frequency) * seconds);
    const uint32_t data_bytes =
        (uint32_t)(frames * static_cast<uint64_t>(channels) * (uint64_t)sizeof(Sint16));
    std::vector<Sint16> samples(data_bytes / sizeof(Sint16));
    for (uint64_t frame = 0; frame < frames; ++frame) {
        const double t = static_cast<double>(frame) / static_cast<double>(frequency);
        const Sint16 value = (Sint16)lrint(tone_amplitude_at(t) * 32767.0);
        for (int channel = 0; channel < channels; ++channel) {
            samples[frame * static_cast<uint64_t>(channels) + static_cast<uint64_t>(channel)] = value;
        }
    }

    std::ofstream file(path, std::ios::binary);
    std::array<uint8_t, 44> header{};
    wav_header(header.data(), static_cast<uint32_t>(frequency), static_cast<uint16_t>(channels), data_bytes);
    file.write(reinterpret_cast<const char *>(header.data()), header.size());
    file.write(reinterpret_cast<const char *>(samples.data()), data_bytes);
    file.close();
    return static_cast<bool>(file);
}

static int self_test()
{
    int failures = 0;
    if (tone_frequency_at(0.1) != 440.0) ++failures;
    if (tone_frequency_at(0.5) != 660.0) ++failures;
    if (tone_frequency_at(0.9) != 880.0) ++failures;
    if (tone_frequency_at(1.3) != 0.0) ++failures;

    double peak = 0.0;
    for (int index = 0; index < 2000; ++index) {
        const double t = 0.4 + static_cast<double>(index) / 48000.0;
        const double amplitude = fabs(tone_amplitude_at(t));
        if (amplitude > peak) peak = amplitude;
    }
    if (peak > PEAK_AMPLITUDE + 1e-6 || peak < PEAK_AMPLITUDE * 0.9) ++failures;
    if (fabs(tone_amplitude_at(0.0)) > 1e-9) ++failures;
    if (tone_amplitude_at(1.3) != 0.0) ++failures;

    uint8_t header[44];
    wav_header(header, 48000, 2, 96000);
    if (memcmp(header, "RIFF", 4) != 0) ++failures;
    if (memcmp(header + 8, "WAVE", 4) != 0) ++failures;
    if (memcmp(header + 36, "data", 4) != 0) ++failures;
    const uint32_t riff_size = static_cast<uint32_t>(header[4]) | (static_cast<uint32_t>(header[5]) << 8) |
                               (static_cast<uint32_t>(header[6]) << 16) | (static_cast<uint32_t>(header[7]) << 24);
    if (riff_size != 36u + 96000u) ++failures;
    const uint16_t channels = (uint16_t)(header[22] | (header[23] << 8));
    if (channels != 2) ++failures;

    printf("self-test: %s\n", failures == 0 ? "ok" : "failed");
    return failures == 0 ? 0 : 1;
}

static double env_seconds(const char *name, double fallback)
{
    const auto *value = r36s::env_string(name);
    if (!value) {
        return fallback;
    }
    const std::string_view text{value};
    double parsed{};
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, parsed);
    return result.ec == std::errc{} && result.ptr == end && parsed >= 0.2 && parsed <= 30.0
        ? parsed : fallback;
}

static void usage(const char *program)
{
    printf("usage: %s [--self-test] [--visual | --headless] [--help]\n"
           "  env R36S_AUDIO_PROBE_SECONDS  callback test length (default %d)\n"
           "  env R36S_AUDIO_PROBE_WAV      write the test tone to a WAV file\n",
           program, DEFAULT_SECONDS);
}

int main(int argc, char **argv)
{
    const char *wav_path = getenv("R36S_AUDIO_PROBE_WAV");
    bool show_display = false;
#ifdef R36S_TARGET
    const char *video_driver = r36s::env_string("SDL_VIDEODRIVER");
    show_display = video_driver && std::string_view{video_driver} == "KMSDRM" &&
        (!wav_path || !wav_path[0]);
#endif
    for (int index = 1; index < argc; ++index) {
        if (std::string_view{argv[index]} == "--self-test") {
            return self_test();
        }
        if (std::string_view{argv[index]} == "--help" || std::string_view{argv[index]} == "-h") {
            usage(argv[0]);
            return 0;
        }
        if (std::string_view{argv[index]} == "--visual" || std::string_view{argv[index]} == "--headless") {
            show_display = std::string_view{argv[index]} == "--visual";
            continue;
        }
        fprintf(stderr, "unknown argument: %s\n", argv[index]);
        usage(argv[0]);
        return 2;
    }

    const r36s::SdlSession sdl{SDL_INIT_AUDIO};
    if (!sdl) {
        return 1;
    }
    print_audio_environment();
    ProbeDisplay display;
    if (show_display && !display.open()) {
        fprintf(stderr, "audio: status display unavailable: %s\n", SDL_GetError());
        return 1;
    }

    const double seconds = env_seconds("R36S_AUDIO_PROBE_SECONDS", DEFAULT_SECONDS);
    CallbackState state{};
    SDL_AudioSpec obtained{};

    const bool callback_ok = run_callback_phase(seconds, &state, &obtained, display);
    const bool queue_ok = callback_ok && run_queue_phase(&obtained, display);
    if (display.canceled()) {
        puts("audio probe: canceled");
        return 0;
    }

    bool wav_ok = true;
    if (wav_path != nullptr && wav_path[0] != '\0') {
        const int frequency = obtained.freq > 0 ? obtained.freq : DESIRED_FREQUENCY;
        const int channels = obtained.channels > 0 ? obtained.channels : 2;
        wav_ok = write_wav(wav_path, frequency, channels, static_cast<double>(WAV_SECONDS));
        if (wav_ok) {
            printf("wav: wrote %s (%d Hz, %d channels, %d s)\n",
                   wav_path, frequency, channels, WAV_SECONDS);
        } else {
            fprintf(stderr, "wav: could not write %s\n", wav_path);
        }
    }

    const bool ok = callback_ok && queue_ok && wav_ok;
    printf("audio probe: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
