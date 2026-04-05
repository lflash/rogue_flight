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

#include "flight/ship.h"

// ── Blinn-Phong: directional sun + point light ────────────────────────────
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
// sun (point)
uniform vec3  u_point_light_pos;
uniform vec3  u_point_light_colour;
uniform float u_point_light_intensity;
uniform float u_point_light_k0;
uniform float u_point_light_k1;
uniform float u_point_light_k2;
// fill (directional, opposite side)
uniform vec3  u_fill_dir;
uniform vec3  u_fill_colour;
uniform float u_fill_intensity;

vec3 blinn_phong(vec3 N, vec3 V, vec3 L, vec3 col, float intensity) {
    vec3 H = normalize(L + V);
    // Half-Lambert: remap diffuse dot from [-1,1]→[0,1] — softens the terminator
    float diff = dot(N, L) * 0.5 + 0.5;
    float spec = pow(max(dot(N, H), 0.0), u_mat_shininess);
    return (diff * u_mat_diffuse + spec * u_mat_specular) * col * intensity;
}

void main() {
    vec3 N = normalize(v_world_normal);
    vec3 V = normalize(u_view_pos - v_world_pos);

    // Ambient
    vec3 c = u_mat_ambient;

    // Sun (point light)
    vec3  d    = u_point_light_pos - v_world_pos;
    float dist = length(d);
    float att  = 1.0 / (u_point_light_k0
                      + u_point_light_k1 * dist
                      + u_point_light_k2 * dist * dist);
    c += blinn_phong(N, V, d / dist,
                     u_point_light_colour, u_point_light_intensity * att);

    // Fill light (no specular — just softens shadow side)
    float fill_diff = dot(N, normalize(-u_fill_dir)) * 0.5 + 0.5;
    c += fill_diff * u_mat_diffuse * u_fill_colour * u_fill_intensity;

    out_colour = vec4(c, 1.0);
}
)glsl";

// ── Instanced variant (same lighting, per-instance mat4 at loc 3-6) ────────
// Instanced variant shares the same FRAG shader — only the vertex stage differs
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

// ── Unlit emissive (sun marker) ────────────────────────────────────────────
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
uniform vec3 u_colour;
void main() { out_colour = vec4(u_colour, 1.0); }
)glsl";

// ── Input ──────────────────────────────────────────────────────────────────
struct Input { float pitch, yaw, roll, throttle; };
static Input read_input() {
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    return {
        (k[SDL_SCANCODE_W] ? 1.f : 0.f) + (k[SDL_SCANCODE_S] ? -1.f : 0.f),
        (k[SDL_SCANCODE_A] ? -1.f : 0.f) + (k[SDL_SCANCODE_D] ? 1.f : 0.f),
        (k[SDL_SCANCODE_Q] ? -1.f : 0.f) + (k[SDL_SCANCODE_E] ? 1.f : 0.f),
        (k[SDL_SCANCODE_LSHIFT] ? 1.f : 0.f) + (k[SDL_SCANCODE_LCTRL] ? -1.f : 0.f)
    };
}

// ── Asteroid ───────────────────────────────────────────────────────────────
struct Rock {
    glm::vec3 axis;
    float orbit_r, orbit_spd, orbit_phase, orbit_tilt, spin_spd, scale;
};

static const int NUM_ROCKS = 500;

