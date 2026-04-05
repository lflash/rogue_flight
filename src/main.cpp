#include <engine/window.h>
#include <engine/shader.h>
#include <engine/camera.h>
#include <engine/obj_loader.h>
#include <engine/instance_buffer.h>
#include <engine/renderer.h>
#include <engine/light.h>
#include <engine/material.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <SDL2/SDL.h>
#include <vector>
#include <random>
#include <cmath>
#include <algorithm>

#include "flight/ship.h"
#include "combat/projectile.h"
#include "ai/enemy.h"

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

// ── Game state ─────────────────────────────────────────────────────────────
enum class GameState { PLAYING, WIN, LOSE };

// ── Input ──────────────────────────────────────────────────────────────────
struct Input { float pitch, yaw, roll, throttle; bool fire; bool restart; };
static Input read_input() {
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    return {
        (k[SDL_SCANCODE_W]      ? 1.f  : 0.f) + (k[SDL_SCANCODE_S]    ? -1.f : 0.f),
        (k[SDL_SCANCODE_A]      ? 1.f  : 0.f) + (k[SDL_SCANCODE_D]    ? -1.f : 0.f),
        (k[SDL_SCANCODE_Q]      ? -1.f : 0.f) + (k[SDL_SCANCODE_E]    ?  1.f : 0.f),
        (k[SDL_SCANCODE_LSHIFT] ? 1.f  : 0.f) + (k[SDL_SCANCODE_LCTRL]? -1.f : 0.f),
        k[SDL_SCANCODE_SPACE] != 0,
        k[SDL_SCANCODE_R]     != 0
    };
}

// ── Asteroids ──────────────────────────────────────────────────────────────
struct Rock {
    glm::vec3 axis;
    float orbit_r, orbit_spd, orbit_phase, orbit_tilt, spin_spd, scale;
};
static const int NUM_ROCKS = 500;

