/*
 * 3D presentation for r36s-star-rift.
 *
 * One 3D pass draws the starfield, the ship and the drones with depth
 * testing, then a single additive pass draws bolts and particles. The HUD is
 * the runtime's 2D batch; r36s::Gfx::begin restores the pipeline state after
 * the 3D pass.
 */

#include "scene.hpp"

#include <new>

#include <cmath>
#include <cstdio>
#include <cstring>

constexpr float PI = 3.14159265358979323846f;
constexpr float CAMERA_HEIGHT = 2.55f;
constexpr float CAMERA_DISTANCE = 10.5f;

constexpr r36s::Color COLOR_SPACE = {0.012f, 0.018f, 0.045f, 1.0f};
constexpr r36s::Color COLOR_PANEL = {0.04f, 0.07f, 0.12f, 0.80f};
constexpr r36s::Color COLOR_TEXT = {0.90f, 0.96f, 1.00f, 1.0f};
constexpr r36s::Color COLOR_MUTED = {0.55f, 0.66f, 0.80f, 1.0f};
constexpr r36s::Color COLOR_ACCENT = {0.30f, 0.85f, 1.00f, 1.0f};
constexpr r36s::Color COLOR_LIFE = {0.45f, 0.95f, 0.80f, 1.0f};
constexpr r36s::Color COLOR_LIFE_EMPTY = {0.18f, 0.24f, 0.30f, 1.0f};
constexpr r36s::Color COLOR_WHITE = {1.0f, 1.0f, 1.0f, 1.0f};
constexpr r36s::Color COLOR_BOLT = {0.55f, 1.00f, 1.00f, 1.0f};

struct SceneImpl {
    r36s::Render3d renderer;
    r36s::RenderTargetPtr target;
    int width;
    int height;
    r36s::Mesh3d ship_mesh;
    r36s::Mesh3d enemy_mesh;
    r36s::Vec3 star_positions[MAX_STARS];
    float star_speeds[MAX_STARS];
    float star_sizes[MAX_STARS];
    float elapsed;
    uint32_t rng;

    ~SceneImpl()
    {
        renderer.free_mesh(&ship_mesh);
        renderer.free_mesh(&enemy_mesh);
    }
};

struct MeshBuilder {
    r36s::Vertex3d vertices[256];
    int count;
};

static r36s::Vec3 vec3(float x, float y, float z)
{
    r36s::Vec3 value = {x, y, z};
    return value;
}

static void push_vertex(MeshBuilder *builder, r36s::Vec3 position,
                        r36s::Vec3 normal, r36s::Color color)
{
    if (builder->count >= (int)(sizeof(builder->vertices) /
                               sizeof(builder->vertices[0]))) {
        return;
    }
    r36s::Vertex3d *vertex = &builder->vertices[builder->count++];
    vertex->x = position.x;
    vertex->y = position.y;
    vertex->z = position.z;
    vertex->nx = normal.x;
    vertex->ny = normal.y;
    vertex->nz = normal.z;
    vertex->r = color.r;
    vertex->g = color.g;
    vertex->b = color.b;
}

static void push_triangle(MeshBuilder *builder, r36s::Vec3 a, r36s::Vec3 b,
                          r36s::Vec3 c, r36s::Color color_a, r36s::Color color_b,
                          r36s::Color color_c)
{
    const r36s::Vec3 normal = r36s::normalized(r36s::cross(b - a, c - a));
    push_vertex(builder, a, normal, color_a);
    push_vertex(builder, b, normal, color_b);
    push_vertex(builder, c, normal, color_c);
}

