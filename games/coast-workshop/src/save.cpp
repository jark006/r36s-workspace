#include "game.hpp"
#include "r36s_save.hpp"

#include <bit>
#include <cmath>

namespace workshop {
namespace {

constexpr std::uint32_t signature = 0x4b575343; // CSWK
constexpr std::uint32_t version = 1;
constexpr std::size_t payload_size = 8 + 6 * 8 + 8 * 4 + job_count;
using Record = std::array<std::byte, payload_size + 4>;

std::uint32_t checksum(std::span<const std::byte> bytes)
{
    std::uint32_t hash = 2166136261u;
    for (const auto byte : bytes) {
        hash = (hash ^ std::to_integer<unsigned>(byte)) * 16777619u;
    }
    return hash;
}

bool valid(const Progress &progress)
{
    constexpr auto job_mask = (std::uint64_t{1} << job_count) - 1;
    constexpr auto find_mask = (std::uint64_t{1} << find_count) - 1;
    constexpr auto region_mask = (std::uint64_t{1} << districts) - 1;
    const auto [x, y] = progress.player;
    if (progress.district < 0 || progress.district >= districts ||
        progress.facing < 0 || progress.facing > 3 || progress.slot < 0 || progress.slot > 2 ||
        progress.spares < 0 || progress.spares > find_count * 2 + job_count ||
        !std::isfinite(x) || !std::isfinite(y) || x < 14 || x > land_width - 14 ||
        y < 14 || y > land_height - 14 || solid(progress.district, {x, y}) ||
        ((progress.repaired | progress.inspected) & ~job_mask) ||
        ((progress.cards | progress.crates) & ~find_mask) ||
        ((progress.visited | progress.stops) & ~region_mask) ||
        (progress.repaired & ~progress.inspected) || (progress.stops & ~progress.visited) ||
        !has(progress.visited, 0) || !has(progress.visited, progress.district) ||
        (has(progress.repaired, lighthouse) && !has(progress.repaired, generator))) {
        return false;
    }
    const auto unfinished = [&](int index) {
        return index == no_job || (index >= 0 && index < job_count &&
            !has(progress.repaired, index) && has(progress.visited, index / jobs_per_district));
    };
    if (!unfinished(progress.pinned) || !unfinished(progress.active) ||
        (progress.active != no_job && (progress.active / jobs_per_district != progress.district ||
                                      !has(progress.inspected, progress.active) ||
                                      (progress.active == lighthouse && !has(progress.repaired, generator))))) {
        return false;
    }
    for (int index = 0; index < job_count; ++index) {
        if (progress.boards[index] > 63 ||
            (has(progress.repaired, index) && progress.boards[index] != jobs[index].target)) {
            return false;
        }
    }
    return true;
}

} // namespace

bool save_progress(const std::filesystem::path &path, const Progress &progress)
{
    if (!valid(progress)) {
        return false;
    }
    Record bytes{};
    std::size_t offset = 0;
    const auto put = [&]<typename UInt>(UInt value) {
        for (std::size_t byte = 0; byte < sizeof(UInt); ++byte) {
            bytes[offset++] = std::byte((value >> (byte * 8)) & 0xffu);
        }
    };
    put(signature);
    put(version);
    for (const auto bits : {progress.repaired, progress.inspected, progress.cards,
                           progress.crates, progress.visited, progress.stops}) {
        put(bits);
    }
    put(std::bit_cast<std::uint32_t>(progress.player.x));
    put(std::bit_cast<std::uint32_t>(progress.player.y));
    for (const int value : {progress.district, progress.facing, progress.spares, progress.pinned + 1,
                            progress.active + 1, progress.slot}) {
        put(static_cast<std::uint32_t>(value));
    }
    for (const auto value : progress.boards) {
        put(value);
    }
    put(checksum(std::span{bytes}.first(payload_size)));
    return r36s::save_write_at(path, bytes);
}

std::optional<Progress> load_progress(const std::filesystem::path &path)
{
    std::array<std::byte, Record{}.size() + 1> bytes{};
    if (r36s::save_read_at(path, bytes) != Record{}.size()) {
        return std::nullopt;
    }
    std::size_t offset = payload_size;
    const auto get = [&](int size) {
        std::uint64_t value = 0;
        for (int byte = 0; byte < size; ++byte) {
            value |= std::to_integer<std::uint64_t>(bytes[offset++]) << (byte * 8);
        }
        return value;
    };
    if (get(4) != checksum(std::span{bytes}.first(payload_size))) {
        return std::nullopt;
    }
    offset = 0;
    if (get(4) != signature || get(4) != version) {
        return std::nullopt;
    }
    Progress progress;
    progress.repaired = get(8);
    progress.inspected = get(8);
    progress.cards = get(8);
    progress.crates = get(8);
    progress.visited = get(8);
    progress.stops = get(8);
    progress.player.x = std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));
    progress.player.y = std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));
    std::array fields{&progress.district, &progress.facing, &progress.spares,
                      &progress.pinned, &progress.active, &progress.slot};
    for (auto *field : fields) {
        const auto value = get(4);
        if (value > 1000) {
            return std::nullopt;
        }
        *field = static_cast<int>(value);
    }
    --progress.pinned;
    --progress.active;
    for (auto &value : progress.boards) {
        value = static_cast<std::uint8_t>(get(1));
    }
    return valid(progress) ? std::optional{progress} : std::nullopt;
}

} // namespace workshop
