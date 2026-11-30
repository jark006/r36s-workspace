#ifndef LUNAR_RELAY_SCENE_HPP
#define LUNAR_RELAY_SCENE_HPP

#include "game.hpp"
#include "r36s_vulkan.hpp"

#include <vector>

namespace lunar {

constexpr int screen_width = 640;
constexpr int screen_height = 480;
constexpr int self_test_width = 96;
constexpr int self_test_height = 72;
constexpr const char *title = "月面中继站";

class Scene {
public:
    Scene();
    r36s::VulkanGeometry geometry() const;
    r36s::VulkanFrame frame(const Game &game);
    bool depth_self_test(r36s::VulkanOffscreen &renderer) const;
    bool camera_self_test(r36s::VulkanOffscreen &renderer);

private:
    enum Mesh { Box, Boulder, Crystal, Disc, Wheel, MeshCount };
    void face(Vec3 a, Vec3 b, Vec3 c);
    void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d);
    void cylinder(bool wheel);
    void add(Mesh mesh, Vec3 position, Vec3 scale, Vec3 color, float yaw = 0, float emission = 0);
    void terrain();
    void objectives(const Game &game);
    void rover(const Game &game);

    std::vector<r36s::VulkanVertex> vertices_;
    std::vector<std::uint16_t> indices_;
    std::array<r36s::VulkanBatch, MeshCount> batches_{};
    std::array<std::vector<r36s::VulkanInstance>, MeshCount> objects_;
    std::vector<r36s::VulkanInstance> instances_;
};

} // namespace lunar

#endif