static void build_ship(MeshBuilder *builder, r36s::Color body, r36s::Color body_dark,
                       r36s::Color wing, r36s::Color wing_tip)
{
    const r36s::Vec3 nose = vec3(0.0f, 0.0f, -1.45f);
    const r36s::Vec3 top = vec3(0.0f, 0.27f, 0.10f);
    const r36s::Vec3 bottom = vec3(0.0f, -0.22f, 0.10f);
    const r36s::Vec3 left = vec3(-0.30f, 0.0f, 0.95f);
    const r36s::Vec3 right = vec3(0.30f, 0.0f, 0.95f);

    push_triangle(builder, nose, top, right, body, body, body);
    push_triangle(builder, nose, right, bottom, body, body_dark, body_dark);
    push_triangle(builder, nose, bottom, left, body, body_dark, body_dark);
    push_triangle(builder, nose, left, top, body, body, body);
    push_triangle(builder, top, left, right, body, body_dark, body_dark);
    push_triangle(builder, bottom, right, left, body_dark, body_dark, body);

    const r36s::Vec3 left_inner_front = vec3(-0.28f, 0.0f, 0.40f);
    const r36s::Vec3 left_inner_back = vec3(-0.28f, -0.02f, 0.98f);
    const r36s::Vec3 left_tip = vec3(-1.35f, 0.05f, 0.98f);
    push_triangle(builder, left_inner_front, left_tip, left_inner_back, wing,
                  wing_tip, wing);

    const r36s::Vec3 right_inner_front = vec3(0.28f, 0.0f, 0.40f);
    const r36s::Vec3 right_inner_back = vec3(0.28f, -0.02f, 0.98f);
    const r36s::Vec3 right_tip = vec3(1.35f, 0.05f, 0.98f);
    push_triangle(builder, right_inner_front, right_inner_back, right_tip,
                  wing, wing, wing_tip);
}

static void build_enemy(MeshBuilder *builder, r36s::Color bright,
                        r36s::Color dark)
{
    const r36s::Vec3 top = vec3(0.0f, 1.20f, 0.0f);
    const r36s::Vec3 bottom = vec3(0.0f, -1.20f, 0.0f);
    const r36s::Vec3 e0 = vec3(0.95f, 0.0f, 0.95f);
    const r36s::Vec3 e1 = vec3(-0.95f, 0.0f, 0.95f);
    const r36s::Vec3 e2 = vec3(-0.95f, 0.0f, -0.95f);
    const r36s::Vec3 e3 = vec3(0.95f, 0.0f, -0.95f);

    const r36s::Vec3 equator[4] = {e0, e1, e2, e3};
    for (int index = 0; index < 4; ++index) {
        const r36s::Vec3 a = equator[index];
        const r36s::Vec3 b = equator[(index + 1) % 4];
        const r36s::Color face = (index % 2 == 0) ? bright : dark;
        push_triangle(builder, top, a, b, face, dark, face);
        push_triangle(builder, bottom, b, a, face, face, dark);
    }
    push_triangle(builder, e0, e1, e2, bright, dark, bright);
    push_triangle(builder, e0, e2, e3, bright, dark, bright);
}

static float star_random(SceneImpl *impl, float minimum, float maximum)
{
    impl->rng = impl->rng * 1664525u + 1013904223u;
    return minimum + (maximum - minimum) *
                         ((float)((impl->rng >> 8) & 0xFFFFFF) / 16777215.0f);
}

static void reset_stars(SceneImpl *impl)
{
    impl->rng = 0x1F123BB5u;
    for (int index = 0; index < MAX_STARS; ++index) {
        impl->star_positions[index] =
            vec3(star_random(impl, -45.0f, 45.0f),
                 star_random(impl, -26.0f, 26.0f),
                 star_random(impl, -92.0f, 6.0f));
        impl->star_speeds[index] = star_random(impl, 4.0f, 24.0f);
        impl->star_sizes[index] = star_random(impl, 0.06f, 0.11f);
    }
}

Scene::Scene() = default;
Scene::~Scene() = default;

bool Scene::init(const r36s::Display &display, int scale)
{
    std::unique_ptr<SceneImpl> impl{new (std::nothrow) SceneImpl{}};
    if (impl == nullptr || !impl->renderer.init(&display)) {
        return false;
    }

    MeshBuilder builder{};
    build_ship(&builder,
               r36s::Color{0.62f, 0.90f, 1.00f, 1.0f},
               r36s::Color{0.12f, 0.28f, 0.48f, 1.0f},
               r36s::Color{0.24f, 0.56f, 0.82f, 1.0f},
               r36s::Color{1.00f, 0.55f, 0.18f, 1.0f});
    if (!impl->renderer.upload_mesh(std::span{builder.vertices}.first(builder.count), impl->ship_mesh)) {
        return false;
    }

    builder.count = 0;
    build_enemy(&builder, r36s::Color{0.95f, 0.30f, 0.28f, 1.0f},
                r36s::Color{0.52f, 0.10f, 0.16f, 1.0f});
    if (!impl->renderer.upload_mesh(std::span{builder.vertices}.first(builder.count), impl->enemy_mesh)) {
        return false;
    }

    impl->width = display.width;
    impl->height = display.height;
    if (scale < 100) {
        const int width = impl->width * scale / 100;
        const int height = impl->height * scale / 100;
        impl->target = impl->renderer.create_target(width, height, true);
        if (impl->target != nullptr) {
            fprintf(stderr, "3D render target: %dx%d, HUD: %dx%d\n",
                    width, height, impl->width, impl->height);
        } else {
            fprintf(stderr, "3D render target unavailable, using the window: %s\n", SDL_GetError());
        }
    }

    reset_stars(impl.get());
    impl_ = std::move(impl);
    return true;
}

