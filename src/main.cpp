#include <engine/window.h>
#include <engine/shader.h>
#include <engine/camera.h>
#include <engine/mesh.h>
#include <engine/obj_loader.h>
#include <engine/instance_buffer.h>
#include <engine/renderer.h>
#include <engine/light.h>
#include <engine/material.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <SDL2/SDL.h>
#include <vector>
#include <array>
#include <random>
#include <cmath>
#include <algorithm>
#include <cstdio>

#include "flight/ship.h"
#include "combat/projectile.h"
#include "ai/enemy.h"
#include "world/sector_map.h"

// ── Shaders ────────────────────────────────────────────────────────────────

static const char* VERT = R"glsl(
#version 330 core
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec2 a_uv;
out vec3 v_world_pos;
out vec3 v_world_normal;
uniform mat4 u_model;
uniform mat4 u_view;
uniform mat4 u_projection;
void main() {
    vec4 world = u_model * vec4(a_pos, 1.0);
    v_world_pos    = world.xyz;
    v_world_normal = mat3(u_model) * a_normal;
    gl_Position    = u_projection * u_view * world;
}
)glsl";

static const char* FRAG = R"glsl(
#version 330 core
in vec3 v_world_pos;
in vec3 v_world_normal;
out vec4 out_colour;
uniform vec3  u_view_pos;
uniform vec3  u_mat_ambient;
uniform vec3  u_mat_diffuse;
uniform vec3  u_mat_specular;
uniform float u_mat_shininess;
uniform vec3  u_dir_light_dir;
uniform vec3  u_dir_light_colour;
uniform float u_dir_light_intensity;
uniform vec3  u_fill_dir;
uniform vec3  u_fill_colour;
uniform float u_fill_intensity;
void main() {
    vec3 N = normalize(v_world_normal);
    vec3 V = normalize(u_view_pos - v_world_pos);
    vec3 c = u_mat_ambient;
    vec3 L = normalize(-u_dir_light_dir);
    vec3 H = normalize(L + V);
    float diff = max(dot(N, L), 0.0);
    float spec = pow(max(dot(N, H), 0.0), u_mat_shininess);
    c += (diff * u_mat_diffuse + spec * u_mat_specular)
         * u_dir_light_colour * u_dir_light_intensity;
    float fill_d = max(dot(N, normalize(-u_fill_dir)), 0.0);
    c += fill_d * u_mat_diffuse * u_fill_colour * u_fill_intensity;
    out_colour = vec4(c, 1.0);
}
)glsl";

static const char* INST_VERT = R"glsl(
#version 330 core
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec2 a_uv;
layout(location = 3) in vec4 i_col0;
layout(location = 4) in vec4 i_col1;
layout(location = 5) in vec4 i_col2;
layout(location = 6) in vec4 i_col3;
out vec3 v_world_pos;
out vec3 v_world_normal;
uniform mat4 u_view;
uniform mat4 u_projection;
void main() {
    mat4 model = mat4(i_col0, i_col1, i_col2, i_col3);
    vec4 world = model * vec4(a_pos, 1.0);
    v_world_pos    = world.xyz;
    v_world_normal = mat3(model) * a_normal;
    gl_Position    = u_projection * u_view * world;
}
)glsl";

static const char* EMISSIVE_VERT = R"glsl(
#version 330 core
layout(location = 0) in vec3 a_pos;
uniform mat4 u_model;
uniform mat4 u_view;
uniform mat4 u_projection;
void main() { gl_Position = u_projection * u_view * u_model * vec4(a_pos, 1.0); }
)glsl";

static const char* EMISSIVE_FRAG = R"glsl(
#version 330 core
out vec4 out_colour;
uniform vec3  u_colour;
uniform float u_alpha;
void main() { out_colour = vec4(u_colour, u_alpha); }
)glsl";

// HUD shader — ignores model/view/proj; positions quads directly in NDC
static const char* HUD_VERT = R"glsl(
#version 330 core
layout(location = 0) in vec3 a_pos;
uniform vec2 u_ndc_pos;   // bottom-left corner in NDC [-1,1]
uniform vec2 u_ndc_size;  // width/height in NDC units
void main() {
    vec2 p = u_ndc_pos + (a_pos.xy + 1.0) * 0.5 * u_ndc_size;
    gl_Position = vec4(p, 0.0, 1.0);
}
)glsl";

static const char* HUD_FRAG = R"glsl(
#version 330 core
out vec4 out_colour;
uniform vec3  u_colour;
uniform float u_alpha;
void main() { out_colour = vec4(u_colour, u_alpha); }
)glsl";

