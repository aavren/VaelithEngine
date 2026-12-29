#pragma once
#include "engine/core/Core.hpp"
#include "engine/scene/Scene.hpp"
#include <algorithm>
#include <ranges>
namespace vaelith {
struct ProjectGraphics {
    int shadowSize = 1024, shadowCascades = 3;
    float shadowDistance = 70;
    float bloom = 0.12f, exposure = 1, gamma = 2.2f, vignette = 0.15f;
    glm::vec3 ambient{0.16f};
    float ssaoRadius = 1.0f, ssaoStrength = 0.6f;
    float fogDensity = 0, fogStart = 40;
    glm::vec3 fogColor{0.55f, 0.65f, 0.78f};
    float objectCullDistance = 0;
    bool fxaa = false, toneMapping = true, ssao = false;
};
struct ProjectAudio {
    float master = 1, music = 0.7f, effects = 0.8f;
};
struct ProjectPhysics {
    glm::vec3 gravity{0, -9.81f, 0};
    int tickRate = 60;
};
struct ProjectNetwork {
    int port = 27200, tickRate = 30;
};
// File operations throw std::runtime_error with details. Only replace live state after success.
struct Project {
    fs::path file; // absolute .vaelith file
    std::string name = "New Project", assets = "assets", defaultScene = "main.scene";
    int width = 1280, height = 720;
    bool vsync = true;
    ProjectGraphics graphics;
    ProjectAudio audio;
    ProjectPhysics physics;
    ProjectNetwork network;
    std::map<std::string, std::vector<std::string>> inputActions = defaultInputActions();
    fs::path root() const { return file.parent_path() / assets; }
    fs::path start() const { return root() / defaultScene; }
    void save() const;
    static Project open(const fs::path& file);
    static Project create(const fs::path& directory, const std::string& name);
};
Scene starterScene();
void saveScene(const Scene&, const fs::path&);
Scene loadScene(const fs::path&);
void carryPersistent(Scene& from, Scene& to);
std::string serialize(const Scene&);
Scene deserialize(const std::string&);
void saveMaterial(const Material&, const fs::path&);
Material loadMaterial(const fs::path&);
struct PrefabOverrides {
    std::optional<std::string> name;
    std::optional<Transform> transform;
};
void savePrefab(const Scene&, Id, const fs::path&);
Id instantiate(Scene&, const fs::path&, const PrefabOverrides& = {}, const fs::path& assetsRoot = {});
bool updatePrefabInstance(Scene&, Id root, const fs::path&);
// Source and useful project files. Skips build output, caches, symlinks and generated databases.
std::vector<fs::path> listCodeFiles(const fs::path& assets);
inline bool isCppSource(const fs::path& path) {
    auto ext = path.extension();
    return ext == ".cpp" || ext == ".cc" || ext == ".cxx" || ext == ".c" || ext == ".h" || ext == ".hpp" ||
           ext == ".hh" || ext == ".hxx" || ext == ".inl";
}
inline bool excludedCodeDirectory(std::string_view name) {
    return name.empty() || name.starts_with('.') || name == "build" || name == "build-release" ||
           name == "build-sanitize" || name == "CMakeFiles" || name == "__pycache__" || name == "node_modules";
}
inline bool isProjectCodeFile(const fs::path& path) {
    auto name = path.filename().string();
    if (name.empty() || name.starts_with('.') || name == "compile_commands.json")
        return false;
    auto ext = path.extension().string();
    constexpr std::string_view extensions[] = {".cpp", ".cc",  ".cxx", ".c",   ".h",   ".hpp", ".hh",
                                                ".hxx", ".inl", ".lua", ".glsl", ".vert", ".frag", ".comp",
                                                ".json", ".md", ".txt", ".cmake", ".vaelith"};
    if (std::ranges::find(extensions, std::string_view(ext)) != std::end(extensions))
        return true;
    return name == "CMakeLists.txt";
}
} // namespace vaelith
