#pragma once
#include "engine/core/Core.hpp"
#include "engine/scene/Scene.hpp"
namespace vae {
// File operations throw std::runtime_error with details. Only replace live state after success.
struct Project {
    fs::path file; // absolute .vaelith file
    std::string name = "New Project", assets = "assets", defaultScene = "main.scene";
    int width = 1280, height = 720;
    bool vsync = true;
    fs::path root() const { return file.parent_path() / assets; }
    fs::path start() const { return root() / defaultScene; }
    void save() const;
    static Project open(const fs::path& file);
    static Project create(const fs::path& directory, const std::string& name);
};
Scene starterScene();
void saveScene(const Scene&, const fs::path&);
Scene loadScene(const fs::path&);
std::string serialize(const Scene&);
Scene deserialize(const std::string&);
void saveMaterial(const Material&, const fs::path&);
Material loadMaterial(const fs::path&);
void savePrefab(const Scene&, Id, const fs::path&);
Id instantiate(Scene&, const fs::path&);
} // namespace vae