// ── Input ──────────────────────────────────────────────────────────────────
struct Input {
    float pitch, yaw, roll, throttle;
    bool fire;
    bool confirm;   // Enter — confirm map selection
    bool nav_up;    // Up arrow — cycle selection up
    bool nav_down;  // Down arrow — cycle selection down
    bool restart;   // R — restart run
};

static Input read_input() {
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    return {
        (k[SDL_SCANCODE_W]      ? 1.f  : 0.f) + (k[SDL_SCANCODE_S]     ? -1.f : 0.f),
        (k[SDL_SCANCODE_A]      ? 1.f  : 0.f) + (k[SDL_SCANCODE_D]     ? -1.f : 0.f),
        (k[SDL_SCANCODE_Q]      ? -1.f : 0.f) + (k[SDL_SCANCODE_E]     ?  1.f : 0.f),
        (k[SDL_SCANCODE_LSHIFT] ? 1.f  : 0.f) + (k[SDL_SCANCODE_LCTRL] ? -1.f : 0.f),
        k[SDL_SCANCODE_SPACE]  != 0,
        k[SDL_SCANCODE_RETURN] != 0,
        k[SDL_SCANCODE_UP]     != 0,
        k[SDL_SCANCODE_DOWN]   != 0,
        k[SDL_SCANCODE_R]      != 0,
    };
}

// ── Asteroids ──────────────────────────────────────────────────────────────
struct Rock {
    glm::vec3 axis;
    float orbit_r, orbit_spd, orbit_phase, orbit_tilt, spin_spd, scale;
};
static const int NUM_ROCKS = 500;

// ── Game states ────────────────────────────────────────────────────────────
enum class GameState { PLAYING, SECTOR_MAP, LOSE, RUN_COMPLETE };

// ── Pixel font: 5×7 bitmaps ────────────────────────────────────────────────
// Bit 4 = leftmost column, bit 0 = rightmost. Row 0 = top row.
struct GlyphBitmap { uint8_t rows[7]; };
static GlyphBitmap pixel_glyph(char c) {
    switch (c) {
    case 'P': return {{0b11110,0b10001,0b10001,0b11110,0b10000,0b10000,0b10000}};
    case 'R': return {{0b11110,0b10001,0b10001,0b11110,0b10100,0b10010,0b10001}};
    case 'E': return {{0b11111,0b10000,0b10000,0b11110,0b10000,0b10000,0b11111}};
    case 'S': return {{0b01111,0b10000,0b10000,0b01110,0b00001,0b00001,0b11110}};
    case 'T': return {{0b11111,0b00100,0b00100,0b00100,0b00100,0b00100,0b00100}};
    case 'O': return {{0b01110,0b10001,0b10001,0b10001,0b10001,0b10001,0b01110}};
    case 'W': return {{0b10001,0b10001,0b10001,0b10101,0b10101,0b11011,0b01010}};
    case 'N': return {{0b10001,0b11001,0b10101,0b10011,0b10001,0b10001,0b10001}};
    case 'I': return {{0b01110,0b00100,0b00100,0b00100,0b00100,0b00100,0b01110}};
    case 'B': return {{0b11110,0b10001,0b10001,0b11110,0b10001,0b10001,0b11110}};
    case 'C': return {{0b01111,0b10000,0b10000,0b10000,0b10000,0b10000,0b01111}};
    case 'D': return {{0b11110,0b10001,0b10001,0b10001,0b10001,0b10001,0b11110}};
    case 'F': return {{0b11111,0b10000,0b10000,0b11110,0b10000,0b10000,0b10000}};
    case 'G': return {{0b01111,0b10000,0b10000,0b10111,0b10001,0b10001,0b01111}};
    case 'H': return {{0b10001,0b10001,0b10001,0b11111,0b10001,0b10001,0b10001}};
    case 'J': return {{0b00111,0b00001,0b00001,0b00001,0b10001,0b10001,0b01110}};
    case 'K': return {{0b10001,0b10010,0b10100,0b11000,0b10100,0b10010,0b10001}};
    case 'L': return {{0b10000,0b10000,0b10000,0b10000,0b10000,0b10000,0b11111}};
    case 'M': return {{0b10001,0b11011,0b10101,0b10001,0b10001,0b10001,0b10001}};
    case 'Q': return {{0b01110,0b10001,0b10001,0b10001,0b10101,0b10011,0b01111}};
    case 'U': return {{0b10001,0b10001,0b10001,0b10001,0b10001,0b10001,0b01110}};
    case 'V': return {{0b10001,0b10001,0b10001,0b01010,0b01010,0b00100,0b00100}};
    case 'X': return {{0b10001,0b10001,0b01010,0b00100,0b01010,0b10001,0b10001}};
    case 'Y': return {{0b10001,0b10001,0b01010,0b00100,0b00100,0b00100,0b00100}};
    case 'Z': return {{0b11111,0b00001,0b00010,0b00100,0b01000,0b10000,0b11111}};
    case '-': return {{0b00000,0b00000,0b00000,0b01110,0b00000,0b00000,0b00000}};
    case ':': return {{0b00000,0b00100,0b00100,0b00000,0b00100,0b00100,0b00000}};
    case '0': return {{0b01110,0b10001,0b10011,0b10101,0b11001,0b10001,0b01110}};
    case '1': return {{0b00100,0b01100,0b00100,0b00100,0b00100,0b00100,0b01110}};
    case '2': return {{0b01110,0b10001,0b00001,0b00110,0b01000,0b10000,0b11111}};
    case '3': return {{0b11110,0b00001,0b00001,0b01110,0b00001,0b00001,0b11110}};
    case '4': return {{0b00010,0b00110,0b01010,0b10010,0b11111,0b00010,0b00010}};
    case '5': return {{0b11111,0b10000,0b10000,0b11110,0b00001,0b00001,0b11110}};
    case '6': return {{0b01110,0b10000,0b10000,0b11110,0b10001,0b10001,0b01110}};
    case '7': return {{0b11111,0b00001,0b00010,0b00100,0b01000,0b01000,0b01000}};
    case '8': return {{0b01110,0b10001,0b10001,0b01110,0b10001,0b10001,0b01110}};
    case '9': return {{0b01110,0b10001,0b10001,0b01111,0b00001,0b00001,0b01110}};
    default:  return {{0,0,0,0,0,0,0}}; // space / unknown
    }
}

