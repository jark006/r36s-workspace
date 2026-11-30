#include "scene.hpp"

#include <cmath>
#include <cstdio>
#include <numbers>

namespace lunar {

using r36s::Mat4;
using r36s::VulkanBatch;
using r36s::VulkanInstance;

constexpr float tau = 2.0f * std::numbers::pi_v<float>;
constexpr std::uint32_t instance_capacity = 256;
constexpr Vec3 cyan{0.26f, 0.91f, 0.90f};
constexpr Vec3 gold{1.0f, 0.69f, 0.27f};
constexpr Vec3 hull{0.81f, 0.87f, 0.75f};
constexpr Vec3 shadow{0.14f, 0.12f, 0.19f};
constexpr Vec3 tire{0.13f, 0.18f, 0.23f};
constexpr Vec3 stone{0.37f, 0.31f, 0.42f};

void Scene::face(Vec3 a, Vec3 b, Vec3 c)
{
    const auto first = static_cast<std::uint16_t>(vertices_.size());
    const Vec3 normal = r36s::normalized(r36s::cross(b - a, c - a));
    vertices_.insert(vertices_.end(), {{a, normal}, {b, normal}, {c, normal}});
    indices_.insert(indices_.end(), {first, static_cast<std::uint16_t>(first + 1),
                                     static_cast<std::uint16_t>(first + 2)});
}

void Scene::quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d)
{
    const auto first = static_cast<std::uint16_t>(vertices_.size());
    const Vec3 normal = r36s::normalized(r36s::cross(b - a, c - a));
    vertices_.insert(vertices_.end(), {{a, normal}, {b, normal}, {c, normal}, {d, normal}});
    for (const int offset : {0, 1, 2, 0, 2, 3}) {
        indices_.push_back(static_cast<std::uint16_t>(first + offset));
    }
}

void Scene::cylinder(bool wheel)
{
    auto point = [wheel](float angle, float height) -> Vec3 {
        const float x = 0.5f * std::cos(angle);
        const float z = 0.5f * std::sin(angle);
        return wheel ? Vec3{height, -x, z} : Vec3{x, height, z};
    };
    const Vec3 top = wheel ? Vec3{0.5f, 0, 0} : Vec3{0, 0.5f, 0};
    const Vec3 bottom = top * -1;
    const int sides = wheel ? 10 : 24;
    for (int index = 0; index < sides; ++index) {
        const float a = tau * static_cast<float>(index) / static_cast<float>(sides);
        const float b = tau * static_cast<float>(index + 1) / static_cast<float>(sides);
        quad(point(a, -0.5f), point(a, 0.5f), point(b, 0.5f), point(b, -0.5f));
        face(top, point(b, 0.5f), point(a, 0.5f));
        face(bottom, point(a, -0.5f), point(b, -0.5f));
    }
}

