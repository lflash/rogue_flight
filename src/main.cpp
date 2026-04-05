#include <engine/window.h>
#include <engine/renderer.h>

int main() {
    auto window = engine::Window::create("Rogue Flight", 1280, 720);
    engine::Renderer renderer;
    renderer.init();

    while (!window.should_close()) {
        window.poll();
        renderer.clear({0.02f, 0.02f, 0.05f, 1.0f});
        window.swap();
    }
    return 0;
}