// ── Material drops ─────────────────────────────────────────────────────────
struct MaterialDrop {
    glm::vec3 position;
    bool      active = false;
};
static constexpr int MAX_MAT_DROPS = 128;

int main() {
    auto window = engine::Window::create("Rogue Flight", 1280, 720);
    engine::Renderer renderer;
    renderer.init();

    auto shader      = engine::Shader::from_source(VERT,          FRAG);
    auto inst_shader = engine::Shader::from_source(INST_VERT,     FRAG);
    auto emit_shader = engine::Shader::from_source(EMISSIVE_VERT, EMISSIVE_FRAG);
    auto hud_shader  = engine::Shader::from_source(HUD_VERT,      HUD_FRAG);

    auto ship_mesh = engine::load_obj("assets/models/ship.obj");
    auto rock_mesh = engine::load_obj("assets/models/rock.obj");
    auto node_mesh = engine::load_obj("assets/models/rock.obj"); // map nodes

    auto quad = engine::Mesh::fullscreen_quad();

    // ── Asteroids ──────────────────────────────────────────────────────────
    std::mt19937 rng(17);
    auto randf = [&](float lo, float hi) {
        return lo + (hi - lo) * (rng() / float(rng.max()));
    };
    std::vector<Rock> rocks(NUM_ROCKS);
    for (auto& r : rocks) {
        r.orbit_r     = randf(30.f, 120.f);
        r.orbit_spd   = randf(0.02f, 0.12f) * (rng() % 2 ? 1.f : -1.f);
        r.orbit_phase = randf(0.f, 6.28f);
        r.orbit_tilt  = randf(-0.25f, 0.25f);
        r.axis        = glm::normalize(glm::vec3(randf(-1,1), randf(-1,1), randf(-1,1)));
        r.spin_spd    = randf(0.1f, 0.8f);
        r.scale       = randf(0.4f, 3.5f);
    }
    std::vector<glm::mat4> rock_transforms(NUM_ROCKS);
    auto ibuf = engine::InstanceBuffer::create(rock_transforms);
    rock_mesh.set_instances(ibuf);

    // ── Lighting ───────────────────────────────────────────────────────────
    glm::vec3 sun_pos   = {180.f, 60.f, 120.f};
    glm::vec3 sun_color = {1.0f, 0.92f, 0.7f};

    engine::DirectionalLight sun_light;
    sun_light.direction = glm::normalize(sun_pos);
    sun_light.colour    = sun_color;
    sun_light.intensity = 0.9f;

    glm::vec3 fill_dir       = glm::normalize(sun_pos);
    glm::vec3 fill_colour    = {0.2f, 0.28f, 0.45f};
    float     fill_intensity = 0.22f;

    auto set_lights = [&](engine::Shader& sh) {
        sun_light.apply(sh);
        sh.set("u_fill_dir",       fill_dir);
        sh.set("u_fill_colour",    fill_colour);
        sh.set("u_fill_intensity", fill_intensity);
    };

    // ── Materials ──────────────────────────────────────────────────────────
    engine::Material hull;
    hull.ambient   = {0.03f, 0.04f, 0.05f};
    hull.diffuse   = {0.35f, 0.45f, 0.55f};
    hull.specular  = {0.7f, 0.8f, 0.9f};
    hull.shininess = 64.f;

    engine::Material enemy_hull;
    enemy_hull.ambient   = {0.05f, 0.02f, 0.02f};
    enemy_hull.diffuse   = {0.6f,  0.15f, 0.15f};
    enemy_hull.specular  = {0.8f,  0.4f,  0.4f};
    enemy_hull.shininess = 48.f;

    engine::Material rock_mat;
    rock_mat.ambient   = {0.03f, 0.03f, 0.03f};
    rock_mat.diffuse   = {0.40f, 0.36f, 0.30f};
    rock_mat.specular  = {0.05f, 0.05f, 0.05f};
    rock_mat.shininess = 6.f;

    // ── Mutable run state ──────────────────────────────────────────────────
    world::SectorMap  sector_map;
    flight::Ship      player;
    float             player_health = 100.f;
    float             fire_timer    = 0.f;
    std::vector<ai::Enemy>      enemies;
    combat::ProjectilePool      projectiles;
    std::array<MaterialDrop, MAX_MAT_DROPS> mat_drops{};
    int               player_mats  = 0;
    glm::vec3 cam_pos    = {0.f, 2.f, -8.f};
    glm::vec3 cam_target = {0.f, 0.f,  0.f};
    GameState state      = GameState::PLAYING;

    // Spawn enemies for the current sector node
    auto spawn_encounter = [&]() {
        enemies.clear();
        int n = sector_map.enemy_count();
        for (int i = 0; i < n; ++i) {
            ai::Enemy e;
            // Spread enemies around the arena
            float angle = (float)i / n * 6.28f;
            e.ship.position = {
                std::cos(angle) * 50.f,
                (i % 2 == 0 ? 1.f : -1.f) * 8.f,
                std::sin(angle) * 50.f
            };
            // Stagger fire timers so they don't all shoot at once
            e.fire_timer = i * 0.4f;
            enemies.push_back(e);
        }
        for (auto& p : projectiles) p.active = false;
        for (auto& d : mat_drops)   d.active = false;
    };

    auto start_run = [&]() {
        sector_map    = world::SectorMap::generate(SDL_GetTicks());
        player        = flight::Ship{};
        player_health = 100.f;
        player_mats   = 0;
        fire_timer    = 0.f;
        cam_pos       = {0.f, 2.f, -8.f};
        cam_target    = {0.f, 0.f,  0.f};
        state         = GameState::PLAYING;
        spawn_encounter();
    };

    start_run();

    // ── Navigation key edge detection ─────────────────────────────────────
    bool prev_confirm  = false;
    bool prev_nav_up   = false;
    bool prev_nav_down = false;
    bool prev_restart  = false;

    const float DT   = 1.f / 60.f;
    Uint32 prev_time = SDL_GetTicks();
    float  accum     = 0.f;

    while (!window.should_close()) {
        window.poll();

        Uint32 now = SDL_GetTicks();
        accum += (now - prev_time) / 1000.f;
        prev_time = now;
        accum = std::min(accum, 0.25f);

        float t   = now / 1000.f;
        auto  in  = read_input();

        // Edge-detected map navigation
        bool pressed_confirm  = in.confirm  && !prev_confirm;
        bool pressed_nav_up   = in.nav_up   && !prev_nav_up;
        bool pressed_nav_down = in.nav_down && !prev_nav_down;
        bool pressed_restart  = in.restart  && !prev_restart;
        prev_confirm  = in.confirm;
        prev_nav_up   = in.nav_up;
        prev_nav_down = in.nav_down;
        prev_restart  = in.restart;

        // ── State machine ──────────────────────────────────────────────────
        if (state == GameState::PLAYING) {

            while (accum >= DT) {
                player.update(DT, in.pitch, in.yaw, in.roll, in.throttle);

                fire_timer -= DT;
                if (in.fire && fire_timer <= 0.f) {
                    projectiles.fire(
                        player.position + player.forward() * 2.5f,
                        player.forward() * 120.f + player.velocity,
                        2.5f, 25.f, true
                    );
                    fire_timer = 0.15f;
                }

                for (auto& e : enemies) {
                    if (e.dead) continue;
                    glm::vec3 pp, pv;
                    if (e.update(DT, player.position, pp, pv))
                        projectiles.fire(pp, pv, 2.5f, 20.f, false);
                }

                projectiles.update(DT);

                constexpr float R = 2.5f;
                for (auto& p : projectiles) {
                    if (!p.active) continue;
                    if (p.from_player) {
                        for (auto& e : enemies) {
                            if (e.dead) continue;
                            if (glm::length(p.position - e.ship.position) < R) {
                                bool was_dead = e.dead;
                                e.take_damage(p.damage);
                                p.active = false;
                                if (!was_dead && e.dead) {
                                    // Drop 1-3 materials at death position
                                    int drops = 1 + sector_map.nodes[sector_map.current].depth % 3;
                                    for (int mi = 0; mi < drops; ++mi) {
                                        for (auto& d : mat_drops) {
                                            if (!d.active) {
                                                d.position = e.ship.position + glm::vec3(
                                                    randf(-3.f,3.f), randf(-3.f,3.f), randf(-3.f,3.f));
                                                d.active = true;
                                                break;
                                            }
                                        }
                                    }
                                }
                                break;
                            }
                        }
                    } else {
                        if (glm::length(p.position - player.position) < R) {
                            player_health -= p.damage;
                            p.active = false;
                        }
                    }
                }

                // Collect nearby material drops
                for (auto& d : mat_drops) {
                    if (!d.active) continue;
                    if (glm::length(d.position - player.position) < 5.f) {
                        d.active = false;
                        ++player_mats;
                    }
                }

                bool all_dead = true;
                for (auto& e : enemies) if (!e.dead) { all_dead = false; break; }

                if (all_dead)           state = GameState::SECTOR_MAP;
                if (player_health <= 0) state = GameState::LOSE;

                accum -= DT;
            }

        } else if (state == GameState::SECTOR_MAP) {

            accum = 0.f;
            auto avail = sector_map.available();
            if (!avail.empty()) {
                if (pressed_nav_up)
                    sector_map.selected = (sector_map.selected + 1) % (int)avail.size();
                if (pressed_nav_down)
                    sector_map.selected = ((sector_map.selected - 1) + (int)avail.size()) % (int)avail.size();
                if (pressed_confirm) {
                    sector_map.advance(avail[sector_map.selected]);
                    if (sector_map.run_complete()) {
                        state = GameState::RUN_COMPLETE;
                    } else {
                        spawn_encounter();
                        state = GameState::PLAYING;
                    }
                }
            }

        } else {
            accum = 0.f;
            if (pressed_restart) start_run();
        }

        // ── Asteroid transforms ────────────────────────────────────────────
        for (int i = 0; i < NUM_ROCKS; ++i) {
            auto& r = rocks[i];
            float ang = r.orbit_phase + t * r.orbit_spd;
            glm::vec3 pos = {
                std::cos(ang) * r.orbit_r,
                std::sin(ang * 0.6f) * r.orbit_r * r.orbit_tilt,
                std::sin(ang) * r.orbit_r
            };
            glm::mat4 m = glm::translate(glm::mat4(1.f), pos);
            m = glm::rotate(m, t * r.spin_spd, r.axis);
            m = glm::scale(m, glm::vec3(r.scale));
            rock_transforms[i] = m;
        }
        ibuf.update(rock_transforms);

        // ── Chase camera ───────────────────────────────────────────────────
        glm::vec3 want_pos    = player.position - player.forward() * 6.f + player.up() * 1.5f;
        glm::vec3 want_target = player.position + player.forward() * 4.f;
        float pos_lag    = 1.f - std::pow(0.04f, DT);
        float target_lag = 1.f - std::pow(0.12f, DT);
        cam_pos    = glm::mix(cam_pos,    want_pos,    pos_lag);
        cam_target = glm::mix(cam_target, want_target, target_lag);

        auto camera = engine::Camera::perspective(70.f, window.aspect(), 0.05f, 5000.f);
        camera.look_at(cam_pos, cam_target, player.up());

        glViewport(0, 0, window.width(), window.height());

        // ── Shared 2D draw helpers ─────────────────────────────────────────
        float W = (float)window.width(), H = (float)window.height();
        glm::mat4 I(1.f);

        auto hud_fill = [&](float px, float py, float pw, float ph,
                            glm::vec3 c, float a = 1.f) {
            glm::vec2 ndc_pos  = { px/W * 2.f - 1.f, py/H * 2.f - 1.f };
            glm::vec2 ndc_size = { pw/W * 2.f,        ph/H * 2.f       };
            hud_shader.use();
            hud_shader.set("u_ndc_pos",  ndc_pos);
            hud_shader.set("u_ndc_size", ndc_size);
            hud_shader.set("u_colour",   c);
            hud_shader.set("u_alpha",    a);
            renderer.draw(quad, hud_shader, I, I, I);
        };

        auto hud_outline = [&](float px, float py, float pw, float ph,
                               glm::vec3 c, float a = 1.f, float lw = 2.f) {
            hud_fill(px,        py,        pw, lw, c, a);
            hud_fill(px,        py+ph-lw,  pw, lw, c, a);
            hud_fill(px,        py,        lw, ph, c, a);
            hud_fill(px+pw-lw,  py,        lw, ph, c, a);
        };

        constexpr float FPS = 4.f, FGAP = 1.f, FINTER = 4.f;
        constexpr float FCHAR_W = 5.f*(FPS+FGAP) - FGAP + FINTER;
        constexpr float FCHAR_H = 7.f*(FPS+FGAP) - FGAP;

        auto draw_text = [&](const char* str, float ox, float oy,
                             glm::vec3 c, float a = 1.f) {
            float x = ox;
            for (const char* cp = str; *cp; ++cp) {
                auto g = pixel_glyph(*cp);
                for (int row = 0; row < 7; ++row) {
                    float ry = oy + (6 - row) * (FPS + FGAP);
                    for (int bit = 4; bit >= 0; --bit) {
                        if (g.rows[row] & (1 << bit))
                            hud_fill(x + (4 - bit) * (FPS + FGAP), ry, FPS, FPS, c, a);
                    }
                }
                x += FCHAR_W;
            }
        };

        auto world_to_screen = [&](glm::vec3 wp) -> glm::vec2 {
            glm::vec4 clip = camera.projection() * camera.view() * glm::vec4(wp, 1.f);
            if (clip.w <= 0.f) return { -9999.f, -9999.f };
            glm::vec3 ndc = glm::vec3(clip) / clip.w;
            return { (ndc.x * 0.5f + 0.5f) * W, (ndc.y * 0.5f + 0.5f) * H };
        };

        // ── Render: scene (always drawn as background) ─────────────────────
        renderer.clear({0.0f, 0.0f, 0.015f, 1.0f});

        inst_shader.use();
        inst_shader.set("u_view_pos", cam_pos);
        rock_mat.apply(inst_shader);
        set_lights(inst_shader);
        renderer.draw_instanced(rock_mesh, inst_shader, NUM_ROCKS,
                                camera.view(), camera.projection());

        if (player_health > 0.f) {
            shader.use();
            shader.set("u_view_pos", cam_pos);
            hull.apply(shader);
            set_lights(shader);
            renderer.draw(ship_mesh, shader, player.model_matrix(),
                          camera.view(), camera.projection());
        }

        for (auto& e : enemies) {
            if (e.dead) continue;
            shader.use();
            shader.set("u_view_pos", cam_pos);
            enemy_hull.apply(shader);
            set_lights(shader);
            renderer.draw(ship_mesh, shader, e.ship.model_matrix(),
                          camera.view(), camera.projection());
        }

        for (auto& p : projectiles) {
            if (!p.active) continue;
            glm::mat4 m = glm::scale(glm::translate(glm::mat4(1.f), p.position),
                                     glm::vec3(0.12f));
            glm::vec3 col = p.from_player ? glm::vec3(0.4f, 0.9f, 1.0f)
                                           : glm::vec3(1.0f, 0.35f, 0.1f);
            emit_shader.use();
            emit_shader.set("u_colour", col);
            emit_shader.set("u_alpha",  1.f);
            renderer.draw(rock_mesh, emit_shader, m, camera.view(), camera.projection());
        }

        // Material drops
        for (auto& d : mat_drops) {
            if (!d.active) continue;
            glm::mat4 dm = glm::scale(
                glm::rotate(
                    glm::translate(glm::mat4(1.f), d.position),
                    t * 2.f, glm::vec3(0.4f, 1.f, 0.3f)),
                glm::vec3(0.18f));
            emit_shader.use();
            emit_shader.set("u_colour", glm::vec3(1.f, 0.75f, 0.1f));
            emit_shader.set("u_alpha",  1.f);
            renderer.draw(rock_mesh, emit_shader, dm, camera.view(), camera.projection());
        }

        // Sun marker
        {
            glm::mat4 sm = glm::scale(glm::translate(glm::mat4(1.f), sun_pos), glm::vec3(8.f));
            emit_shader.use();
            emit_shader.set("u_colour", sun_color * 1.8f);
            emit_shader.set("u_alpha",  1.f);
            renderer.draw(node_mesh, emit_shader, sm, camera.view(), camera.projection());
        }

        // ── Render: sector map overlay ─────────────────────────────────────
        if (state == GameState::SECTOR_MAP) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDisable(GL_DEPTH_TEST);

            // Dark background overlay
            emit_shader.use();
            emit_shader.set("u_colour", glm::vec3(0.f));
            emit_shader.set("u_alpha",  0.72f);
            renderer.draw(quad, emit_shader, I, I, I);

            glEnable(GL_DEPTH_TEST);
            glDisable(GL_BLEND);

            // Draw nodes using orthographic projection
            float aspect = window.aspect();
            glm::mat4 ortho = glm::ortho(-10.f * aspect, 10.f * aspect,
                                         -10.f, 10.f, -10.f, 10.f);
            glm::mat4 ortho_view(1.f);

            auto avail = sector_map.available();

            for (int i = 0; i < (int)sector_map.nodes.size(); ++i) {
                auto& n = sector_map.nodes[i];
                glm::vec3 pos3 = {n.map_pos.x, n.map_pos.y, 0.f};

                bool is_current   = (i == sector_map.current);
                bool is_available = std::find(avail.begin(), avail.end(), i) != avail.end();
                bool is_selected  = is_available &&
                    (avail[sector_map.selected] == i);

                glm::vec3 col;
                float     scale;
                if (is_current) {
                    col = {0.3f, 0.6f, 1.0f};  // blue = you are here
                    scale = 0.5f;
                } else if (is_selected) {
                    col   = {0.2f + 0.3f * std::sin(t * 4.f), 1.0f, 0.3f}; // pulsing green
                    scale = 0.55f;
                } else if (is_available) {
                    col = {0.1f, 0.7f, 0.2f};  // green = reachable
                    scale = 0.45f;
                } else if (n.visited) {
                    col = {0.3f, 0.3f, 0.3f};  // grey = visited
                    scale = 0.35f;
                } else {
                    col = {0.15f, 0.15f, 0.2f}; // dark = unknown
                    scale = 0.35f;
                }

                glm::mat4 m = glm::scale(glm::translate(glm::mat4(1.f), pos3),
                                         glm::vec3(scale));
                emit_shader.use();
                emit_shader.set("u_colour", col);
                emit_shader.set("u_alpha",  1.f);
                renderer.draw(node_mesh, emit_shader, m, ortho_view, ortho);
            }

            // Keymap
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDisable(GL_DEPTH_TEST);
            {
                const char* line1 = "UP DN - NAVIGATE";
                const char* line2 = "ENTER - CONFIRM";
                int n1 = 0, n2 = 0;
                for (const char* p = line1; *p; ++p) ++n1;
                for (const char* p = line2; *p; ++p) ++n2;
                float w1 = n1 * FCHAR_W - FINTER;
                float w2 = n2 * FCHAR_W - FINTER;
                glm::vec3 dim = {0.55f, 0.55f, 0.55f};
                draw_text(line1, W*0.5f - w1*0.5f, 44.f,                 dim, 0.85f);
                draw_text(line2, W*0.5f - w2*0.5f, 44.f + FCHAR_H + 8.f, dim, 0.85f);
            }
            glEnable(GL_DEPTH_TEST);
            glDisable(GL_BLEND);
        }

        // ── End-state overlay ──────────────────────────────────────────────
        if (state == GameState::LOSE || state == GameState::RUN_COMPLETE) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDisable(GL_DEPTH_TEST);

            glm::vec3 overlay_col = (state == GameState::RUN_COMPLETE)
                            ? glm::vec3(0.1f, 0.6f, 0.1f)
                            : glm::vec3(0.6f, 0.05f, 0.05f);
            emit_shader.use();
            emit_shader.set("u_colour", overlay_col);
            emit_shader.set("u_alpha",  0.55f);
            renderer.draw(quad, emit_shader, I, I, I);

            float text_w = 7.f * FCHAR_W - FINTER;
            draw_text("PRESS R",
                      W*0.5f - text_w*0.5f,
                      H*0.5f - FCHAR_H*0.5f,
                      {0.95f, 0.95f, 0.95f}, 0.95f);

            glEnable(GL_DEPTH_TEST);
            glDisable(GL_BLEND);
        }

        // ── HUD ────────────────────────────────────────────────────────────
        if (state == GameState::PLAYING) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDisable(GL_DEPTH_TEST);

            // Health bar — bottom-left
            constexpr float BAR_W = 200.f, BAR_H = 14.f, BAR_X = 14.f, BAR_Y = 14.f;
            float hp_frac = std::max(0.f, player_health / 100.f);
            glm::vec3 hp_col = glm::mix(glm::vec3(0.9f,0.15f,0.1f),
                                        glm::vec3(0.15f,0.9f,0.2f), hp_frac);
            hud_fill(BAR_X, BAR_Y, BAR_W,          BAR_H, {0.08f,0.08f,0.08f}, 0.70f);
            hud_fill(BAR_X, BAR_Y, BAR_W * hp_frac,BAR_H, hp_col,              0.90f);
            hud_outline(BAR_X, BAR_Y, BAR_W, BAR_H, {0.55f,0.55f,0.55f}, 0.80f);

            // Speed bar — just above health bar
            constexpr float SPD_Y = BAR_Y + BAR_H + 6.f;
            constexpr float MAX_SPD = 60.f;
            float spd_frac = std::min(1.f, glm::length(player.velocity) / MAX_SPD);
            hud_fill(BAR_X, SPD_Y, BAR_W,             BAR_H, {0.08f,0.08f,0.08f}, 0.70f);
            hud_fill(BAR_X, SPD_Y, BAR_W * spd_frac,  BAR_H, {0.2f,0.5f,1.0f},   0.90f);
            hud_outline(BAR_X, SPD_Y, BAR_W, BAR_H, {0.55f,0.55f,0.55f}, 0.80f);

            // Crosshair — screen centre
            constexpr float ARM = 12.f, GAP = 6.f, THICK = 2.f;
            float cx = W * 0.5f, cy = H * 0.5f;
            glm::vec3 ch = {0.88f, 0.88f, 0.88f};
            hud_fill(cx - THICK*0.5f, cy + GAP,       THICK, ARM,  ch, 0.85f); // up
            hud_fill(cx - THICK*0.5f, cy - GAP - ARM, THICK, ARM,  ch, 0.85f); // down
            hud_fill(cx + GAP,        cy - THICK*0.5f, ARM,  THICK,ch, 0.85f); // right
            hud_fill(cx - GAP - ARM,  cy - THICK*0.5f, ARM,  THICK,ch, 0.85f); // left

            // Enemy bracket + lead indicator — nearest living enemy
            ai::Enemy* nearest = nullptr;
            float nearest_dist = 1e9f;
            for (auto& e : enemies) {
                if (e.dead) continue;
                float d = glm::length(e.ship.position - player.position);
                if (d < nearest_dist) { nearest_dist = d; nearest = &e; }
            }
            if (nearest) {
                glm::vec2 sp = world_to_screen(nearest->ship.position);
                if (sp.x > 0.f && sp.x < W && sp.y > 0.f && sp.y < H) {
                    constexpr float BW = 32.f, BH = 24.f;
                    hud_outline(sp.x - BW*0.5f, sp.y - BH*0.5f, BW, BH,
                                {1.f,0.3f,0.2f}, 0.90f);

                    // Lead indicator: where to aim to intercept
                    float travel = nearest_dist / 120.f;
                    glm::vec3 lead = nearest->ship.position + nearest->ship.velocity * travel;
                    glm::vec2 lsp = world_to_screen(lead);
                    if (lsp.x > 0.f && lsp.x < W && lsp.y > 0.f && lsp.y < H) {
                        constexpr float LS = 6.f;
                        hud_fill(lsp.x - LS*0.5f, lsp.y - LS*0.5f, LS, LS,
                                 {1.f,1.f,0.3f}, 0.85f);
                    }
                }
            }

            // Material count — bottom-right
            char mat_buf[12];
            std::snprintf(mat_buf, sizeof(mat_buf), "M:%d", player_mats);
            int n_chars = 0;
            for (const char* cp = mat_buf; *cp; ++cp) ++n_chars;
            float mc_w = n_chars * FCHAR_W - FINTER;
            draw_text(mat_buf, W - 14.f - mc_w, 14.f, {1.f, 0.75f, 0.1f}, 0.9f);

            glEnable(GL_DEPTH_TEST);
            glDisable(GL_BLEND);
        }

        window.swap();
    }
    return 0;
}
