#ifndef R36S_SAVE_HPP
#define R36S_SAVE_HPP

#include <array>
#include <cstddef>
#include <filesystem>
#include <limits>
#include <optional>
#include <span>

namespace r36s {

// Relative names use R36S_SAVE_DIR or the executable directory.
std::filesystem::path save_path(const std::filesystem::path &name);
bool save_write_at(const std::filesystem::path &path, std::span<const std::byte> data);
std::optional<std::size_t> save_read_at(const std::filesystem::path &path, std::span<std::byte> data);

// The v1 record consists of the signature, a little-endian version and a score.
using ScoreSignature = std::array<char, 4>;
bool save_high_score(const std::filesystem::path &path, ScoreSignature signature, int score);
std::optional<int> load_high_score(const std::filesystem::path &path, ScoreSignature signature,
                                   int maximum = std::numeric_limits<int>::max());

} // namespace r36s

#endif
