#include "r36s_save.hpp"

#include "r36s_runtime.hpp"
#include "r36s_sdl.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <string>
#include <unistd.h>

namespace r36s {
namespace {

class TemporarySave {
public:
    explicit TemporarySave(const std::filesystem::path &destination)
        : path_(destination.native() + ".tmp.XXXXXX"), fd_(mkstemp(path_.data()))
    {
    }

    ~TemporarySave()
    {
        if (fd_ >= 0) {
            close(fd_);
        }
        if (!path_.empty() && created_) {
            unlink(path_.c_str());
        }
    }

    TemporarySave(const TemporarySave &) = delete;
    TemporarySave &operator=(const TemporarySave &) = delete;

    bool write(std::span<const std::byte> data)
    {
        if (fd_ < 0) {
            return false;
        }
        while (!data.empty()) {
            constexpr auto limit = static_cast<std::size_t>(std::numeric_limits<ssize_t>::max());
            const auto written = ::write(fd_, data.data(), std::min(data.size(), limit));
            if (written < 0 && errno == EINTR) {
                continue;
            }
            if (written <= 0) {
                return false;
            }
            data = data.subspan(static_cast<std::size_t>(written));
        }
        return fsync(fd_) == 0;
    }

    bool publish(const std::filesystem::path &destination)
    {
        const int result = close(fd_);
        fd_ = -1;
        std::error_code error;
        if (result != 0) {
            return false;
        }
        std::filesystem::rename(path_, destination, error);
        if (error) {
            return false;
        }
        path_.clear();
        return true;
    }

private:
    std::string path_;
    int fd_;
    const bool created_ = fd_ >= 0;
};

constexpr std::size_t score_record_size = 12;

} // namespace

std::filesystem::path save_path(const std::filesystem::path &name)
{
    if (name.empty() || name.is_absolute()) {
        return name;
    }
    if (const auto directory = env_string("R36S_SAVE_DIR")) {
        return std::filesystem::path{directory} / name;
    }
    const SdlPtr<char, SDL_free> base{SDL_GetBasePath()};
    return (base ? std::filesystem::path{base.get()} : std::filesystem::path{"."}) / name;
}

bool save_write_at(const std::filesystem::path &path, std::span<const std::byte> data)
{
    if (path.empty()) {
        return false;
    }
    TemporarySave temporary(path);
    return temporary.write(data) && temporary.publish(path);
}

std::optional<std::size_t> save_read_at(const std::filesystem::path &path, std::span<std::byte> data)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto length = file.tellg();
    if (length < 0 || static_cast<std::uintmax_t>(length) > data.size()) {
        return std::nullopt;
    }
    file.seekg(0);
    if (length > 0) {
        file.read(reinterpret_cast<char *>(data.data()), length);
    }
    if (!file || file.peek() != std::char_traits<char>::eof() || file.bad()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(length);
}

bool save_high_score(const std::filesystem::path &path, ScoreSignature signature, int score)
{
    if (score < 0) {
        return false;
    }
    std::array<std::byte, score_record_size> record{};
    const auto magic = std::as_bytes(std::span{signature});
    std::ranges::copy(magic, record.begin());
    record[4] = std::byte{1};
    const auto value = static_cast<std::uint32_t>(score);
    for (std::size_t i = 0; i < 4; ++i) {
        record[8 + i] = static_cast<std::byte>((value >> (i * 8)) & 0xffu);
    }
    return save_write_at(path, record);
}

std::optional<int> load_high_score(const std::filesystem::path &path, ScoreSignature signature, int maximum)
{
    std::array<std::byte, score_record_size> record{};
    if (save_read_at(path, record) != record.size() ||
        !std::ranges::equal(std::as_bytes(std::span{signature}), std::span{record}.first<4>()) ||
        record[4] != std::byte{1} || record[5] != std::byte{} ||
        record[6] != std::byte{} || record[7] != std::byte{}) {
        return std::nullopt;
    }
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        value |= std::to_integer<std::uint32_t>(record[8 + i]) << (i * 8);
    }
    if (maximum < 0 || value > static_cast<std::uint32_t>(maximum)) {
        return std::nullopt;
    }
    return static_cast<int>(value);
}

} // namespace r36s
