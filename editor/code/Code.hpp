#pragma once
#include "engine/core/Core.hpp"
#include <memory>

namespace vae::editor {
class Code {
  public:
    Code();
    ~Code();
    void reset(const fs::path& assets);
    // Paths are absolute, line and column are one-based. Zero leaves the caret in place.
    void open(const fs::path& file, int line = 0, int column = 0);
    void panel(bool& shown);
    void problems(bool& shown);
    bool dirty() const;
    void saveAll();
    void buildOutput(const std::string& output);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace vae::editor
