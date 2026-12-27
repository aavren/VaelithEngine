#include "engine/core/Core.hpp"
#include <algorithm>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <iostream>
#include <mutex>
#include <random>
#include <stdexcept>

namespace vae {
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
    // An exported player locates resources beside itself, even from a different working directory.
#if defined(__linux__)
    std::error_code ec;
    auto exe = fs::read_symlink("/proc/self/exe", ec);
    if (!ec && fs::is_directory(exe.parent_path() / "shaders"))
        return exe.parent_path();
#endif
    return VAE_ROOT;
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
} // namespace vae
