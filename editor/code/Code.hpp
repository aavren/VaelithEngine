#pragma once
#include "editor/code/Explorer.hpp"
#include "engine/core/Core.hpp"
#include <memory>

namespace vaelith::editor {
using code::FileChange;
class Code {
  public:
    Code();
    ~Code();
    void reset(const fs::path& assets);
    // Paths are absolute, line and column are one-based. Zero leaves the caret in place.
    void open(const fs::path& file, int line = 0, int column = 0);
    void panel(bool& shown);
    void problems(bool& shown);
    void output(bool& shown);
    bool dirty() const;
    void formatOnSave(bool enabled);
    void saveAll();
    void buildOutput(const std::string& output);
    FileChange takeChange();
    std::vector<fs::path> sources() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace vaelith::editor
