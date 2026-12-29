#pragma once
#include "engine/scene/Files.hpp"
#include <deque>

namespace vaelith::editor {
// Logical edits are grouped across multiple frames, so dragging a slider needs one undo.
// Scene contains values only. GPU objects, native modules and Bullet bodies never enter history.
class Document {
public:
    Scene scene;
    fs::path file;
    Id selection = 0;
    std::vector<Id> multiSelection; // additional selected entities; primary is `selection`

    void open(Scene next, const fs::path& path = {});
    void changed(std::string_view action);
    void commit();
    void undo();
    void redo();
    bool canUndo() const;
    bool canRedo() const;
    bool dirty() const;
    bool changedExternally() const;
    void save(const fs::path& path);

private:
    struct Snapshot {
        Scene scene;
        Id selection;
        std::vector<Id> multiSelection;
        std::uint64_t revision;
        std::string action;
    };
    void restore();
    std::deque<Snapshot> history;
    std::size_t cursor = 0;
    std::uint64_t saved = 0, revision = 0;
    std::string pending;
    std::string diskText;
};
}
