#include "engine/platform/Window.hpp"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <charconv>
#include <glad/gl.h>
#include <iostream>
#include <stb_image.h>
#include <stb_image_write.h>
#include <stdexcept>
#include <utility>

namespace vaelith {
namespace {
[[maybe_unused]] void GLAD_API_PTR debugMessage(GLenum, GLenum type, GLuint, GLenum severity, GLsizei, const GLchar* msg,
                               const void*) {
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION || type == GL_DEBUG_TYPE_PERFORMANCE)
        return;
    log(type == GL_DEBUG_TYPE_ERROR ? Level::Error : Level::Warning, std::string("OpenGL: ") + msg);
}
int number(std::string_view text, int maximum) {
    int value = 0;
    auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc{} || end != text.data() + text.size() || value < 1 || value > maximum)
        throw std::runtime_error("Expected a positive integer up to " + std::to_string(maximum));
    return value;
}
} // namespace
Options parseOptions(int argc, char** argv) {
    Options opts;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto next = [&]() -> std::string {
            if (++i >= argc)
                throw std::runtime_error("Missing value after " + arg);
            return argv[i];
        };
        if (arg == "--frames")
            opts.frames = number(next(), 10000000);
        else if (arg == "--width")
            opts.width = number(next(), 8192);
        else if (arg == "--height")
            opts.height = number(next(), 8192);
        else if (arg == "--screenshot")
            opts.screenshot = next();
        else if (arg == "--code")
            opts.codeFile = next();
        else if (arg == "--build-scripts")
            opts.scriptPackage = next();
        else if (arg == "--hidden")
            opts.hidden = true;
        else if (arg == "--play")
            opts.play = true;
        else if (arg == "--smoke")
            opts.smoke = true;
        else if (arg == "--no-vsync")
            opts.noVsync = true;
        else if (arg == "--console")
            opts.console = true;
        else if (arg == "--profiler")
            opts.profiler = true;
        else if (arg == "--physics-debug")
            opts.physicsDebug = true;
        else if (arg == "--server") {
            opts.server = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                opts.port = number(next(), 65535);
                opts.portSet = true;
            }
        } else if (arg == "--client")
            opts.client = next();
        else if (arg == "--tick-rate") {
            opts.tickRate = number(next(), 240);
            opts.tickRateSet = true;
        }
        else if (arg == "--project")
            opts.project = next();
        else if (arg == "--help" || arg == "-h") {
            std::cout << argv[0]
                      << " [project.vaelith] [--frames N] [--screenshot file.png] [--width W] [--height H]"
                         " [--play] [--hidden] [--no-vsync] [--smoke] [--console] [--profiler]"
                         " [--physics-debug] [--server [port]] [--client host[:port]] [--tick-rate 1..240]\n";
            std::exit(0);
        } else if (!arg.starts_with('-') && opts.project.empty())
            opts.project = arg;
        else
            throw std::runtime_error("Unknown argument " + arg + ". Try --help.");
    }

    return opts;
}
Window::Window(std::string title, int width, int height, bool hidden, bool vsync) {
    glfwSetErrorCallback([](int, const char* why) { error(std::string("GLFW: ") + why); });
    if (!glfwInit())
        throw std::runtime_error("Cannot initialize GLFW. Run inside a Wayland or X11 session.");
    try {
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_VISIBLE, !hidden);
#ifndef NDEBUG
        glfwWindowHint(GLFW_CONTEXT_DEBUG, GLFW_TRUE);
#endif
        window = glfwCreateWindow(width, height, title.c_str(), nullptr, nullptr);
        if (!window)
            throw std::runtime_error("Cannot create an OpenGL 4.6 Core window. Check GPU support and log.");
        if (glfwGetPlatform() == GLFW_PLATFORM_X11) {
            GLFWimage icon{};
            auto file = resourceRoot() / "docs/vaelith.png";
            icon.pixels = stbi_load(file.c_str(), &icon.width, &icon.height, nullptr, 4);
            if (icon.pixels) {
                glfwSetWindowIcon(window, 1, &icon);
                stbi_image_free(icon.pixels);
            }
        }
        glfwMakeContextCurrent(window);
        if (!gladLoadGL(glfwGetProcAddress) || !GLAD_GL_VERSION_4_6)
            throw std::runtime_error("OpenGL 4.6 function loading failed");
        glfwSwapInterval(vsync ? 1 : 0);
        info(std::string("OpenGL ") + reinterpret_cast<const char*>(glGetString(GL_VERSION)) + " | " +
             reinterpret_cast<const char*>(glGetString(GL_RENDERER)) +
             (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND ? " | Wayland" : " | desktop"));
#ifndef NDEBUG
        glEnable(GL_DEBUG_OUTPUT);
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(debugMessage, nullptr);
#endif
        glfwSetWindowUserPointer(window, this);
        glfwSetDropCallback(window, [](GLFWwindow* handle, int count, const char** paths) {
            auto* self = static_cast<Window*>(glfwGetWindowUserPointer(handle));
            for (int i = 0; i < count; ++i)
                self->drops.emplace_back(paths[i]);
        });
        glfwSetScrollCallback(window, [](GLFWwindow* handle, double, double y) {
            static_cast<Window*>(glfwGetWindowUserPointer(handle))->scroll += float(y);
        });
        glfwSetKeyCallback(window, [](GLFWwindow* handle, int key, int, int action, int) {
            auto& in = static_cast<Window*>(glfwGetWindowUserPointer(handle))->current;
            if (key < 0 || key >= int(in.keys.size()))
                return;
            in.keys[key] = action != GLFW_RELEASE;
            if (action == GLFW_PRESS)
                in.pressed[key] = true;
        });
        glfwSetMouseButtonCallback(window, [](GLFWwindow* handle, int button, int action, int) {
            auto& in = static_cast<Window*>(glfwGetWindowUserPointer(handle))->current;
            if (button < 0 || button >= int(in.buttons.size()))
                return;
            in.buttons[button] = action != GLFW_RELEASE;
            if (action == GLFW_PRESS)
                in.clicked[button] = true;
        });
        glfwSetCharCallback(window, [](GLFWwindow* handle, unsigned int codepoint) {
            auto& in = static_cast<Window*>(glfwGetWindowUserPointer(handle))->current;
            if (codepoint < 32 || codepoint == 127 || in.text.size() >= 1024)
                return;
            // Encode the Unicode code point as UTF-8 bytes for text input.
            if (codepoint < 0x80)
                in.text.push_back(char(codepoint));
            else if (codepoint < 0x800) {
                in.text.push_back(char(0xC0 | (codepoint >> 6)));
                in.text.push_back(char(0x80 | (codepoint & 0x3F)));
            } else if (codepoint < 0x10000) {
                in.text.push_back(char(0xE0 | (codepoint >> 12)));
                in.text.push_back(char(0x80 | ((codepoint >> 6) & 0x3F)));
                in.text.push_back(char(0x80 | (codepoint & 0x3F)));
            } else {
                in.text.push_back(char(0xF0 | (codepoint >> 18)));
                in.text.push_back(char(0x80 | ((codepoint >> 12) & 0x3F)));
                in.text.push_back(char(0x80 | ((codepoint >> 6) & 0x3F)));
                in.text.push_back(char(0x80 | (codepoint & 0x3F)));
            }
        });
        last = glfwGetTime();
    } catch (...) {
        glfwTerminate();
        throw;
    }
}
Window::~Window() {
    if (window)
        glfwDestroyWindow(window);
    glfwTerminate();
}
bool Window::running() const {
    return !glfwWindowShouldClose(window);
}
glm::ivec2 Window::size() const {
    int w, h;
    glfwGetFramebufferSize(window, &w, &h);
    return {w, h};
}
float Window::poll() {
    current.pressed.fill(false);
    current.clicked.fill(false);
    current.text.clear();
    glfwPollEvents();
    double x, y;
    glfwGetCursorPos(window, &x, &y);
    int w, h;
    glfwGetWindowSize(window, &w, &h);
    current.viewport = size();
    glm::vec2 mouse = glm::vec2(x, y) * current.viewport / glm::vec2(std::max(w, 1), std::max(h, 1));
    current.delta = first ? glm::vec2(0) : mouse - current.mouse;
    current.mouse = mouse;
    current.wheel = std::exchange(scroll, 0);
    first = false;
    const auto now = glfwGetTime();
    return float(now - std::exchange(last, now));
}
void Window::swap() {
    glfwSwapBuffers(window);
}
void Window::captureMouse(bool capture) {
    if (captured == capture)
        return;
    glfwSetInputMode(window, GLFW_CURSOR, capture ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    captured = capture;
    first = true;
}
std::vector<fs::path> Window::takeDrops() {
    return std::exchange(drops, {});
}
void Window::screenshot(const fs::path& path) const {
    const auto extent = size();
    const int w = extent.x, h = extent.y;
    if (w <= 0 || h <= 0)
        throw std::runtime_error("Cannot capture an empty window");
    std::vector<unsigned char> pixels(size_t(w) * h * 4);
    GLint old;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &old);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, old);
    // Negative stride turns OpenGL's bottom-up rows into a top-down PNG.
    std::string png;
    auto append = [](void* data, void* bytes, int count) {
        static_cast<std::string*>(data)->append(static_cast<char*>(bytes), count);
    };
    if (!stbi_write_png_to_func(append, &png, w, h, 4, pixels.data() + size_t(h - 1) * w * 4, -w * 4))
        throw std::runtime_error("Could not encode screenshot");
    writeText(path, png);
    info("Saved screenshot to " + path.string());
}
} // namespace vaelith
