#include <engine/window.h>
#include <engine/shader.h>
#include <engine/camera.h>
#include <engine/obj_loader.h>
#include <engine/renderer.h>
#include <engine/light.h>
#include <engine/material.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <SDL2/SDL.h>

#include "flight/ship.h"

// ── Blinn-Phong shader ─────────────────────────────────────────────────────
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
void main() {
    vec3 N = normalize(v_world_normal);
    vec3 V = normalize(u_view_pos - v_world_pos);
    vec3 L = normalize(-u_dir_light_dir);
    vec3 H = normalize(L + V);
    vec3 c = u_mat_ambient * u_dir_light_colour * u_dir_light_intensity;
    c += (max(dot(N,L),0.0) * u_mat_diffuse
        + pow(max(dot(N,H),0.0), u_mat_shininess) * u_mat_specular)
        * u_dir_light_colour * u_dir_light_intensity;
    out_colour = vec4(c, 1.0);
}
)glsl";

// ── Input snapshot ─────────────────────────────────────────────────────────
struct Input {
    float pitch    = 0.f; // W/S  — nose down / up
    float yaw      = 0.f; // A/D  — nose left / right
    float roll     = 0.f; // Q/E  — roll left / right
    float throttle = 0.f; // Up/Down arrows or Shift/Ctrl
};

static Input read_input() {
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    Input in;
    in.pitch    = (k[SDL_SCANCODE_S] ? -1.f : 0.f) + (k[SDL_SCANCODE_W] ? 1.f : 0.f);
    in.yaw      = (k[SDL_SCANCODE_A] ? -1.f : 0.f) + (k[SDL_SCANCODE_D] ? 1.f : 0.f);
    in.roll     = (k[SDL_SCANCODE_Q] ? -1.f : 0.f) + (k[SDL_SCANCODE_E] ? 1.f : 0.f);
    in.throttle = (k[SDL_SCANCODE_LSHIFT] ? 1.f : 0.f)
                + (k[SDL_SCANCODE_LCTRL]  ? -1.f : 0.f);
    return in;
}

int main() {
    auto window = engine::Window::create("Rogue Flight", 1280, 720);
    engine::Renderer renderer;
    renderer.init();

    auto shader   = engine::Shader::from_source(VERT, FRAG);
    auto ship_mesh = engine::load_obj("assets/models/ship.obj");

    // ── Lights & material ─────────────────────────────────────────────────
    engine::DirectionalLight sun;
    sun.direction = {0.6f, -0.8f, -0.4f};
    sun.colour    = {1.0f, 0.95f, 0.85f};
    sun.intensity = 1.0f;

    engine::Material hull;
    hull.ambient   = {0.04f, 0.05f, 0.06f};
    hull.diffuse   = {0.35f, 0.45f, 0.55f};  // blue-grey metal
    hull.specular  = {0.7f,  0.8f,  0.9f};
    hull.shininess = 64.f;

    // ── Ship state ────────────────────────────────────────────────────────
    flight::Ship ship;

    // ── Chase camera state ────────────────────────────────────────────────
    // Camera trails behind ship with lag for a natural follow feel
    glm::vec3 cam_pos    = {0.f, 2.f, -8.f};
    glm::vec3 cam_target = {0.f, 0.f,  0.f};

    // Fixed timestep
    const float DT   = 1.f / 60.f;
    Uint32 prev_time = SDL_GetTicks();
    float  accum     = 0.f;

    while (!window.should_close()) {
        window.poll();

        // ── Fixed-step physics ────────────────────────────────────────────
        Uint32 now = SDL_GetTicks();
        accum += (now - prev_time) / 1000.f;
        prev_time = now;
        accum = std::min(accum, 0.25f); // spiral-of-death guard

        Input in = read_input();
        while (accum >= DT) {
            ship.update(DT, in.pitch, in.yaw, in.roll, in.throttle);
            accum -= DT;
        }

        // ── Chase camera ──────────────────────────────────────────────────
        // Desired position: behind and above the ship in local space
        glm::vec3 desired_pos    = ship.position
                                 - ship.forward() * 6.0f
                                 + ship.up()      * 1.5f;
        glm::vec3 desired_target = ship.position  + ship.forward() * 4.0f;

        // Smooth lag — faster lag on position than target for natural feel
        float pos_lag    = 1.f - std::pow(0.04f, DT);
        float target_lag = 1.f - std::pow(0.12f, DT);
        cam_pos    = glm::mix(cam_pos,    desired_pos,    pos_lag);
        cam_target = glm::mix(cam_target, desired_target, target_lag);

        auto camera = engine::Camera::perspective(70.f, window.aspect(), 0.05f, 2000.f);
        camera.look_at(cam_pos, cam_target, ship.up());

        // ── Render ────────────────────────────────────────────────────────
        glViewport(0, 0, window.width(), window.height());
        renderer.clear({0.0f, 0.0f, 0.02f, 1.0f});

        shader.use();
        shader.set("u_view_pos", cam_pos);
        hull.apply(shader);
        sun.apply(shader);
        renderer.draw(ship_mesh, shader, ship.model_matrix(),
                      camera.view(), camera.projection());

        window.swap();
    }
    return 0;
}
