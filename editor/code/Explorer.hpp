#pragma once
#include "engine/core/Core.hpp"
#include <string>
#include <vector>

namespace vaelith::editor::code {
struct FileChange {
    enum class Kind { None, Attach, Renamed, Removed } kind = Kind::None;
    fs::path from, to;
};

// Project-wide source tree. It is not limited to scripts attached to the open scene.
class Explorer {
  public:
    void setRoot(const fs::path& assets);
    void refresh(bool force = false);
    void draw(const fs::path& current);
    fs::path takeOpen();
    FileChange takeChange();
    bool takeMutated();
    std::vector<fs::path> files() const { return sources; }

  private:
    struct Node {
        fs::path path;
        std::string name;
        bool directory = false;
        std::vector<Node> children;
    };
    fs::path assets;
    std::vector<Node> tree;
    std::vector<fs::path> sources;
    std::string filter, listing;
    fs::path selected;
    double nextScan = 0;
    fs::path openRequest;
    FileChange pending;
    std::string notice;
    bool mutated = false;
    enum class Prompt { None, Script, Header, Folder, Rename, Remove } prompt = Prompt::None;
    fs::path promptTarget;
    bool promptDirectory = false;
    std::string promptName, promptError;
    bool promptArmed = false;

    void scan();
    void node(const Node& item, const fs::path& current);
    void context(const fs::path& path, bool directory);
    void dialogs();
    void ask(Prompt kind, const fs::path& path, bool directory, std::string name);
    fs::path destination(const fs::path& directory, const std::string& name) const;
    void createFile(bool header);
    void createFolder();
    void renamePath();
    void removePath();
    void reveal(const fs::path& path) const;
};
} // namespace vaelith::editor::code
