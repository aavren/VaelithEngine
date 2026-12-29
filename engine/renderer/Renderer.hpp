#pragma once
#include "engine/core/Core.hpp"
#include "engine/scene/Scene.hpp"
#include <memory>
#include <span>
#include <utility>
namespace vaelith {
struct RenderOptions {
    bool grid = false, wireframe = false, bounds = false, colliders = false;
    Id selected = 0;
    std::span<const Particle> particles{};
    bool markers = false;
};
struct RenderStats {
    int draws = 0, assets = 0, culled = 0;
    std::uint64_t triangles = 0;
    double gpuMs = 0;
};
class RenderTarget {
  public:
    RenderTarget();
    ~RenderTarget();
    void resize(int width, int height);
    unsigned texture() const;
    int width() const;
    int height() const;
    Id pick(int x, int y) const;               // top-left origin
    void present(int width, int height) const; // to default framebuffer
    void bindOverlay() const;                  // for separate game UI pass on final color
  private:
    friend class Renderer;
    struct Impl;
    std::unique_ptr<Impl> impl;
};
class Renderer {
  public:
    Renderer(); // shader directory resourceRoot()/shaders
    ~Renderer();
    void setAssets(const fs::path& root);
    void reload();
    unsigned texture(const std::string& relative); // image preview and HUD
    // Cached local rest bounds and animation metadata for tooling.
    std::pair<glm::vec3,glm::vec3> modelBounds(const std::string& relative);
    std::vector<std::pair<std::string,float>> animationClips(const std::string& relative);
    RenderStats render(RenderTarget&, const Scene&, const View&, const RenderOptions& options = {});

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace vaelith