static void update_stars(SceneImpl *impl, int wave, float delta)
{
    const float boost = 5.0f + static_cast<float>(wave) * 1.1f;
    for (int index = 0; index < MAX_STARS; ++index) {
        r36s::Vec3 *star = &impl->star_positions[index];
        star->z += (boost + impl->star_speeds[index]) * delta;
        if (star->z > 8.0f) {
            star->z -= 100.0f;
            star->x = star_random(impl, -45.0f, 45.0f);
            star->y = star_random(impl, -26.0f, 26.0f);
        }
    }
}

static r36s::Mat4 build_camera(const Game *game)
{
    const r36s::Vec3 eye = {game->shake_x, CAMERA_HEIGHT + game->shake_y,
                          CAMERA_DISTANCE};
    const r36s::Vec3 center = {game->shake_x * 0.6f,
                             -0.65f + game->shake_y * 0.6f, -9.0f};
    const r36s::Vec3 up = {0.0f, 1.0f, 0.0f};
    const auto view = r36s::Mat4::look_at(eye, center, up);
    const auto projection = r36s::Mat4::perspective(
        55.0f * PI / 180.0f, static_cast<float>(SCREEN_WIDTH) / SCREEN_HEIGHT, 0.1f, 140.0f);
    return projection * view;
}

static void draw_ship(SceneImpl *impl, const Game *game)
{
    /* Invulnerability dims the hull instead of hiding it, so the ship stays
     * readable (and screenshot tests can still see it). */
    const bool blinking = game->invulnerable > 0.0f &&
                          ((int)(game->invulnerable * 12.0f) % 2) == 0;
    const r36s::Color tint =
        blinking ? r36s::Color{0.35f, 0.45f, 0.60f, 1.0f} : COLOR_WHITE;
    const float bob = std::sin(game->elapsed * 2.2f) * 0.05f;
    const auto model = r36s::Mat4::translation({game->ship.x, game->ship.y + bob, game->ship.z}) *
                       r36s::Mat4::rotation_z(game->ship_bank) *
                       r36s::Mat4::rotation_x(game->ship_pitch);
    impl->renderer.draw_mesh(&impl->ship_mesh, &model, tint);
}

static void draw_enemies(SceneImpl *impl, const Game *game)
{
    for (int index = 0; index < MAX_ENEMIES; ++index) {
        const Enemy *enemy = &game->enemies[index];
        if (!enemy->active) {
            continue;
        }
        const float scale = enemy->scale * enemy->radius;
        const auto model = r36s::Mat4::translation(enemy->position) *
                           r36s::Mat4::rotation_z(enemy->spin) *
                           r36s::Mat4::rotation_y(enemy->spin * 0.7f) *
                           r36s::Mat4::scale(scale, scale, scale);
        impl->renderer.draw_mesh(&impl->enemy_mesh, &model,
                                COLOR_WHITE);
    }
}

