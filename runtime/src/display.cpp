#include "r36s_runtime.hpp"
#define SDL_USE_BUILTIN_OPENGL_DEFINITIONS 1
#include <SDL_opengles2.h>

#include <cstdio>
#include <new>
#include <cstring>

namespace r36s {

Display::~Display()
{
    close();
}

bool Display::open(const char *title, int window_width, int window_height,
                       bool fullscreen)
{
    close();
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "display: SDL video initialization failed: %s\n",
                SDL_GetError());
        return false;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 16);

    Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN;
    if (fullscreen) {
        flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }
    window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED,
                                       SDL_WINDOWPOS_CENTERED, window_width, window_height,
                                       flags);
    if (window == nullptr) {
        fprintf(stderr, "display: window creation failed: %s\n", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return false;
    }
    context_ = SDL_GL_CreateContext(window);
    if (context_ == nullptr) {
        fprintf(stderr, "display: GLES context creation failed: %s\n",
                SDL_GetError());
        close();
        return false;
    }
    SDL_GL_SetSwapInterval(1);
    SDL_GL_GetDrawableSize(window, &width, &height);
    return true;
}

void Display::close()
{
    if (window == nullptr) {
        return;
    }
    if (context_ != nullptr) {
        SDL_GL_DeleteContext(context_);
        context_ = nullptr;
    }
    SDL_DestroyWindow(window);
    window = nullptr;
    width = height = 0;
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

bool display_screenshot(const char *path, int width, int height)
{
    if (path == nullptr || width <= 0 || height <= 0) {
        SDL_SetError("invalid screenshot path or dimensions");
        return false;
    }
    const auto read_pixels = reinterpret_cast<PFNGLREADPIXELSPROC>(
        SDL_GL_GetProcAddress("glReadPixels"));
    if (read_pixels == nullptr) {
        SDL_SetError("glReadPixels is unavailable");
        return false;
    }

    const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface{
        SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ABGR8888),
        SDL_FreeSurface};
    if (surface == nullptr) {
        return false;
    }
    read_pixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE,
                surface->pixels);
    /* Translucent overlays reduce the framebuffer alpha; force it opaque so
     * BMP viewers do not composite the screenshot over white. */
    for (int vertical = 0; vertical < height; ++vertical) {
        Uint8 *pixel = (Uint8 *)surface->pixels + static_cast<size_t>(vertical) * surface->pitch;
        for (int horizontal = 0; horizontal < width; ++horizontal, pixel += 4) {
            pixel[3] = 0xFF;
        }
    }
    const std::unique_ptr<Uint8[]> row{new (std::nothrow) Uint8[surface->pitch]};
    if (row == nullptr) {
        SDL_OutOfMemory();
        return false;
    }
    for (int index = 0; index < height / 2; ++index) {
        Uint8 *top = (Uint8 *)surface->pixels + index * surface->pitch;
        Uint8 *bottom =
            (Uint8 *)surface->pixels + (height - index - 1) * surface->pitch;
        memcpy(row.get(), top, static_cast<size_t>(surface->pitch));
        memcpy(top, bottom, static_cast<size_t>(surface->pitch));
        memcpy(bottom, row.get(), static_cast<size_t>(surface->pitch));
    }
    return SDL_SaveBMP(surface.get(), path) == 0;
}

} // namespace r36s
