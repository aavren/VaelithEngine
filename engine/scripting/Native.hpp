#pragma once
#include "engine/core/Core.hpp"
#include <memory>

namespace vaelith {
struct ScriptContext;

// Builds are independent of the simulator. The editor runs this on a worker.
struct ScriptBuild {
    bool success = true;
    std::string output;
    int compiled = 0, cached = 0;
};
fs::path modulePath(const fs::path& assets, const fs::path& source);
void writeCompilationDatabase(const fs::path& assets);
ScriptBuild buildNative(const fs::path& assets, const fs::path& package = {});
// Empty when a C++23 compiler, clangd and clang-format can be found. Otherwise install guidance.
std::string developmentRequirements();

class NativeScript {
  public:
    NativeScript(ScriptContext& game, std::uint64_t id, const std::string& path);
    ~NativeScript();
    void call(const char* function, std::uint64_t other, const std::string* action);
    bool capturesMouse() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace vaelith