Scene::Scene()
{
    auto end_mesh = [this](Mesh mesh, std::uint32_t first) {
        batches_[mesh] = {first, static_cast<std::uint32_t>(indices_.size()) - first, 0};
        return static_cast<std::uint32_t>(indices_.size());
    };

    constexpr float low = -0.5f;
    constexpr float high = 0.5f;
    quad({low, high, low}, {low, high, high}, {high, high, high}, {high, high, low});
    quad({low, low, low}, {high, low, low}, {high, low, high}, {low, low, high});
    quad({low, low, high}, {high, low, high}, {high, high, high}, {low, high, high});
    quad({high, low, low}, {low, low, low}, {low, high, low}, {high, high, low});
    quad({high, low, high}, {high, low, low}, {high, high, low}, {high, high, high});
    quad({low, low, low}, {low, low, high}, {low, high, high}, {low, high, low});
    auto first = end_mesh(Box, 0);

    constexpr std::array rim{Vec3{0.49f, 0, 0.08f}, Vec3{0.18f, 0, 0.46f},
                             Vec3{-0.29f, 0, 0.40f}, Vec3{-0.47f, 0, -0.05f},
                             Vec3{-0.14f, 0, -0.49f}, Vec3{0.29f, 0, -0.39f}};
    for (std::size_t i = 0; i < rim.size(); ++i) {
        const Vec3 a = rim[i];
        const Vec3 b = rim[(i + 1) % rim.size()];
        const Vec3 lower_a = a * 0.72f + Vec3{0, -0.5f, 0};
        const Vec3 lower_b = b * 0.72f + Vec3{0, -0.5f, 0};
        const Vec3 upper_a = a * 0.47f + Vec3{0.05f, 0.40f, -0.08f};
        const Vec3 upper_b = b * 0.47f + Vec3{0.05f, 0.40f, -0.08f};
        quad(lower_a, a, b, lower_b);
        face(a, upper_a, b);
        face(upper_a, upper_b, b);
        face({0, 0.50f, -0.05f}, upper_b, upper_a);
    }
    first = end_mesh(Boulder, first);

    constexpr std::array diamond{Vec3{high, 0, 0}, Vec3{0, 0, high},
                                 Vec3{low, 0, 0}, Vec3{0, 0, low}};
    for (std::size_t index = 0; index < diamond.size(); ++index) {
        const Vec3 a = diamond[index];
        const Vec3 b = diamond[(index + 1) % diamond.size()];
        face({0, high, 0}, b, a);
        face({0, low, 0}, a, b);
    }
    first = end_mesh(Crystal, first);
    cylinder(false);
    first = end_mesh(Disc, first);
    cylinder(true);
    end_mesh(Wheel, first);

    for (auto &objects : objects_) {
        objects.reserve(64);
    }
    instances_.reserve(instance_capacity);
}

r36s::VulkanGeometry Scene::geometry() const
{
    return {vertices_, indices_, instance_capacity, "relay.vert.spv", "relay.frag.spv"};
}

void Scene::add(Mesh mesh, Vec3 position, Vec3 scale, Vec3 color, float yaw, float emission)
{
    objects_[mesh].push_back({position, yaw, scale, emission, color});
}

void Scene::terrain()
{
    add(Box, {0, -0.3f, -7}, {86, 0.6f, 54}, {0.32f, 0.29f, 0.38f});
    // The glowing markers make the collision boundary readable at a distance.
    const Vec3 marker{0.50f, 0.48f, 0.60f};
    for (int index = -5; index <= 5; ++index) {
        const float x = static_cast<float>(index) * 2.5f;
        add(Box, {x, 0.025f, -field_z}, {0.78f, 0.05f, 0.09f}, marker);
        add(Box, {x, 0.025f, field_z}, {0.78f, 0.05f, 0.09f}, marker);
    }
    for (int index = -3; index <= 3; ++index) {
        const float z = static_cast<float>(index) * 2.25f;
        add(Box, {-field_x, 0.025f, z}, {0.09f, 0.05f, 0.72f}, marker);
        add(Box, {field_x, 0.025f, z}, {0.09f, 0.05f, 0.72f}, marker);
    }

    for (const Rock &rock : rocks) {
        const float width = rock.radius * 2;
        add(Disc, rock.center + Vec3{0.23f, 0.024f, 0.16f},
            {width * 1.19f, 0.024f, width}, shadow, rock.yaw, 0.70f);
        add(Boulder, rock.center + Vec3{0, rock.height * 0.45f, 0},
            {width, rock.height, width}, stone, rock.yaw);
        add(Boulder, rock.center + Vec3{rock.radius * 0.77f, 0.24f, -0.40f},
            {0.83f, 0.56f, 0.78f}, stone * 0.85f, -rock.yaw);
    }

    for (int index = 0; index < 23; ++index) {
        const float x = static_cast<float>(index - 11) * 3.35f;
        const float z = -13.5f - static_cast<float>(index * 13 % 7) * 1.65f;
        const float height = 2.2f + 0.78f * static_cast<float>(index * 9 % 8);
        add(Boulder, {x, height * 0.45f, z}, {4.3f, height, 5.0f},
            Vec3{0.29f, 0.22f, 0.33f}, static_cast<float>(index) * 1.7f);
    }
    for (int index = 0; index < 40; ++index) {
        const float x = static_cast<float>((index * 379) % 355 - 177) * 0.11f;
        const float z = static_cast<float>((index * 157) % 230 - 145) * 0.10f;
        const float size = 0.14f + 0.037f * static_cast<float>(index % 8);
        add(Boulder, {x, size * 0.25f, z}, {size * 1.3f, size * 0.65f, size},
            stone * 0.72f, static_cast<float>(index));
    }
}

