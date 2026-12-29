#pragma once
#include "engine/core/Core.hpp"
struct GLFWwindow;
namespace vaelith {
struct Options {
    fs::path project, screenshot, scriptPackage, codeFile;
    std::string client;
    int frames = 0, width = 0, height = 0, port = 27200, tickRate = 30;
    bool hidden = false, play = false, smoke = false, noVsync = false, console = false, profiler = false,
         server = false, physicsDebug = false, portSet = false, tickRateSet = false;
};
Options parseOptions(int argc, char** argv);
class Window {
  public:
    Window(std::string title, int width, int height, bool hidden = false, bool vsync = true);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    GLFWwindow* handle() const { return window; }
    bool running() const;
    float poll(); // returns elapsed seconds
    Input input() const { return current; }
    glm::ivec2 size() const; // framebuffer
    void swap();
    void captureMouse(bool capture);
    void screenshot(const fs::path& path) const; // PNG before swap
    std::vector<fs::path> takeDrops();

  private:
    GLFWwindow* window = nullptr;
    Input current;
    bool captured = false, first = true;
    double last = 0;
    std::vector<fs::path> drops;
    float scroll = 0;
};
} // namespace vaelith
