#include "r36s_runtime.hpp"

#include <algorithm>

namespace r36s {

Clock::Clock()
{
    reset();
}

void Clock::reset()
{
    frequency_ = SDL_GetPerformanceFrequency();
    last_stamp_ = SDL_GetPerformanceCounter();
    smoothed_ms_ = 16.0;
}

double Clock::tick()
{
    if (frequency_ == 0) {
        return 0.0;
    }
    const auto now = SDL_GetPerformanceCounter();
    const double seconds = static_cast<double>(now - last_stamp_) / static_cast<double>(frequency_);
    last_stamp_ = now;
    const double delta = std::min(seconds, 0.25);
    smoothed_ms_ = std::max(smoothed_ms_ * 0.9 + delta * 1000.0 * 0.1, 0.1);
    return delta;
}

} // namespace r36s
