#ifndef R36S_VULKAN_HPP
#define R36S_VULKAN_HPP

#include "r36s_runtime.hpp"

namespace r36s {

struct VulkanOffscreen;

struct VulkanDeleter {
    void operator()(VulkanOffscreen *vk) const;
};
using VulkanHandle = std::unique_ptr<VulkanOffscreen, VulkanDeleter>;

VulkanHandle vulkan_open(const char *library, int width, int height, bool prefer_coherent);
const std::uint8_t *vulkan_draw(VulkanOffscreen &vk);

struct VulkanVertex {
    Vec3 position;
    Vec3 normal;
};

struct VulkanInstance {
    Vec3 position;
    float yaw;
    Vec3 scale;
    float emission;
    Vec3 color;
};

struct VulkanGeometry {
    std::span<const VulkanVertex> vertices;
    std::span<const std::uint16_t> indices;
    std::uint32_t max_instances;
    const char *vertex_shader;
    const char *fragment_shader;
};

struct VulkanBatch {
    std::uint32_t first_index;
    std::uint32_t index_count;
    std::uint32_t instance_count;
};

/* Sixteen floats after the view matrix, visible to both shader stages:
   camera xyz + fog end, lamp position + range, lamp direction + intensity,
   night amount, flare amount, sun intensity and ambient scale. */
using VulkanLighting = std::array<float, 16>;

struct VulkanFrame {
    Mat4 view_projection;
    std::span<const VulkanInstance> instances;
    std::span<const VulkanBatch> batches; // One consecutive range of instances per batch.
    std::array<float, 4> clear_color;
    VulkanLighting lighting{};
};

const char *vulkan_library();
VulkanHandle vulkan_open(const char *library, int width, int height, const VulkanGeometry &geometry);
// The result lives until the next draw or until the renderer is destroyed.
const std::uint8_t *vulkan_draw(VulkanOffscreen &vk, const VulkanFrame &frame);

class VulkanDisplay {
public:
    bool open(const char *title, int width, int height, int image_width, int image_height);
    bool resize(int image_width, int image_height);
    bool upload(const std::uint8_t *pixels) const;
    SDL_Renderer *renderer() const { return renderer_.get(); }
    bool capture(const char *path) const;
    void present() const { SDL_RenderPresent(renderer_.get()); }

private:
    SdlPtr<SDL_Window, SDL_DestroyWindow> window_;
    SdlPtr<SDL_Renderer, SDL_DestroyRenderer> renderer_;
    SdlPtr<SDL_Texture, SDL_DestroyTexture> texture_;
    int image_width_{};
};

bool vulkan_capture_rgba(const std::uint8_t *pixels, int width, int height, const char *path);

} // namespace r36s

#endif
