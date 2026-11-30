#include "game.hpp"
#include "r36s_save.hpp"

#include <algorithm>

namespace salvage {
namespace {
void write_word(SaveBytes &bytes, std::size_t offset, std::uint32_t word)
{
    for (std::size_t index = 0; index < 4; ++index) {
        bytes[offset + index] = static_cast<std::byte>((word >> (index * 8)) & 255);
    }
}
std::uint32_t read_word(std::span<const std::byte> bytes, std::size_t offset)
{
    std::uint32_t word = 0;
    for (std::size_t index = 0; index < 4; ++index) {
        word |= std::to_integer<std::uint32_t>(bytes[offset + index]) << (index * 8);
    }
    return word;
}
std::uint32_t checksum(std::span<const std::byte> bytes)
{
    std::uint32_t value = 2166136261u;
    for (const auto byte : bytes) {
        value = (value ^ std::to_integer<std::uint32_t>(byte)) * 16777619u;
    }
    return value;
}
}

SaveBytes encode_profile(const Profile &profile)
{
    SaveBytes bytes{};
    bytes[0] = std::byte{'D'};
    bytes[1] = std::byte{'S'};
    bytes[2] = std::byte{'A'};
    bytes[3] = std::byte{'L'};
    write_word(bytes, 4, 1);
    const std::array fields{profile.credits, profile.oxygen_level, profile.cargo_level,
                            profile.engine_level, profile.relics, profile.dives,
                            profile.best_haul, profile.earnings};
    for (std::size_t index = 0; index < fields.size(); ++index) {
        write_word(bytes, 8 + index * 4, static_cast<std::uint32_t>(fields[index]));
    }
    write_word(bytes, 40, checksum(std::span{bytes}.first<40>()));
    return bytes;
}

std::optional<Profile> decode_profile(std::span<const std::byte> bytes)
{
    if (bytes.size() != SaveBytes{}.size() || read_word(bytes, 0) != 0x4c415344u ||
        read_word(bytes, 4) != 1 || read_word(bytes, 40) != checksum(bytes.first<40>())) {
        return std::nullopt;
    }
    std::array<int, 8> fields{};
    for (std::size_t index = 0; index < fields.size(); ++index) {
        const auto value = read_word(bytes, 8 + index * 4);
        if (value > 1000000u) return std::nullopt;
        fields[index] = static_cast<int>(value);
    }
    if (fields[1] > max_upgrade || fields[2] > max_upgrade || fields[3] > max_upgrade ||
        (fields[4] != 0 && fields[4] != 1 && fields[4] != 3 && fields[4] != 7)) {
        return std::nullopt;
    }
    return Profile{fields[0], fields[1], fields[2], fields[3], fields[4], fields[5],
                   fields[6], fields[7]};
}

Profile load_profile(const std::filesystem::path &path)
{
    // One extra byte distinguishes a valid record from a valid prefix plus garbage.
    std::array<std::byte, 45> bytes{};
    const auto size = r36s::save_read_at(path, bytes);
    return size ? decode_profile(std::span{bytes}.first(*size)).value_or(Profile{}) : Profile{};
}

bool save_profile(const std::filesystem::path &path, const Profile &profile)
{
    const auto bytes = encode_profile(profile);
    return r36s::save_write_at(path, bytes);
}
} // namespace salvage