static int push_billboard(r36s::Vertex3d *vertices, int count, int capacity,
                          r36s::Vec3 center, float half_width, float half_height,
                          r36s::Color color)
{
    if (count + 6 > capacity) {
        return count;
    }
    const r36s::Vec3 normal = {0.0f, 0.0f, 1.0f};
    const r36s::Vec3 corners[4] = {
        vec3(center.x - half_width, center.y - half_height, center.z),
        vec3(center.x + half_width, center.y - half_height, center.z),
        vec3(center.x + half_width, center.y + half_height, center.z),
        vec3(center.x - half_width, center.y + half_height, center.z)
    };
    static const int order[6] = {0, 1, 2, 0, 2, 3};
    for (int index = 0; index < 6; ++index) {
        r36s::Vertex3d *vertex = &vertices[count++];
        const r36s::Vec3 position = corners[order[index]];
        vertex->x = position.x;
        vertex->y = position.y;
        vertex->z = position.z;
        vertex->nx = normal.x;
        vertex->ny = normal.y;
        vertex->nz = normal.z;
        vertex->r = color.r;
        vertex->g = color.g;
        vertex->b = color.b;
    }
    return count;
}

static void draw_stars(SceneImpl *impl)
{
    static r36s::Vertex3d vertices[MAX_STARS * 6];
    const int capacity = (int)(sizeof(vertices) / sizeof(vertices[0]));
    int count = 0;
    for (int index = 0; index < MAX_STARS; ++index) {
        const r36s::Vec3 position = impl->star_positions[index];
        /* Stars closer than the ship would rasterize as giant squares. */
        if (position.z > 0.0f) {
            continue;
        }
        const float size = impl->star_sizes[index];
        const float shade = 0.50f + 0.50f *
                                        (impl->star_speeds[index] / 24.0f);
        const r36s::Color color = {0.62f * shade, 0.72f * shade,
                                 1.00f * shade, 1.0f};
        count = push_billboard(vertices, count, capacity, position, size, size,
                               color);
    }
    if (count == 0) {
        return;
    }
    const r36s::Mat4 identity;
    impl->renderer.draw_triangles(std::span{vertices}.first(count), identity,
                                  COLOR_WHITE, false);
}

static void draw_effects(SceneImpl *impl, const Game *game)
{
    static r36s::Vertex3d vertices[MAX_BOLTS * 6 + MAX_PARTICLES * 6];
    const int capacity = (int)(sizeof(vertices) / sizeof(vertices[0]));
    int count = 0;

    for (int index = 0; index < MAX_BOLTS; ++index) {
        const Bolt *bolt = &game->bolts[index];
        if (!bolt->active) {
            continue;
        }
        const float fade = 0.35f + 0.65f * (bolt->life / bolt->max_life);
        const r36s::Color color = {COLOR_BOLT.r * fade, COLOR_BOLT.g * fade,
                                 COLOR_BOLT.b * fade, 1.0f};
        const float stretch = 0.55f + (1.0f - fade) * 0.4f;
        count = push_billboard(vertices, count, capacity, bolt->position,
                               0.07f, stretch, color);
    }
    for (int index = 0; index < MAX_PARTICLES; ++index) {
        const Particle *particle = &game->particles[index];
        if (particle->life <= 0.0f) {
            continue;
        }
        const float fade = particle->life / particle->max_life;
        const float size = particle->size * (0.35f + 0.65f * fade);
        const r36s::Color color = {particle->r * fade, particle->g * fade,
                                 particle->b * fade, 1.0f};
        count = push_billboard(vertices, count, capacity,
                               particle->position, size, size, color);
    }
    if (count == 0) {
        return;
    }
    const r36s::Mat4 identity;
    impl->renderer.set_blend(r36s::Blend::Additive);
    impl->renderer.draw_triangles(std::span{vertices}.first(count), identity,
                                  COLOR_WHITE, false);
    impl->renderer.set_blend(r36s::Blend::Opaque);
}

static void draw_footer(r36s::Gfx *gfx)
{
    gfx->rect(0, SCREEN_HEIGHT - FOOTER_HEIGHT, SCREEN_WIDTH, FOOTER_HEIGHT, COLOR_PANEL);
    gfx->text(14, SCREEN_HEIGHT - FOOTER_HEIGHT + 3, 1, COLOR_MUTED,
              "摇杆移动    按住 A 射击    Start 暂停");
}

