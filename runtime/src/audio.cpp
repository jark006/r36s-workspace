#include "r36s_runtime.hpp"

#include <algorithm>
#include <array>
#include <new>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace r36s {

namespace {

constexpr int MAX_VOICES = 16;
constexpr int MAX_CALLBACK_FRAMES = 16384;
constexpr int MAX_SOUND_FRAMES = 10000000;

constexpr double TWO_PI = 6.28318530717958647692;
constexpr int DESIRED_FREQUENCY = 48000;
constexpr int DESIRED_SAMPLES = 1024;

enum VoiceKind {
    VOICE_TONE,
    VOICE_NOISE,
    VOICE_SAMPLE
};

struct Voice {
    bool active;
    VoiceKind kind;
    uint32_t noise_state;
    double phase;
    double phase_step;
    uint64_t frames_left;
    uint64_t total_frames;
    uint64_t fade_frames;
    float volume;
    std::shared_ptr<const Sint16[]> samples;
    uint32_t sample_frames;
    uint32_t sample_position;
    bool loop;
};

} // namespace

struct Audio::Mixer {
    int channels{};
    std::array<Voice, MAX_VOICES> voices{};
    std::unique_ptr<int32_t[]> scratch;

    static void callback(void *userdata, Uint8 *stream, int length);
    Voice *allocate_voice();
};

struct Sound::Data {
    std::shared_ptr<const Sint16[]> samples;
    uint32_t frames;
};

static double voice_envelope(uint64_t elapsed, uint64_t remaining,
                             uint64_t fade_frames)
{
    if (fade_frames == 0) {
        return 1.0;
    }
    if (elapsed < fade_frames) {
        return static_cast<double>(elapsed) / static_cast<double>(fade_frames);
    }
    if (remaining < fade_frames) {
        return static_cast<double>(remaining) / static_cast<double>(fade_frames);
    }
    return 1.0;
}

void Audio::Mixer::callback(void *userdata, Uint8 *stream, int length)
{
    auto *mixer = static_cast<Mixer *>(userdata);
    const int channels = mixer->channels;
    Sint16 *output = (Sint16 *)stream;
    std::fill_n(stream, length, Uint8{});
    if (channels <= 0) {
        return;
    }
    const int frames = length / ((int)sizeof(Sint16) * channels);
    if (frames <= 0 || frames > MAX_CALLBACK_FRAMES) {
        return;
    }

    const size_t sample_count = static_cast<size_t>(frames) * static_cast<size_t>(channels);
    std::fill_n(mixer->scratch.get(), sample_count, 0);

    for (int index = 0; index < MAX_VOICES; ++index) {
        Voice *voice = &mixer->voices[index];
        if (!voice->active) {
            continue;
        }

        if (voice->kind == VOICE_SAMPLE) {
            for (int frame = 0; frame < frames; ++frame) {
                if (voice->sample_position >= voice->sample_frames) {
                    voice->active = false;
                    break;
                }
                const uint64_t elapsed = voice->sample_position;
                const uint64_t remaining =
                    voice->sample_frames - voice->sample_position;
                double envelope =
                    voice_envelope(elapsed, remaining, voice->fade_frames);
                if (voice->loop && elapsed >= voice->fade_frames) {
                    envelope = 1.0;
                }
                const Sint16 *source =
                    voice->samples.get() + static_cast<size_t>(voice->sample_position) * 2u;
                const double left =
                    static_cast<double>(source[0]) * static_cast<double>(voice->volume) * envelope;
                const double right =
                    static_cast<double>(source[1]) * static_cast<double>(voice->volume) * envelope;
                if (channels >= 2) {
                    mixer->scratch[static_cast<size_t>(frame) * static_cast<size_t>(channels)] +=
                        static_cast<int32_t>(left);
                    mixer->scratch[static_cast<size_t>(frame) * static_cast<size_t>(channels) + 1] +=
                        static_cast<int32_t>(right);
                } else {
                    mixer->scratch[static_cast<size_t>(frame)] += (int32_t)((left + right) * 0.5);
                }
                ++voice->sample_position;
                if (voice->sample_position >= voice->sample_frames) {
                    if (voice->loop) {
                        voice->sample_position = 0;
                    } else {
                        voice->active = false;
                        break;
                    }
                }
            }
            continue;
        }

        for (int frame = 0; frame < frames; ++frame) {
            if (voice->frames_left == 0) {
                voice->active = false;
                break;
            }
            const uint64_t elapsed = voice->total_frames - voice->frames_left;
            const double envelope = voice_envelope(
                elapsed, voice->frames_left, voice->fade_frames);
            double raw;
            if (voice->kind == VOICE_NOISE) {
                voice->noise_state =
                    voice->noise_state * 1664525u + 1013904223u;
                raw = (double)((voice->noise_state >> 8) & 0xFFFFu) / 32767.5 -
                      1.0;
            } else {
                raw = sin(voice->phase);
                voice->phase += voice->phase_step;
                if (voice->phase >= TWO_PI) {
                    voice->phase -= TWO_PI;
                }
            }
            const double sample =
                raw * static_cast<double>(voice->volume) * envelope * 32767.0;
            const int32_t value = static_cast<int32_t>(sample);
            for (int channel = 0; channel < channels; ++channel) {
                mixer->scratch[static_cast<size_t>(frame) * static_cast<size_t>(channels) +
                               static_cast<size_t>(channel)] += value;
            }
            --voice->frames_left;
        }
    }

    for (size_t index = 0; index < sample_count; ++index) {
        int32_t value = mixer->scratch[index];
        if (value > 32767) value = 32767;
        if (value < -32768) value = -32768;
        output[index] = static_cast<Sint16>(value);
    }
}

