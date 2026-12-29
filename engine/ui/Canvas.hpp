#pragma once
#include "engine/renderer/Renderer.hpp"
namespace vaelith {
class Canvas {
  public:
    Canvas();
    ~Canvas();
    // Draws to target and returns a clicked action. Mouse in top-left viewport pixels.
    std::string draw(RenderTarget&, Renderer&, const Scene&, const Input&, bool paused);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace vaelith
