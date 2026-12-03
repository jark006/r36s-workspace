#ifndef LUNAR_RELAY_AUDIO_HPP
#define LUNAR_RELAY_AUDIO_HPP

#include "game.hpp"
#include "r36s_runtime.hpp"

namespace lunar {

void sound_events(r36s::Audio &audio, const Events &events);
void sound_preview(r36s::Audio &audio);

} // namespace lunar

#endif
