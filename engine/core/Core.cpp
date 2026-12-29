#include "engine/core/Core.hpp"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <iostream>
#include <mutex>
#include <random>
#include <stdexcept>

namespace vaelith {
namespace {
std::mutex logMutex;
std::deque<Message> history;
} // namespace
void log(Level level, const std::string& message) {
    std::lock_guard lock(logMutex);
    if (history.size() >= 1024)
        history.pop_front();
    history.push_back({level, message.substr(0, 8192)});
    const char* prefix = level == Level::Info ? "info" : level == Level::Warning ? "warning" : "error";
    std::cerr << '[' << prefix << "] " << history.back().text << '\n';
}
std::vector<Message> messages() {
    std::lock_guard lock(logMutex);
    return {history.begin(), history.end()};
}
void clearLog() {
    std::lock_guard lock(logMutex);
    history.clear();
}
fs::path assetPath(const fs::path& root, const fs::path& relative) {
    if (root.empty() || relative.empty() || relative.has_root_path() ||
        relative.string().find('\0') != std::string::npos)
        return {};
    // Resolve existing symbolic links before comparing whole path components.
    std::error_code ec;
    auto absolute = fs::absolute(root, ec);
    if (ec)
        return {};
    auto base = fs::weakly_canonical(absolute, ec);
    if (ec)
        return {};
    auto file = fs::weakly_canonical(base / relative, ec);
    if (ec)
        return {};
    auto suffix = file.lexically_relative(base);
    if (suffix.empty() || *suffix.begin() == "..")
        return {};
    return file;
}
fs::path resourceRoot() {
    // A packaged editor keeps shaders beside the install root, not on the build machine.
#if defined(__linux__)
    std::error_code ec;
    auto exe = fs::read_symlink("/proc/self/exe", ec);
    if (!ec) {
        auto hasShaders = [](const fs::path& dir) {
            std::error_code ignored;
            return fs::is_directory(dir / "shaders", ignored);
        };
        auto bin = exe.parent_path();
        if (hasShaders(bin))
            return bin;
        if (hasShaders(bin.parent_path()))
            return bin.parent_path();
        auto shared = bin.parent_path() / "share" / "vaelith";
        if (hasShaders(shared))
            return shared;
    }
#endif
    return VAELITH_ROOT;
}
fs::path preferencesDir() {
    if (auto dir = std::getenv("XDG_CONFIG_HOME"); dir && *dir)
        return fs::path(dir) / "vaelith";
    if (auto home = std::getenv("HOME"); home && *home)
        return fs::path(home) / ".config" / "vaelith";
    return fs::current_path() / ".local";
}
std::string readText(const fs::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in)
        throw std::runtime_error("Cannot open " + path.string());
    auto size = in.tellg();
    if (size < 0 || size > 64 * 1024 * 1024)
        throw std::runtime_error("Invalid file or larger than 64 MiB: " + path.string());
    std::string text(static_cast<size_t>(size), '\0');
    in.seekg(0);
    if (!in.read(text.data(), size))
        throw std::runtime_error("Cannot read " + path.string());
    return text;
}
void writeText(const fs::path& path, const std::string& text) {
    if (path.filename().empty())
        throw std::runtime_error("Choose a filename before saving");
    if (path.has_parent_path())
        fs::create_directories(path.parent_path());
    if (fs::is_symlink(path))
        throw std::runtime_error("Refusing to replace symbolic link: " + path.string());
    auto temp = path;
    temp += "." + std::to_string(std::random_device{}()) + ".tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::noreplace);
    if (!out)
        throw std::runtime_error("Cannot create temporary file beside " + path.string());
    try {
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.close();
        if (!out)
            throw std::runtime_error("Cannot finish writing " + path.string() + " (check free space)");
        fs::rename(temp, path);
    } catch (...) {
        std::error_code ignored;
        fs::remove(temp, ignored);
        throw;
    }
}
int keyCodeFromName(std::string_view name) {
    if (name.size() == 1) {
        auto key = static_cast<unsigned char>(name[0]);
        if (key >= 'a' && key <= 'z')
            key = static_cast<unsigned char>(key - 'a' + 'A');
        if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9'))
            return key;
    }
    std::string lower;
    lower.reserve(name.size());
    for (char c : name)
        if (c != ' ' && c != '_' && c != '-')
            lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    constexpr std::pair<std::string_view, int> keys[] = {
        {"space", GLFW_KEY_SPACE},           {"left", GLFW_KEY_LEFT},
        {"right", GLFW_KEY_RIGHT},           {"up", GLFW_KEY_UP},
        {"down", GLFW_KEY_DOWN},             {"shift", GLFW_KEY_LEFT_SHIFT},
        {"leftshift", GLFW_KEY_LEFT_SHIFT},  {"rightshift", GLFW_KEY_RIGHT_SHIFT},
        {"ctrl", GLFW_KEY_LEFT_CONTROL},     {"leftctrl", GLFW_KEY_LEFT_CONTROL},
        {"rightctrl", GLFW_KEY_RIGHT_CONTROL},{"alt", GLFW_KEY_LEFT_ALT},
        {"tab", GLFW_KEY_TAB},               {"enter", GLFW_KEY_ENTER},
        {"escape", GLFW_KEY_ESCAPE},         {"backspace", GLFW_KEY_BACKSPACE},
        {"delete", GLFW_KEY_DELETE},         {"home", GLFW_KEY_HOME},
        {"end", GLFW_KEY_END},               {"pageup", GLFW_KEY_PAGE_UP},
        {"pagedown", GLFW_KEY_PAGE_DOWN},    {"insert", GLFW_KEY_INSERT}};
    for (auto [key, code] : keys)
        if (lower == key)
            return code;
    if (lower.size() >= 2 && lower[0] == 'f') {
        int number = 0;
        for (std::size_t i = 1; i < lower.size(); ++i) {
            if (lower[i] < '0' || lower[i] > '9')
                return -1;
            number = number * 10 + (lower[i] - '0');
        }
        if (number >= 1 && number <= 12)
            return GLFW_KEY_F1 + number - 1;
    }
    return -1;
}
std::map<std::string, std::vector<std::string>> defaultInputActions() {
    return {
        {"move_forward", {"W", "Up"}},
        {"move_back", {"S", "Down"}},
        {"move_left", {"A", "Left"}},
        {"move_right", {"D", "Right"}},
        {"jump", {"Space"}},
        {"run", {"LeftShift"}},
        {"interact", {"E"}},
        {"view", {"V"}},
    };
}
} // namespace vaelith