int main() {
    auto window = engine::Window::create("Rogue Flight", 1280, 720);
    engine::Renderer renderer;
    renderer.init();

    auto shader      = engine::Shader::from_source(VERT,          FRAG);
    auto inst_shader = engine::Shader::from_source(INST_VERT,     FRAG);
    auto emit_shader = engine::Shader::from_source(EMISSIVE_VERT, EMISSIVE_FRAG);

    auto ship_mesh = engine::load_obj("assets/models/ship.obj");
    auto rock_mesh = engine::load_obj("assets/models/rock.obj");
    auto cube_mesh = engine::load_obj("assets/models/rock.obj"); // projectile + sun marker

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

    // ── Overlay quad (for win/lose screen) ────────────────────────────────
    auto quad = engine::Mesh::fullscreen_quad();

    // ── Mutable game state (all declared before reset lambda) ──────────────
    flight::Ship           player;
    float                  player_health = 100.f;
    float                  fire_timer    = 0.f;
    ai::Enemy              enemy;
    combat::ProjectilePool projectiles;
    glm::vec3              cam_pos    = {0.f, 2.f, -8.f};
    glm::vec3              cam_target = {0.f, 0.f,  0.f};
    GameState              state      = GameState::PLAYING;

    enemy.ship.position = {0.f, 5.f, 60.f};

    auto reset = [&]() {
        player              = flight::Ship{};
        player_health       = 100.f;
        fire_timer          = 0.f;
        enemy               = ai::Enemy{};
        enemy.ship.position = {0.f, 5.f, 60.f};
        for (auto& p : projectiles) p.active = false;
        cam_pos    = {0.f, 2.f, -8.f};
        cam_target = {0.f, 0.f,  0.f};
        state      = GameState::PLAYING;
    };

    const float DT   = 1.f / 60.f;
    Uint32 prev_time = SDL_GetTicks();
    float  accum     = 0.f;

    while (!window.should_close()) {
        window.poll();

        Uint32 now = SDL_GetTicks();
        accum += (now - prev_time) / 1000.f;
        prev_time = now;
        accum = std::min(accum, 0.25f);

        float t = now / 1000.f;
        auto in = read_input();

        // Restart
        if (in.restart && state != GameState::PLAYING)
            reset();

        if (state == GameState::PLAYING) {
            while (accum >= DT) {
                // Player
                player.update(DT, in.pitch, in.yaw, in.roll, in.throttle);

                // Player fire
                fire_timer -= DT;
                if (in.fire && fire_timer <= 0.f) {
                    projectiles.fire(
                        player.position + player.forward() * 2.5f,
                        player.forward() * 120.f + player.velocity,
                        2.5f, 25.f, true
                    );
                    fire_timer = 0.15f;
                }

                // Enemy AI
                glm::vec3 proj_pos, proj_vel;
                if (!enemy.dead) {
                    bool fired = enemy.update(DT, player.position, proj_pos, proj_vel);
                    if (fired)
                        projectiles.fire(proj_pos, proj_vel, 2.5f, 20.f, false);
                }

                // Projectiles
                projectiles.update(DT);

                // Hit detection
                constexpr float SHIP_RADIUS = 2.5f;
                for (auto& p : projectiles) {
                    if (!p.active) continue;
                    if (p.from_player && !enemy.dead) {
                        if (glm::length(p.position - enemy.ship.position) < SHIP_RADIUS) {
                            enemy.take_damage(p.damage);
                            p.active = false;
                        }
                    } else if (!p.from_player) {
                        if (glm::length(p.position - player.position) < SHIP_RADIUS) {
                            player_health -= p.damage;
                            p.active = false;
                        }
                    }
                }

                // State transitions
                if (enemy.dead)           state = GameState::WIN;
                if (player_health <= 0.f) state = GameState::LOSE;

                accum -= DT;
            }
        } else {
            accum = 0.f; // drain accumulator while paused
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

        // ── Render ─────────────────────────────────────────────────────────
        glViewport(0, 0, window.width(), window.height());
        renderer.clear({0.0f, 0.0f, 0.015f, 1.0f});

        // Asteroids
        inst_shader.use();
        inst_shader.set("u_view_pos", cam_pos);
        rock_mat.apply(inst_shader);
        set_lights(inst_shader);
        renderer.draw_instanced(rock_mesh, inst_shader, NUM_ROCKS,
                                camera.view(), camera.projection());

        // Player ship
        if (player_health > 0.f) {
            shader.use();
            shader.set("u_view_pos", cam_pos);
            hull.apply(shader);
            set_lights(shader);
            renderer.draw(ship_mesh, shader, player.model_matrix(),
                          camera.view(), camera.projection());
        }

        // Enemy ship
        if (!enemy.dead) {
            shader.use();
            shader.set("u_view_pos", cam_pos);
            enemy_hull.apply(shader);
            set_lights(shader);
            renderer.draw(ship_mesh, shader, enemy.ship.model_matrix(),
                          camera.view(), camera.projection());
        }

        // Projectiles — small bright cubes
        for (auto& p : projectiles) {
            if (!p.active) continue;
            glm::mat4 m = glm::translate(glm::mat4(1.f), p.position);
            m = glm::scale(m, glm::vec3(0.12f));
            glm::vec3 col = p.from_player ? glm::vec3(0.4f, 0.9f, 1.0f)  // cyan
                                           : glm::vec3(1.0f, 0.35f, 0.1f); // orange
            emit_shader.use();
            emit_shader.set("u_colour", col);
            emit_shader.set("u_alpha",  1.f);
            renderer.draw(cube_mesh, emit_shader, m, camera.view(), camera.projection());
        }

        // Sun marker
        glm::mat4 sun_model = glm::translate(glm::mat4(1.f), sun_pos);
        sun_model = glm::scale(sun_model, glm::vec3(8.f));
        emit_shader.use();
        emit_shader.set("u_colour", sun_color * 1.8f);
        emit_shader.set("u_alpha",  1.f);
        renderer.draw(cube_mesh, emit_shader, sun_model,
                      camera.view(), camera.projection());

        // ── Win / lose overlay ─────────────────────────────────────────────
        if (state != GameState::PLAYING) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDisable(GL_DEPTH_TEST);

            glm::vec3 overlay_col = (state == GameState::WIN)
                                    ? glm::vec3(0.1f, 0.6f, 0.1f)   // green
                                    : glm::vec3(0.6f, 0.05f, 0.05f); // red
            emit_shader.use();
            emit_shader.set("u_colour", overlay_col);
            emit_shader.set("u_alpha",  0.55f);
            // fullscreen quad doesn't use MVP — pass identities
            glm::mat4 I(1.f);
            renderer.draw(quad, emit_shader, I, I, I);

            glEnable(GL_DEPTH_TEST);
            glDisable(GL_BLEND);
        }

        window.swap();
    }
    return 0;
}
