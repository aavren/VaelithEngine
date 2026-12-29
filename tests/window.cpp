#include "engine/platform/Window.hpp"
#include <GLFW/glfw3.h>
#include <glad/gl.h>
#include <iostream>
#include <stb_image.h>
#include <stdexcept>
using namespace vaelith;
int main() try {
    for (int pass = 0; pass < 2; ++pass) {
        Window window("Vaelith • context test", 320, 200, true, false);
        window.poll();
        auto size = window.size();
        if (size.x < 1 || size.y < 1)
            throw std::runtime_error("Window framebuffer is empty");
        glViewport(0, 0, size.x, size.y);
        glClearColor(0.125f, 0.5f, 0.875f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        unsigned char pixel[4]{};
        glReadPixels(size.x / 2, size.y / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        if (glGetError() != GL_NO_ERROR || std::abs(int(pixel[0]) - 32) > 1 ||
            std::abs(int(pixel[1]) - 128) > 1 || std::abs(int(pixel[2]) - 223) > 1)
            throw std::runtime_error("Unexpected GPU readback");
        std::cout << "Pass " << pass + 1 << " framebuffer " << size.x << " x " << size.y << ", center RGB "
                  << int(pixel[0]) << ' ' << int(pixel[1]) << ' ' << int(pixel[2]) << '\n';
        window.swap();
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