Sound::Sound() = default;
Sound::~Sound() = default;

Audio::Audio() = default;
Audio::~Audio()
{
    close();
}

bool Audio::open()
{
    close();
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "audio: SDL audio initialization failed: %s\n", SDL_GetError());
        return false;
    }

    mixer_.reset(new (std::nothrow) Mixer{});
    if (mixer_ == nullptr) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }

    SDL_AudioSpec want{};
    want.freq = DESIRED_FREQUENCY;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = DESIRED_SAMPLES;
    want.callback = Mixer::callback;
    want.userdata = mixer_.get();

    device_ = SDL_OpenAudioDevice(
        nullptr, 0, &want, &spec_,
        SDL_AUDIO_ALLOW_FREQUENCY_CHANGE | SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
    if (device_ == 0) {
        fprintf(stderr, "audio: device open failed: %s\n", SDL_GetError());
        close();
        return false;
    }

    mixer_->channels = spec_.channels;
    mixer_->scratch.reset(new (std::nothrow) int32_t[MAX_CALLBACK_FRAMES * spec_.channels]);
    if (mixer_->scratch == nullptr || spec_.channels == 0) {
        close();
        return false;
    }
    SDL_PauseAudioDevice(device_, 0);
    return true;
}

void Audio::close()
{
    if (mixer_ == nullptr) {
        return;
    }
    if (device_ != 0) {
        SDL_PauseAudioDevice(device_, 1);
        SDL_CloseAudioDevice(device_);
    }
    device_ = 0;
    spec_ = {};
    mixer_.reset();
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

Voice *Audio::Mixer::allocate_voice()
{
    for (int index = 0; index < MAX_VOICES; ++index) {
        if (!voices[index].active) {
            return &voices[index];
        }
    }

    Voice *best = nullptr;
    uint64_t best_remaining = UINT64_MAX;
    for (int index = 0; index < MAX_VOICES; ++index) {
        Voice *voice = &voices[index];
        if (voice->kind == VOICE_SAMPLE && voice->loop) {
            continue;
        }
        const uint64_t remaining = voice->kind == VOICE_SAMPLE
                                       ? voice->sample_frames - voice->sample_position
                                       : voice->frames_left;
        if (best == nullptr || remaining < best_remaining) {
            best = voice;
            best_remaining = remaining;
        }
    }
    return best != nullptr ? best : &voices[0];
}

bool Audio::start_voice(double frequency_hz, double seconds,
                        float volume, bool noise)
{
    if (device_ == 0 ||
        mixer_ == nullptr || spec_.freq <= 0) {
        return false;
    }
    if (seconds <= 0.0) {
        return false;
    }
    if (volume <= 0.0f) {
        return true;
    }
    if (volume > 1.0f) volume = 1.0f;
    if (seconds > 10.0) seconds = 10.0;
    if (!noise) {
        if (frequency_hz <= 0.0) {
            return false;
        }
        if (frequency_hz > 8000.0) frequency_hz = 8000.0;
    }

    auto *mixer = mixer_.get();
    const double rate = static_cast<double>(spec_.freq);
    const uint64_t total_frames = (uint64_t)(seconds * rate);
    if (total_frames == 0) {
        return false;
    }

    SDL_LockAudioDevice(device_);
    Voice *voice = mixer->allocate_voice();
    voice->active = true;
    voice->kind = noise ? VOICE_NOISE : VOICE_TONE;
    voice->noise_state = (uint32_t)SDL_GetPerformanceCounter() | 1u;
    voice->phase = 0.0;
    voice->phase_step = noise ? 0.0 : TWO_PI * frequency_hz / rate;
    voice->total_frames = total_frames;
    voice->frames_left = total_frames;
    uint64_t fade = (uint64_t)(rate * 0.005);
    if (fade > total_frames / 2) {
        fade = total_frames / 2;
    }
    voice->fade_frames = fade;
    voice->volume = volume;
    voice->samples = nullptr;
    voice->sample_frames = 0;
    voice->sample_position = 0;
    voice->loop = false;
    SDL_UnlockAudioDevice(device_);
    return true;
}

bool Audio::play_tone(float frequency_hz, float seconds,
                          float volume)
{
    if (frequency_hz <= 0.0f) {
        return false;
    }
    return start_voice(static_cast<double>(frequency_hz), static_cast<double>(seconds), volume,
                       false);
}

bool Audio::play_noise(float seconds, float volume)
{
    return start_voice(0.0, static_cast<double>(seconds), volume, true);
}

bool Audio::play_sound(const Sound &sound,
                           float volume, bool loop)
{
    if (device_ == 0 ||
        mixer_ == nullptr || spec_.freq <= 0 ||
        sound.data_ == nullptr) {
        return false;
    }
    if (volume <= 0.0f) {
        return true;
    }
    if (volume > 1.0f) volume = 1.0f;

    const auto *data = sound.data_.get();
    if (data->frames == 0) {
        return false;
    }

    auto *mixer = mixer_.get();
    const double rate = static_cast<double>(spec_.freq);
    uint64_t fade = (uint64_t)(rate * 0.005);
    if (fade > data->frames / 2) {
        fade = data->frames / 2;
    }

    SDL_LockAudioDevice(device_);
    Voice *voice = mixer->allocate_voice();
    voice->active = true;
    voice->kind = VOICE_SAMPLE;
    voice->noise_state = 0;
    voice->phase = 0.0;
    voice->phase_step = 0.0;
    voice->frames_left = 0;
    voice->total_frames = 0;
    voice->fade_frames = fade;
    voice->volume = volume;
    voice->samples = data->samples;
    voice->sample_frames = data->frames;
    voice->sample_position = 0;
    voice->loop = loop;
    SDL_UnlockAudioDevice(device_);
    return true;
}

void Audio::flush()
{
    if (device_ == 0 || mixer_ == nullptr) {
        return;
    }
    auto *mixer = mixer_.get();
    SDL_LockAudioDevice(device_);
    mixer->voices = {};
    SDL_UnlockAudioDevice(device_);
}

int Audio::active_voices() const
{
    if (device_ == 0 || mixer_ == nullptr) {
        return 0;
    }
    auto *mixer = mixer_.get();
    SDL_LockAudioDevice(device_);
    int count = 0;
    for (int index = 0; index < MAX_VOICES; ++index) {
        if (mixer->voices[index].active) {
            ++count;
        }
    }
    SDL_UnlockAudioDevice(device_);
    return count;
}

static uint16_t read_le16(const uint8_t *cursor)
{
    return (uint16_t)(cursor[0] | (cursor[1] << 8));
}

static uint32_t read_le32(const uint8_t *cursor)
{
    return static_cast<uint32_t>(cursor[0]) | (static_cast<uint32_t>(cursor[1]) << 8) |
           (static_cast<uint32_t>(cursor[2]) << 16) | (static_cast<uint32_t>(cursor[3]) << 24);
}

static Sint16 read_s16le(const uint8_t *cursor)
{
    return (Sint16)(uint16_t)(cursor[0] | (cursor[1] << 8));
}

static Sint16 lerp_sample(Sint16 first, Sint16 second, double fraction)
{
    const double value = static_cast<double>(first) + (static_cast<double>(second) - static_cast<double>(first)) * fraction;
    if (value > 32767.0) return 32767;
    if (value < -32768.0) return -32768;
    return (Sint16)lrint(value);
}

bool Audio::load_wav(const char *path, Sound &sound)
{
    if (device_ == 0 || spec_.freq <= 0 || path == nullptr) {
        return false;
    }

    size_t size = 0;
    const SdlPtr<void, SDL_free> file{SDL_LoadFile(path, &size)};
    if (file == nullptr) {
        fprintf(stderr, "audio: cannot read %s: %s\n", path, SDL_GetError());
        return false;
    }

    if (size < 44) return false;
    const uint8_t *bytes = static_cast<const uint8_t *>(file.get());
    if (memcmp(bytes, "RIFF", 4) != 0 || memcmp(bytes + 8, "WAVE", 4) != 0) {
        return false;
    }

    int channels = 0;
    int bits = 0;
    int format = 0;
    uint32_t sample_rate = 0;
    const uint8_t *pcm = nullptr;
    uint32_t pcm_size = 0;

    size_t offset = 12;
    while (offset + 8 <= size) {
        const uint8_t *identifier = bytes + offset;
        const uint32_t chunk_size = read_le32(bytes + offset + 4);
        const size_t body = offset + 8;
        if (chunk_size > size - body) {
            break;
        }
        if (memcmp(identifier, "fmt ", 4) == 0 && chunk_size >= 16) {
            format = read_le16(bytes + body);
            channels = read_le16(bytes + body + 2);
            sample_rate = read_le32(bytes + body + 4);
            bits = read_le16(bytes + body + 14);
        } else if (memcmp(identifier, "data", 4) == 0) {
            pcm = bytes + body;
            pcm_size = chunk_size;
        }
        offset = body + chunk_size + (chunk_size & 1u);
    }

    if (format != 1 || bits != 16 || (channels != 1 && channels != 2) ||
        sample_rate == 0 || pcm == nullptr) {
        fprintf(stderr, "audio: %s must be 16-bit PCM WAV, mono or stereo\n",
                path);
        return false;
    }
    const uint64_t source_frames =
        pcm_size / (static_cast<uint64_t>(channels) * sizeof(Sint16));
    if (source_frames == 0) {
        return false;
    }
    const uint32_t device_rate = static_cast<uint32_t>(spec_.freq);
    const uint64_t output_frames = (uint64_t)(
        static_cast<double>(source_frames) * static_cast<double>(device_rate) / static_cast<double>(sample_rate));
    if (output_frames == 0 || output_frames > MAX_SOUND_FRAMES) {
        fprintf(stderr, "audio: %s is too long for the sound cache\n", path);
        return false;
    }

    std::unique_ptr<Sint16[]> output{new (std::nothrow) Sint16[2u * output_frames]};
    if (output == nullptr) {
        return false;
    }
    for (uint64_t frame = 0; frame < output_frames; ++frame) {
        const double position =
            static_cast<double>(frame) * static_cast<double>(sample_rate) / static_cast<double>(device_rate);
        uint64_t index = static_cast<uint64_t>(position);
        if (index >= source_frames) {
            index = source_frames - 1;
        }
        const uint64_t next = index + 1 < source_frames ? index + 1 : index;
        const double fraction = position - static_cast<double>(index);
        const uint8_t *first = pcm + index * static_cast<uint64_t>(channels) * 2u;
        const uint8_t *second = pcm + next * static_cast<uint64_t>(channels) * 2u;
        Sint16 left;
        Sint16 right;
        if (channels == 2) {
            left = lerp_sample(read_s16le(first), read_s16le(second), fraction);
            right = lerp_sample(read_s16le(first + 2), read_s16le(second + 2),
                                fraction);
        } else {
            left = right = lerp_sample(read_s16le(first), read_s16le(second),
                                       fraction);
        }
        output[frame * 2u] = left;
        output[frame * 2u + 1u] = right;
    }

    auto data = std::unique_ptr<Sound::Data>{new (std::nothrow) Sound::Data{}};
    if (data == nullptr) {
        return false;
    }
    // Release PCM on the main thread when a voice is recycled or the mixer closes.
    try {
        data->samples = std::move(output);
    } catch (const std::bad_alloc &) {
        return false;
    }
    data->frames = static_cast<uint32_t>(output_frames);
    sound.data_ = std::move(data);
    return true;
}

} // namespace r36s