int main() {
    auto window = engine::Window::create("Rogue Flight", 1280, 720);
    engine::Renderer renderer;
    renderer.init();

    // shaders
    auto shader      = engine::Shader::from_source(VERT,          FRAG);
    auto inst_shader = engine::Shader::from_source(INST_VERT,     FRAG);
    auto emit_shader = engine::Shader::from_source(EMISSIVE_VERT, EMISSIVE_FRAG);

    // meshes
    auto ship_mesh = engine::load_obj("assets/models/ship.obj");
    auto rock_mesh = engine::load_obj("assets/models/rock.obj");
    auto sun_mesh  = engine::load_obj("assets/models/rock.obj"); // reuse cube

    // ── Asteroids ─────────────────────────────────────────────────────────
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

    // ── Sun (point light source) ──────────────────────────────────────────
    glm::vec3 sun_pos   = {180.f, 60.f, 120.f};
    glm::vec3 sun_color = {1.0f, 0.92f, 0.7f};

    // Dim cool fill from opposite the sun — simulates interplanetary scatter
    glm::vec3 fill_dir    = -glm::normalize(sun_pos); // points away from sun
    glm::vec3 fill_colour = {0.25f, 0.35f, 0.55f};    // cool blue
    float     fill_intensity = 0.18f;

    engine::PointLight sun_light;
    sun_light.position  = sun_pos;
    sun_light.colour    = sun_color;
    sun_light.intensity = 6000.f;
    sun_light.constant  = 1.f;
    sun_light.linear    = 0.007f;
    sun_light.quadratic = 0.0002f;

    // ── Materials ─────────────────────────────────────────────────────────
    engine::Material hull;
    hull.ambient   = {0.03f, 0.04f, 0.05f};
    hull.diffuse   = {0.35f, 0.45f, 0.55f};
    hull.specular  = {0.7f, 0.8f, 0.9f};
    hull.shininess = 64.f;

    engine::Material rock_mat;
    rock_mat.ambient   = {0.03f, 0.03f, 0.03f};
    rock_mat.diffuse   = {0.40f, 0.36f, 0.30f};
    rock_mat.specular  = {0.05f, 0.05f, 0.05f};
    rock_mat.shininess = 6.f;

    // ── Ship & camera state ────────────────────────────────────────────────
    flight::Ship ship;
    ship.position = {0.f, 0.f, 0.f};

    glm::vec3 cam_pos    = {0.f, 2.f, -8.f};
    glm::vec3 cam_target = {0.f, 0.f,  0.f};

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

        auto [pitch, yaw, roll, throttle] = read_input();
        while (accum >= DT) {
            ship.update(DT, pitch, yaw, roll, throttle);
            accum -= DT;
        }

        // ── Update asteroid transforms ─────────────────────────────────────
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
        glm::vec3 want_pos    = ship.position - ship.forward() * 6.f + ship.up() * 1.5f;
        glm::vec3 want_target = ship.position + ship.forward() * 4.f;
        float pos_lag    = 1.f - std::pow(0.04f, DT);
        float target_lag = 1.f - std::pow(0.12f, DT);
        cam_pos    = glm::mix(cam_pos,    want_pos,    pos_lag);
        cam_target = glm::mix(cam_target, want_target, target_lag);

        auto camera = engine::Camera::perspective(70.f, window.aspect(), 0.05f, 5000.f);
        camera.look_at(cam_pos, cam_target, ship.up());

        glViewport(0, 0, window.width(), window.height());
        renderer.clear({0.0f, 0.0f, 0.015f, 1.0f});

        auto set_lights = [&](engine::Shader& sh) {
            sun_light.apply(sh);
            sh.set("u_fill_dir",       fill_dir);
            sh.set("u_fill_colour",    fill_colour);
            sh.set("u_fill_intensity", fill_intensity);
        };

        // ── Draw asteroids (instanced) ─────────────────────────────────────
        inst_shader.use();
        inst_shader.set("u_view_pos", cam_pos);
        rock_mat.apply(inst_shader);
        set_lights(inst_shader);
        renderer.draw_instanced(rock_mesh, inst_shader, NUM_ROCKS,
                                camera.view(), camera.projection());

        // ── Draw ship ─────────────────────────────────────────────────────
        shader.use();
        shader.set("u_view_pos", cam_pos);
        hull.apply(shader);
        set_lights(shader);
        renderer.draw(ship_mesh, shader, ship.model_matrix(),
                      camera.view(), camera.projection());

        // ── Draw sun marker ────────────────────────────────────────────────
        glm::mat4 sun_model = glm::translate(glm::mat4(1.f), sun_pos);
        sun_model = glm::scale(sun_model, glm::vec3(8.f));
        emit_shader.use();
        emit_shader.set("u_colour", sun_color * 1.8f);
        renderer.draw(sun_mesh, emit_shader, sun_model,
                      camera.view(), camera.projection());

        window.swap();
    }
    return 0;
}
