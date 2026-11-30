#include "r36s_runtime.hpp"

#include <charconv>
#include <cctype>
#include <cstdlib>
#include <string_view>

namespace r36s {

int env_int(const char *name, int fallback, int minimum, int maximum)
{
    const auto *value = env_string(name);
    if (!value) {
        return fallback;
    }
    std::string_view text{value};
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) {
        text.remove_prefix(1);
    }
    if (text.starts_with('+')) {
        text.remove_prefix(1);
        if (text.starts_with('-')) {
            return fallback;
        }
    }
    int parsed{};
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, parsed);
    return result.ec == std::errc{} && result.ptr == end && parsed >= minimum && parsed <= maximum
        ? parsed : fallback;
}

bool env_flag(const char *name)
{
    const auto *value = env_string(name);
    return value && std::string_view{value} != "0";
}

const char *env_string(const char *name)
{
    const auto *value = name ? std::getenv(name) : nullptr;
    return value && *value ? value : nullptr;
}

} // namespace r36s
