#ifndef R36S_SDL_HPP
#define R36S_SDL_HPP

#include <SDL.h>
#include <memory>

namespace r36s {

template <auto Destroy>
struct SdlDeleter {
    template <typename T>
    void operator()(T *handle) const noexcept
    {
        Destroy(handle);
    }
};

template <typename T, auto Destroy>
using SdlPtr = std::unique_ptr<T, SdlDeleter<Destroy>>;

class SdlSession {
public:
    explicit SdlSession(Uint32 flags = 0);
    ~SdlSession();
    SdlSession(const SdlSession &) = delete;
    SdlSession &operator=(const SdlSession &) = delete;
    explicit operator bool() const { return initialized_; }

private:
    bool initialized_;
};

} // namespace r36s

#endif
