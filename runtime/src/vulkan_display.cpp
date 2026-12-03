#include "r36s_vulkan.hpp"

#include <cstdio>

namespace r36s {

bool VulkanDisplay::open(const char *title, int width, int height, int image_width, int image_height)
{
    Uint32 flags = SDL_WINDOW_SHOWN;
#ifdef R36S_TARGET
    flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
#endif
    window_.reset(SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                   width, height, flags));
    if (!window_) {
        return false;
    }
    renderer_.reset(SDL_CreateRenderer(window_.get(), -1,
                                       SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC));
    if (!renderer_) {
        return false;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    image_width_ = image_width;
    texture_.reset(SDL_CreateTexture(renderer_.get(), SDL_PIXELFORMAT_RGBA32,
                                     SDL_TEXTUREACCESS_STREAMING, image_width, image_height));
    SDL_RendererInfo info{};
    if (!texture_ || SDL_GetRendererInfo(renderer_.get(), &info) != 0) {
        return false;
    }
    printf("presentation: %s / %s, vsync=%d\n", SDL_GetCurrentVideoDriver(),
           info.name, (info.flags & SDL_RENDERER_PRESENTVSYNC) != 0);
    return true;
}

bool VulkanDisplay::resize(int image_width, int image_height)
{
    if (texture_ && image_width == image_width_) {
        return true;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    SdlPtr<SDL_Texture, SDL_DestroyTexture> texture{SDL_CreateTexture(
        renderer_.get(), SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, image_width, image_height)};
    if (!texture) {
        return false;
    }
    texture_ = std::move(texture);
    image_width_ = image_width;
    return true;
}

bool VulkanDisplay::upload(const std::uint8_t *pixels) const
{
    return SDL_UpdateTexture(texture_.get(), nullptr, pixels, image_width_ * 4) == 0 &&
        SDL_RenderCopy(renderer_.get(), texture_.get(), nullptr, nullptr) == 0;
}

bool VulkanDisplay::capture(const char *path) const
{
    int width;
    int height;
    if (SDL_GetRendererOutputSize(renderer_.get(), &width, &height) != 0) {
        return false;
    }
    const SdlPtr<SDL_Surface, SDL_FreeSurface> surface{
        SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_RGBA32)};
    return surface &&
        SDL_RenderReadPixels(renderer_.get(), nullptr, SDL_PIXELFORMAT_RGBA32,
                             surface->pixels, surface->pitch) == 0 &&
        SDL_SaveBMP(surface.get(), path) == 0;
}

bool vulkan_capture_rgba(const std::uint8_t *pixels, int width, int height, const char *path)
{
    const SdlPtr<SDL_Surface, SDL_FreeSurface> surface{SDL_CreateRGBSurfaceWithFormatFrom(
        const_cast<std::uint8_t *>(pixels), width, height, 32, width * 4, SDL_PIXELFORMAT_RGBA32)};
    return surface && SDL_SaveBMP(surface.get(), path) == 0;
}

} // namespace r36s
