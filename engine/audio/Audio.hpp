#pragma once
#include "engine/core/Core.hpp"
#include "engine/scene/Scene.hpp"
#include <memory>

namespace vaelith {

class Audio {
  public:
    Audio(Scene& scene, const fs::path& assets);
    ~Audio();
    void sync();
    void play(Id id);
    void stop(Id id);
    void pause(bool paused);
    void volumes(float master, float music, float effects);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace vaelith
