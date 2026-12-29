#pragma once
#include <array>
#include <filesystem>
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace vaelith {
namespace fs = std::filesystem;
enum class Level { Info, Warning, Error };
struct Message {
    Level level;
    std::string text;
};
void log(Level level, const std::string& message);
inline void info(const std::string& message) {
    log(Level::Info, message);
}
inline void warn(const std::string& message) {
    log(Level::Warning, message);
}
inline void error(const std::string& message) {
    log(Level::Error, message);
}
std::vector<Message> messages();
void clearLog();
fs::path assetPath(const fs::path& root, const fs::path& relative); // empty path if unsafe
fs::path resourceRoot();                                            // contains shaders/
fs::path preferencesDir();
std::string readText(const fs::path& path);
void writeText(const fs::path& path, const std::string& text); // atomic replace, throws on failure
struct Input {
    std::array<bool, 512> keys{}, pressed{};
    std::array<bool, 8> buttons{}, clicked{};
    glm::vec2 mouse{0}, delta{0}, viewport{1};
    float wheel = 0;
    std::string text; // printable characters typed this frame
};
// Resolve a friendly key name such as "W", "space" or "leftshift" to a GLFW key code.
// Returns -1 for unknown names.
int keyCodeFromName(std::string_view name);
// Built-in action bindings used when a project does not override them.
std::map<std::string, std::vector<std::string>> defaultInputActions();
} // namespace vaelith
