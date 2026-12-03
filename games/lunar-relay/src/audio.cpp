#include "audio.hpp"

namespace lunar {

void sound_events(r36s::Audio &audio, const Events &events)
{
    if (events.pickup) {
        audio.play_tone(880, 0.08f, 0.20f);
        audio.play_tone(1320, 0.14f, 0.12f);
    }
    if (events.deliver) {
        audio.play_tone(520, 0.10f, 0.20f);
        audio.play_tone(780, 0.18f, 0.12f);
    }
    if (events.online) {
        audio.play_tone(440, 0.45f, 0.16f);
        audio.play_tone(660, 0.50f, 0.12f);
        audio.play_tone(880, 0.60f, 0.10f);
    }
    if (events.salvage) {
        audio.play_tone(1500, 0.06f, 0.10f);
        audio.play_tone(2000, 0.05f, 0.06f);
    }
    if (events.warning) {
        audio.play_tone(660, 0.12f, 0.16f);
    }
    if (events.flare) {
        audio.play_noise(0.7f, 0.30f);
        audio.play_tone(120, 0.5f, 0.22f);
    }
    if (events.quake) {
        audio.play_noise(1.0f, 0.32f);
        audio.play_tone(90, 0.8f, 0.18f);
    }
    if (events.probe) {
        audio.play_noise(0.2f, 0.28f);
        audio.play_tone(160, 0.2f, 0.18f);
    }
    if (events.drop) {
        audio.play_tone(300, 0.12f, 0.12f);
    }
    if (events.dust) {
        audio.play_noise(0.3f, 0.12f);
    }
    if (events.cold) {
        audio.play_tone(400, 0.3f, 0.08f);
    }
    if (events.storm) {
        audio.play_noise(1.5f, 0.18f);
    }
    if (events.low_time) {
        audio.play_tone(880, 0.25f, 0.16f);
        audio.play_tone(880, 0.25f, 0.16f);
    }
    if (events.fail) {
        audio.play_tone(220, 0.6f, 0.20f);
        audio.play_tone(165, 0.8f, 0.16f);
    }
    if (events.win) {
        audio.play_tone(523, 1.2f, 0.16f);
        audio.play_tone(659, 1.2f, 0.12f);
        audio.play_tone(784, 1.2f, 0.10f);
        audio.play_tone(1046, 0.6f, 0.08f);
    }
    if (events.upgrade) {
        audio.play_tone(700, 0.10f, 0.16f);
        audio.play_tone(1050, 0.22f, 0.12f);
    }
    if (events.ui_move) {
        audio.play_tone(660, 0.04f, 0.08f);
    }
    if (events.ui_confirm) {
        audio.play_tone(880, 0.08f, 0.12f);
    }
    if (events.ui_back) {
        audio.play_tone(440, 0.08f, 0.10f);
    }
}

void sound_preview(r36s::Audio &audio)
{
    Events events;
    events.pickup = events.online = events.warning = events.salvage = events.upgrade = true;
    sound_events(audio, events);
}

} // namespace lunar