void Scene::objectives(const Game &game)
{
    const bool returning = game.count() == static_cast<int>(cells.size());
    const Vec3 signal = returning ? cyan : Vec3{0.20f, 0.40f, 0.47f};
    add(Disc, pad + Vec3{0, 0.05f, 0}, {3.68f, 0.10f, 3.68f}, tire);
    add(Disc, pad + Vec3{0, 0.105f, 0}, {3.35f, 0.05f, 3.35f}, signal, 0, 0.90f);
    add(Disc, pad + Vec3{0, 0.144f, 0}, {3.14f, 0.05f, 3.14f}, {0.19f, 0.25f, 0.31f});
    for (float side : {-0.59f, 0.59f}) {
        add(Box, pad + Vec3{side, 0.18f, 0}, {0.12f, 0.03f, 1.56f}, signal, 0, 1);
    }
    add(Box, pad + Vec3{0, 0.18f, 0}, {1.17f, 0.03f, 0.12f}, signal, 0, 1);

    for (std::size_t index = 0; index < cells.size(); ++index) {
        const Vec3 location = cells[index];
        const bool recovered = game.collected[index];
        const Vec3 glow = recovered ? Vec3{0.21f, 0.35f, 0.42f} : gold;
        const float offset = game.time * 2.7f + static_cast<float>(index);
        add(Disc, location + Vec3{0, 0.07f, 0}, {1.53f, 0.14f, 1.53f}, tire);
        add(Disc, location + Vec3{0, 0.155f, 0}, {1.39f, 0.04f, 1.39f}, glow, 0, 0.85f);
        add(Disc, location + Vec3{0, 0.189f, 0}, {1.15f, 0.06f, 1.15f}, {0.23f, 0.24f, 0.34f});
        if (!recovered) {
            add(Crystal, location + Vec3{0, 1.00f + 0.15f * std::sin(offset), 0},
                {0.99f, 1.37f, 0.99f}, gold, offset * 0.77f, 0.30f);
            add(Crystal, location + Vec3{0, 2.04f + 0.18f * std::sin(offset), 0},
                {0.22f, 0.26f, 0.22f}, {1, 0.85f, 0.51f}, -offset, 1);
        }
    }
}

void Scene::rover(const Game &game)
{
    const Vec3 origin = game.rover;
    const float c = std::cos(game.yaw);
    const float s = std::sin(game.yaw);
    auto part = [&](Mesh mesh, Vec3 offset, Vec3 size, Vec3 color, float emission = 0.0f) {
        const Vec3 position = origin +
            Vec3{offset.x * c + offset.z * s, offset.y, -offset.x * s + offset.z * c};
        add(mesh, position, size, color, game.yaw, emission);
    };
    part(Disc, {0, 0.20f, 0}, {1.7f, 0.025f, 2.13f}, shadow, 0.82f);
    part(Box, {0, 0.49f, 0}, {1.12f, 0.45f, 1.52f}, hull);
    part(Box, {0, 0.79f, -0.20f}, {0.87f, 0.30f, 0.75f}, {0.18f, 0.58f, 0.63f});
    part(Box, {0, 0.95f, -0.13f}, {0.88f, 0.08f, 0.50f}, hull);
    part(Box, {0, 0.63f, 0.51f}, {0.74f, 0.37f, 0.45f}, {0.42f, 0.46f, 0.46f});
    part(Box, {0, 0.50f, -0.80f}, {0.77f, 0.15f, 0.13f}, cyan, 1);
    part(Box, {0.28f, 1.02f, 0.43f}, {0.075f, 0.60f, 0.075f}, hull);
    part(Crystal, {0.28f, 1.36f, 0.43f}, {0.18f, 0.21f, 0.18f}, gold, 0.85f);
    for (const float x : {-0.63f, 0.63f}) {
        for (const float z : {-0.49f, 0.49f}) {
            part(Wheel, {x, 0.32f, z}, {0.33f, 0.58f, 0.58f}, tire);
            part(Wheel, {x * 1.26f, 0.32f, z}, {0.055f, 0.26f, 0.26f}, hull);
        }
    }
    if (game.boosting) {
        const float jet = 0.62f + 0.23f * std::sin(game.time * 35.0f);
        for (const float x : {-0.29f, 0.29f}) {
            part(Crystal, {x, 0.39f, 0.89f}, {0.24f, 0.24f, jet}, cyan, 1);
        }
    }
}

