#include "editor/commands/Document.hpp"

namespace vaelith::editor {
void Document::open(Scene next, const fs::path& path) {
    auto text = path.empty() ? std::string{} : readText(path);
    scene = std::move(next);
    file = path;
    diskText = std::move(text);
    selection = 0;
    multiSelection.clear();
    for (const auto& [id, entity] : scene.entities) {
        if ((entity.mesh && entity.mesh->shape != Shape::Plane) || entity.sprite) {
            selection = id;
            break;
        }
    }
    history.clear();
    pending.clear();
    cursor = 0;
    revision = 1;
    saved = path.empty() ? 0 : revision;
    history.push_back({scene, selection, multiSelection, revision, "Open"});
}
void Document::changed(std::string_view action) {
    if (pending.empty())
        pending = action;
}
void Document::commit() {
    if (pending.empty())
        return;
    history.resize(cursor + 1);
    history.push_back({scene, selection, multiSelection, ++revision, std::move(pending)});
    pending.clear();
    constexpr std::size_t limit = 64;
    if (history.size() > limit)
        history.pop_front();
    cursor = history.size() - 1;
}
bool Document::canUndo() const { return cursor != 0 || !pending.empty(); }
bool Document::canRedo() const { return cursor + 1 < history.size() && pending.empty(); }
bool Document::dirty() const { return !pending.empty() || (!history.empty() && history[cursor].revision != saved); }
bool Document::changedExternally() const {
    return !file.empty() && (!fs::exists(file) || readText(file) != diskText);
}
void Document::restore() {
    scene = history[cursor].scene;
    selection = history[cursor].selection;
    multiSelection = history[cursor].multiSelection;
}
void Document::undo() {
    commit();
    if (canUndo()) {
        info("Undo " + history[cursor].action);
        --cursor;
        restore();
    }
}
void Document::redo() {
    if (canRedo()) {
        ++cursor;
        info("Redo " + history[cursor].action);
        restore();
    }
}
void Document::save(const fs::path& path) {
    commit();
    saveScene(scene, path);
    diskText = readText(path);
    file = path;
    saved = history[cursor].revision;
    info("Saved " + file.filename().string());
}
}
