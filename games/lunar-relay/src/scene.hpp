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

// Fog and ambient shared by the scene and the HUD sky.
struct Atmosphere {
    std::array<float, 4> clear{};   // Sky colour matching the shader fog.
    float fog_end{};
    float night{};
    float flare{};
};

Atmosphere atmosphere(const Game &game);
CameraPose view_camera(const Game &game);

class Scene {
public:
    Scene();
    void load(const World &world);
    std::uint32_t world_id() const { return world_id_; }
    void set_world_id(std::uint32_t id) { world_id_ = id; }
    r36s::VulkanGeometry geometry() const;
    r36s::VulkanFrame frame(const Game &game);
    bool depth_self_test(r36s::VulkanOffscreen &renderer) const;
    bool camera_self_test(r36s::VulkanOffscreen &renderer, Game &game);
    bool lamp_self_test(r36s::VulkanOffscreen &renderer, Game &game);

private:
    enum Mesh { Box, Boulder, Crystal, Disc, Wheel, Spire, Terrain, MeshCount };
    struct Chunk {
        Vec3 center;
        std::array<std::vector<r36s::VulkanInstance>, MeshCount - 1> objects;
    };
    void face(Vec3 a, Vec3 b, Vec3 c);
    void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d);
    void cylinder(bool wheel, float top_radius);
    void add(Mesh mesh, Vec3 position, Vec3 scale, Vec3 color, float yaw = 0, float emission = 0);
    void add_static(Mesh mesh, Vec3 position, Vec3 scale, Vec3 color, float yaw = 0, float emission = 0);
    void build_terrain(const World &world);
    void build_static(const World &world);
    void objectives(const Game &game);
    void rover(const Game &game);
    void probes(const Game &game);
    void effects(const Game &game);

    std::vector<r36s::VulkanVertex> vertices_;
    std::vector<std::uint16_t> indices_;
    std::array<r36s::VulkanBatch, MeshCount> batches_{};
    std::array<std::vector<r36s::VulkanInstance>, MeshCount> objects_;
    std::vector<r36s::VulkanInstance> instances_;
    std::vector<Chunk> chunks_;
    std::vector<std::array<std::vector<r36s::VulkanInstance>, MeshCount - 1>> far_;
    Vec3 terrain_color_{0.33f, 0.30f, 0.39f};
    float half_{90};
    int chunk_columns_{};
    std::uint32_t world_id_{};
    std::uint32_t terrain_first_{};
};

} // namespace lunar

#endif
