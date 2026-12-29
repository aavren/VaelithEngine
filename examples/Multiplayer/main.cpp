#include "engine/networking/Local.hpp"
#include "engine/platform/Window.hpp"
#include "engine/renderer/GlObjects.hpp"
#include "engine/ui/Canvas.hpp"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>

namespace {
using namespace vaelith;
MeshRenderer surface(Shape shape, glm::vec4 color) {
    MeshRenderer mesh;
    mesh.shape = shape;
    mesh.material.color = color;
    return mesh;
}
// Each view reads only its own client's replicated positions.
void drawClient(Renderer& renderer, RenderTarget& target, Canvas& hud, const net::Client& client, int index,
                int left, int width, int height) {
    Scene scene;
    scene.graphics.shadowSize = 1024;
    scene.graphics.fxaa = true;
    scene.graphics.sky = {.016f, .018f, .05f};
    auto& light = scene.create();
    light.light.emplace().intensity = 1.6f;
    light.transform.rotation = {-55, -38, 0};
    for (int y = -4; y <= 4; y++)
        for (int x = -4; x <= 4; x++) {
            auto& cell = scene.create();
            cell.transform.position = {x, -.12f, y};
            cell.transform.scale = {.985f, .21f, .985f};
            cell.mesh = surface(Shape::Cube,
                                (x + y) % 2 ? glm::vec4(.08f, .1f, .2f, 1) : glm::vec4(.12f, .14f, .25f, 1));
        }
    for (auto& [id, pos] : client.positions()) {
        auto& marker = scene.create();
        marker.mesh =
            surface(Shape::Sphere, id % 2 ? glm::vec4(.08f, .78f, .73f, 1) : glm::vec4(.99f, .3f, .04f, 1));
        marker.transform.position = pos + glm::vec3(0, .5f, 0);
        marker.transform.scale = glm::vec3(.85f);
        if (id == client.id()) {
            auto& base = scene.create();
            base.mesh = surface(Shape::Cylinder, {.88f, .76f, 1, 1});
            base.transform.position = pos;
            base.transform.scale = {1.16f, .1f, 1.16f};
        }
    }
    auto& label = scene.create().ui.emplace();
    label.text = "Client " + std::to_string(index) + (index == 1 ? "     WASD" : "     Arrow keys");
    label.fontSize = 32;
    label.offset = {46, 35};
    auto& status = scene.create().ui.emplace();
    status.text = "Local ID " + std::to_string(client.id()) + "      Replicas " +
                  std::to_string(client.positions().size());
    status.anchor = {0, 1};
    status.offset = {46, -70};
    status.fontSize = 25;
    status.color = {.73f, .68f, .9f, 1};
    target.resize(width, height);
    glm::vec3 eye(0, 12, 8);
    Camera camera;
    camera.orthographic = true;
    camera.orthoHeight = std::max(11.f, 10.6f * height / width);
    View view{glm::lookAt(eye, glm::vec3(0), glm::vec3(0, 1, 0)), projection(camera, float(width) / height),
              eye};
    renderer.render(target, scene, view);
    hud.draw(target, renderer, scene, {}, false);
    gl::Framebuffer copy;
    glNamedFramebufferTexture(copy.name, GL_COLOR_ATTACHMENT0, target.texture(), 0);
    glBlitNamedFramebuffer(copy.name, 0, 0, 0, width, height, left, 0, left + width, height,
                           GL_COLOR_BUFFER_BIT, GL_NEAREST);
}
} // namespace
int main(int argc, char** argv) try {
    auto options = vaelith::parseOptions(argc, argv);
    Window window("Vaelith | Two clients", options.width ? options.width : 1280,
                  options.height ? options.height : 720, options.hidden, !options.noVsync);
    net::Server server;
    net::Client a(server.port()), b(server.port());
    info("ENet listening on 127.0.0.1 port " + std::to_string(server.port()));
    Renderer renderer;
    RenderTarget target;
    Canvas canvas;
    if (options.smoke && !options.frames)
        options.frames = 90;
    for (int i = 0; window.running(); ++i) {
        float dt = window.poll();
        auto input = window.input();
        auto& k = input.keys;
        if (k[GLFW_KEY_ESCAPE])
            break;
        glm::vec2 left(k[GLFW_KEY_D] - k[GLFW_KEY_A], k[GLFW_KEY_S] - k[GLFW_KEY_W]);
        glm::vec2 right(k[GLFW_KEY_RIGHT] - k[GLFW_KEY_LEFT], k[GLFW_KEY_DOWN] - k[GLFW_KEY_UP]);
        if (options.smoke) {
            dt = 1.f / 60;
            left = {0, .5f};
            right = {0, -.5f};
        }
        a.update(dt, left);
        b.update(dt, right);
        server.update(dt);
        auto size = window.size();
        if (size.x < 8 || size.y < 4)
            continue;
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glClearColor(.47f, .36f, .59f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        int half = size.x / 2;
        drawClient(renderer, target, canvas, a, 1, 0, half - 1, size.y);
        drawClient(renderer, target, canvas, b, 2, half + 1, size.x - half - 1, size.y);
        bool last = options.frames && i + 1 >= options.frames;
        if (last && !options.screenshot.empty())
            window.screenshot(options.screenshot);
        window.swap();
        if (last)
            break;
    }
    if (options.smoke && (a.positions().size() != 2 || b.positions().size() != 2))
        return 1;
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