static void draw_hud(const Game *game, r36s::Gfx *gfx, bool autoplay)
{
    char line[64];
    gfx->rect(0.0f, 0.0f, static_cast<float>(SCREEN_WIDTH), static_cast<float>(HUD_HEIGHT),
                  COLOR_PANEL);

    snprintf(line, sizeof(line), "得分 %d", game->score);
    gfx->text(14.0f, 8.0f, 1.0f, COLOR_TEXT, line);
    snprintf(line, sizeof(line), "波次 %d", game->wave);
    gfx->text(14.0f, 30.0f, 1.0f, COLOR_MUTED, line);

    const float label_width = gfx->text_width(1.0f, "生命");
    const float hearts_width = static_cast<float>(STARTING_LIVES) * 20.0f;
    const float group_width = label_width + 8.0f + hearts_width;
    float heart_x = (static_cast<float>(SCREEN_WIDTH) - group_width) * 0.5f;
    gfx->text(heart_x, 18.0f, 1.0f, COLOR_TEXT, "生命");
    heart_x += label_width + 8.0f;
    for (int index = 0; index < STARTING_LIVES; ++index) {
        gfx->rect(heart_x + static_cast<float>(index) * 20.0f + 2.0f, 21.0f, 13.0f,
                      13.0f,
                      index < game->lives ? COLOR_LIFE : COLOR_LIFE_EMPTY);
    }

    snprintf(line, sizeof(line), "最高分 %d", game->best);
    gfx->text_right((float)(SCREEN_WIDTH - 14), 8.0f, 1.0f, COLOR_MUTED, line);
    if (autoplay) {
        gfx->text_right((float)(SCREEN_WIDTH - 14), 30.0f, 1.0f, COLOR_MUTED,
                   "自动演示");
    }

    if (game->wave_banner > 0.0f) {
        snprintf(line, sizeof(line), "波次 %d", game->wave);
        gfx->text_centered(SCREEN_WIDTH * 0.5f, 78.0f, 2.0f, COLOR_ACCENT, line);
    }
}

static void draw_menu(const Game &game, r36s::Gfx &gfx)
{
    static constexpr std::array help{
        std::string_view{"方向键或左摇杆    移动星舰"},
        std::string_view{"按住 A 连续射击，每击落十架进入下一波"},
        std::string_view{"Start 暂停    Start + Select 退出"},
    };
    static constexpr r36s::MenuCopy copy{"星舰突击", "击落敌机得分，避开迎面飞来的敌舰。", "战斗结束", help};

    char summary[80];
    if (game.state == GameState::Title) {
        std::snprintf(summary, sizeof(summary), "最高分 %d", game.best);
    } else if (game.state == GameState::Pause) {
        std::snprintf(summary, sizeof(summary), "得分 %d    波次 %d    生命 %d",
                      game.score, game.wave, game.lives);
    } else {
        std::snprintf(summary, sizeof(summary), "得分 %d    波次 %d    最高分 %d",
                      game.score, game.wave, game.best);
    }
    r36s::draw_game_menu(gfx, game.state, game.menu, copy, COLOR_ACCENT, summary);
}

void Scene::render(const Game &game, r36s::Gfx &gfx,
                   const r36s::Clock &clock, float delta)
{
    if (!impl_) {
        return;
    }
    auto *impl = impl_.get();
    if (delta > 0.25f) {
        delta = 0.25f;
    }
    impl->elapsed += delta;
    update_stars(impl, game.wave, delta);

    const auto view_projection = build_camera(&game);
    const r36s::Vec3 light = {-0.407f, 0.775f, 0.484f};

    impl->renderer.begin_target(impl->target.get(), &view_projection, light);
    impl->renderer.clear(COLOR_SPACE);
    impl->renderer.set_fog(COLOR_SPACE, 28.0f, 88.0f);
    impl->renderer.set_blend(r36s::Blend::Opaque);

    impl->renderer.set_blend(r36s::Blend::Additive);
    draw_stars(impl);
    impl->renderer.set_blend(r36s::Blend::Opaque);
    if (game.state != GameState::Over) {
        draw_ship(impl, &game);
    }
    draw_enemies(impl, &game);
    draw_effects(impl, &game);

    gfx.begin();
    gfx.draw_target(impl->target.get(), 0.0f, 0.0f,
                         static_cast<float>(impl->width), static_cast<float>(impl->height));
    if (game.state != GameState::Title) {
        draw_hud(&game, &gfx, game.autoplay);
        draw_footer(&gfx);
    }
    if (game.state != GameState::Play) {
        draw_menu(game, gfx);
    }
    r36s::draw_game_fps(gfx, clock, COLOR_ACCENT);
    gfx.end();
}
