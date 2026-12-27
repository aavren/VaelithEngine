#include "engine/game/Simulation.hpp"
#include "engine/platform/Window.hpp"
#include "engine/scene/Files.hpp"
#include "engine/ui/Canvas.hpp"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <chrono>
#include <glad/gl.h>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace {
using namespace vae;
using Clock = std::chrono::steady_clock;

struct Measurements {
    int frames = 0, gpuSamples = 0;
    double cpu = 0, gpu = 0, physics = 0, scripts = 0;
    long long draws = 0, triangles = 0;
    Clock::time_point start = Clock::now();
    void add(double cpuTime, const RenderStats& render, const SimStats& sim) {
        ++frames;
        cpu += cpuTime;
        if (render.gpuMs > 0) {
            gpu += render.gpuMs;
            ++gpuSamples;
        }
        physics += sim.physicsMs;
        scripts += sim.scriptMs;
        draws += render.draws;
        triangles += render.triangles;
    }
    void report(glm::ivec2 size) const {
        if (!frames)
            return;
        double seconds = std::chrono::duration<double>(Clock::now() - start).count();
        std::cout << std::fixed << std::setprecision(3) << "Runtime " << size.x << "x" << size.y << " | "
                  << frames << " measured frames | " << frames / seconds << " FPS | "
                  << 1000 * seconds / frames << " ms/frame | CPU " << cpu / frames << " ms | physics "
                  << physics / frames << " ms | Lua " << scripts / frames << " ms";
        if (gpuSamples)
            std::cout << " | GPU scene " << gpu / gpuSamples << " ms";
        std::cout << " | scene draws " << double(draws) / frames << " | triangles "
                  << double(triangles) / frames << '\n';
    }
};

int run(Options options) {
    auto project = Project::open(options.project);
    auto scene = loadScene(project.start());
    Window window(project.name, options.width ? options.width : project.width,
                  options.height ? options.height : project.height, options.hidden,
                  project.vsync && !options.noVsync);
    Renderer renderer;
    renderer.setAssets(project.root());
    RenderTarget target;
    Canvas canvas;
    Simulation game;
    game.start(scene, project.root());
    bool paused = false;
    auto pause = [&](bool state) {
        paused = state;
        game.pause(state);
    };
    auto changeScene = [&](const std::string& path) {
        try {
            auto file = assetPath(project.root(), path);
            if (file.empty() || file.extension() != ".scene")
                throw std::runtime_error("Expected a relative .scene path");
            auto next = loadScene(file);
            game.stop();
            scene = std::move(next);
            game.start(scene, project.root());
            paused = false;
        } catch (const std::exception& e) {
            error("Cannot load " + path + ": " + e.what());
        }
    };
    if (options.smoke)
        options.frames = std::max(24, options.frames);
    int frame = 0;
    Measurements metrics;
    while (window.running()) {
        float dt = window.poll();
        auto size = window.size();
        if (size.x < 1 || size.y < 1) {
            glfwWaitEventsTimeout(0.1);
            continue;
        }
        // Exclude initialization and lazy uploads from longer, fixed-length timing runs.
        if (options.frames >= 120 && frame == 30) {
            glFinish();
            metrics = {};
        }
        auto begin = Clock::now();
        auto input = window.input();
        if (input.pressed[GLFW_KEY_ESCAPE])
            pause(!paused);
        if (input.pressed[GLFW_KEY_F5])
            changeScene(project.defaultScene);
        if (options.smoke) {
            if (frame == 6)
                pause(true);
            if (frame == 9)
                pause(false);
            if (frame == 12)
                glfwSetWindowSize(window.handle(), 800, 480);
            dt = 1.f / 60;
        }
        window.captureMouse(!options.hidden && game.wantsMouseCapture());
        game.update(frame == 0 ? 1.f / 60 : dt, input);
        auto request = game.takeSceneRequest();
        if (!request.empty())
            changeScene(request);
        target.resize(size.x, size.y);
        auto view = gameView(scene, float(target.width()) / target.height());
        RenderOptions settings;
        settings.particles = game.particles();
        auto stats = renderer.render(target, scene, view, settings);
        auto action = canvas.draw(target, renderer, scene, input, paused);
        if (action == "pause")
            pause(true);
        else if (action == "resume")
            pause(false);
        else if (action == "restart")
            changeScene(project.defaultScene);
        else if (action == "quit")
            glfwSetWindowShouldClose(window.handle(), true);
        else if (!action.empty())
            game.event(action);
        target.present(size.x, size.y);
        metrics.add(std::chrono::duration<double, std::milli>(Clock::now() - begin).count(), stats,
                    game.stats());
        bool finalFrame = (options.frames > 0 && frame + 1 >= options.frames) || !window.running();
        if (finalFrame && !options.screenshot.empty())
            window.screenshot(options.screenshot);
        if (options.smoke && glGetError() != GL_NO_ERROR)
            throw std::runtime_error("OpenGL error during runtime smoke test");
        window.swap();
        ++frame;
        if (finalFrame)
            break;
    }
    glFinish();
    metrics.report(window.size());
    game.stop();
    return 0;
}
} // namespace
int main(int argc, char** argv) try {
    return run(vae::parseOptions(argc, argv));
} catch (const std::exception& e) {
    std::cerr << "Vaelith Runtime: " << e.what() << '\n';
    return 1;
}