r36s::VulkanFrame Scene::frame(const Game &game)
{
    for (auto &objects : objects_) {
        objects.clear();
    }
    terrain();
    objectives(game);
    rover(game);
    instances_.clear();
    for (std::size_t mesh = 0; mesh < MeshCount; ++mesh) {
        const auto &objects = objects_[mesh];
        batches_[mesh].instance_count = static_cast<std::uint32_t>(objects.size());
        instances_.insert(instances_.end(), objects.begin(), objects.end());
    }

    Mat4 clip;
    clip.m[5] = -1; // Vulkan's viewport Y increases downwards.
    clip.m[10] = 0.5f;
    clip.m[14] = 0.5f; // Convert the shared perspective matrix's [-1,1] Z to [0,1].
    const Mat4 projection = Mat4::perspective(0.95f, 4.0f / 3.0f, 0.12f, 120);
    const CameraPose camera = camera_pose(game);
    const Mat4 view = Mat4::look_at(camera.eye, camera.target, {0, 1, 0});
    return {clip * projection * view, instances_, batches_, {0.055f, 0.047f, 0.086f, 1}};
}

bool Scene::depth_self_test(r36s::VulkanOffscreen &renderer) const
{
    constexpr int width = self_test_width;
    constexpr int height = self_test_height;
    std::array objects{
        VulkanInstance{{0, 0, 0.28f}, 0, {0.65f, 0.65f, 0.20f}, 1, {0.90f, 0.10f, 0.08f}},
        VulkanInstance{{0.30f, 0, 0.68f}, 0, {1.11f, 1.11f, 0.20f}, 1, {0.10f, 0.27f, 0.87f}},
    };
    const std::array batches{VulkanBatch{batches_[Box].first_index, batches_[Box].index_count, 2}};
    const r36s::VulkanFrame frame{Mat4{}, objects, batches, {0.05f, 0.06f, 0.10f, 1}};
    const auto *pixels = r36s::vulkan_draw(renderer, frame);
    if (!pixels) {
        return false;
    }
    const auto offset = [](int x, int y) { return (y * width + x) * 4; };
    const int center = offset(width / 2, height / 2);
    const int right = offset(width * 3 / 4, height / 2);
    const bool correct = pixels[center] > 210 && pixels[center + 2] < 45 &&
        pixels[right] < 45 && pixels[right + 2] > 200 && pixels[0] < 25 && pixels[3] == 255;
    objects[0].position.x = -0.62f;
    pixels = r36s::vulkan_draw(renderer, frame);
    const bool moved = pixels && pixels[center] < 45 && pixels[center + 2] > 200;
    if (!correct || !moved) {
        fprintf(stderr, "vulkan self-test: depth occlusion or instance update failed\n");
    }
    return correct && moved;
}

bool Scene::camera_self_test(r36s::VulkanOffscreen &renderer)
{
    Game game{.phase = Phase::Play};
    for (int step = 0; step < 4; ++step) {
        game.rover.x = step % 2 == 0 ? 0.0f : -0.7f;
        game.camera.yaw = static_cast<float>(step) * tau / 4;
        const auto *pixels = r36s::vulkan_draw(renderer, frame(game));
        const int center = (self_test_height / 2 * self_test_width + self_test_width / 2) * 4;
        const bool visible = pixels && (pixels[center + 1] > 90 ||
            (pixels[center + 1] > 60 && pixels[center + 2] > 2 * pixels[center]));
        if (!visible) {
            fprintf(stderr, "vulkan self-test: rover missing at camera target, view %d\n", step);
            return false;
        }
    }
    return true;
}

} // namespace lunar
