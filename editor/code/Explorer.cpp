#include "Explorer.hpp"
#include "editor/ui/Style.hpp"
#include "engine/scene/Files.hpp"
#include <spawn.h>
#include <sys/wait.h>
#include <algorithm>
#include <cerrno>
#include <map>
#include <misc/cpp/imgui_stdlib.h>
#include <unistd.h>

extern char** environ;

namespace vaelith::editor::code {
namespace {
constexpr auto scriptTemplate = R"(#include <Vaelith.hpp>

void Update() {
    self.rotation.y += 45 * DeltaTime();
}
)";
constexpr auto headerTemplate = "#pragma once\n";

struct Builder {
    fs::path path;
    bool directory = true;
    std::map<std::string, Builder> children;
};
} // namespace

void Explorer::setRoot(const fs::path& root) {
    std::error_code ec;
    assets = root.empty() ? fs::path{} : fs::weakly_canonical(root, ec);
    if (ec)
        assets = root;
    tree.clear();
    sources.clear();
    filter.clear();
    selected.clear();
    nextScan = 0;
}

void Explorer::refresh(bool force) {
    if (assets.empty())
        return;
    if (!force && ImGui::GetTime() < nextScan)
        return;
    scan();
    nextScan = ImGui::GetTime() + 0.75;
}

void Explorer::scan() {
    sources = listCodeFiles(assets);
    std::string signature;
    for (auto& file : sources)
        signature += file.generic_string() + '\n';
    if (signature == listing && !tree.empty())
        return;
    listing = std::move(signature);
    tree.clear();
    if (assets.empty())
        return;
    Builder root;
    root.path = assets;
    for (auto& file : sources) {
        auto relative = file.lexically_relative(assets);
        if (relative.empty() || *relative.begin() == "..")
            continue;
        Builder* parent = &root;
        fs::path accumulated = assets;
        auto last = std::prev(relative.end());
        for (auto it = relative.begin(); it != last; ++it) {
            accumulated /= *it;
            auto& child = parent->children[it->string()];
            child.path = accumulated;
            child.directory = true;
            parent = &child;
        }
        auto& leaf = parent->children[relative.filename().string()];
        leaf.path = file;
        leaf.directory = false;
    }
    std::error_code ec;
    for (fs::recursive_directory_iterator it(assets, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        if (it->is_symlink(ec)) {
            it.disable_recursion_pending();
            continue;
        }
        auto name = it->path().filename().string();
        if (!it->is_directory(ec) || excludedCodeDirectory(name)) {
            if (it->is_directory(ec))
                it.disable_recursion_pending();
            continue;
        }
        bool empty = true;
        std::error_code inner;
        for (fs::directory_iterator child(it->path(), inner), cend; !inner && child != cend;
             child.increment(inner)) {
            if (!child->is_symlink(inner)) {
                empty = false;
                break;
            }
        }
        if (!empty)
            continue;
        auto relative = it->path().lexically_relative(assets);
        Builder* parent = &root;
        fs::path accumulated = assets;
        for (auto& part : relative) {
            accumulated /= part;
            auto& child = parent->children[part.string()];
            child.path = accumulated;
            child.directory = true;
            parent = &child;
        }
    }
    auto freeze = [](auto& self, const std::string& name, const Builder& source) -> Node {
        Node node;
        node.path = source.path;
        node.name = name;
        node.directory = source.directory;
        node.children.reserve(source.children.size());
        for (auto& [childName, child] : source.children)
            node.children.push_back(self(self, childName, child));
        std::ranges::sort(node.children, [](const Node& a, const Node& b) {
            if (a.directory != b.directory)
                return a.directory;
            return ui::lower(a.name) < ui::lower(b.name);
        });
        return node;
    };
    tree.push_back(freeze(freeze, "assets", root));
}

fs::path Explorer::takeOpen() {
    return std::exchange(openRequest, {});
}
FileChange Explorer::takeChange() {
    return std::exchange(pending, {});
}
bool Explorer::takeMutated() {
    return std::exchange(mutated, false);
}

void Explorer::ask(Prompt kind, const fs::path& path, bool directory, std::string name) {
    prompt = kind;
    promptTarget = path;
    promptDirectory = directory;
    promptName = std::move(name);
    promptError.clear();
    promptArmed = true;
}

void Explorer::context(const fs::path& path, bool directory) {
    bool projectFile = path.extension() == ".vaelith" && path.parent_path() == assets.parent_path();
    if (!directory && ImGui::MenuItem("Open"))
        openRequest = path;
    if (!directory && (path.extension() == ".cpp" || path.extension() == ".lua") &&
        ImGui::MenuItem("Attach to selected object")) {
        pending = {FileChange::Kind::Attach, path, {}};
        openRequest = path;
    }
    if (!projectFile) {
        auto folder = directory ? path : path.parent_path();
        if (ImGui::BeginMenu("New")) {
            if (ImGui::MenuItem("C++ script"))
                ask(Prompt::Script, folder, true, "NewScript.cpp");
            if (ImGui::MenuItem("Header"))
                ask(Prompt::Header, folder, true, "NewHeader.hpp");
            if (ImGui::MenuItem("Folder"))
                ask(Prompt::Folder, folder, true, "NewFolder");
            ImGui::EndMenu();
        }
        if (path != assets && ImGui::MenuItem("Rename"))
            ask(Prompt::Rename, path, directory, path.filename().string());
        if (path != assets && ImGui::MenuItem("Delete"))
            ask(Prompt::Remove, path, directory, path.filename().string());
    }
    if (ImGui::MenuItem("Reveal in file manager")) {
        try {
            reveal(path);
        } catch (const std::exception& e) {
            notice = e.what();
        }
    }
}

void Explorer::node(const Node& item, const fs::path& current) {
    ImGui::PushID(item.path.c_str());
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow;
    if (!item.directory)
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (item.path == current || item.path == selected)
        flags |= ImGuiTreeNodeFlags_Selected;
    bool opened = ImGui::TreeNodeEx("##node", flags, "%s", item.name.c_str());
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) {
        selected = item.path;
        if (!item.directory)
            openRequest = item.path;
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !item.directory)
        openRequest = item.path;
    if (ImGui::BeginPopupContextItem("File actions")) {
        context(item.path, item.directory);
        ImGui::EndPopup();
    }
    if (item.directory && opened) {
        for (auto& child : item.children)
            node(child, current);
        ImGui::TreePop();
    }
    ImGui::PopID();
}

void Explorer::draw(const fs::path& current) {
    refresh(false);
    if (assets.empty()) {
        ImGui::TextDisabled("Open a project to browse scripts.");
        return;
    }
    ui::search("##code-files", filter, -1);
    auto folder = assets;
    std::error_code exists;
    if (fs::is_directory(selected, exists))
        folder = selected;
    else if (!selected.empty())
        folder = selected.parent_path();
    if (ImGui::Button("New script", {-1, 0}))
        ask(Prompt::Script, folder, true, "NewScript.cpp");
    ImGui::PushStyleColor(ImGuiCol_Header, ui::selection);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ui::selectionHover);
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ui::selection);
    auto project = assets.parent_path();
    bool showedProject = false;
    for (auto& file : sources) {
        if (file.parent_path() != project || file.extension() != ".vaelith")
            continue;
        auto label = file.filename().string();
        if (!filter.empty() && !ui::contains(label, filter))
            continue;
        if (!showedProject) {
            ui::caption("Project");
            showedProject = true;
        }
        ImGui::PushID(file.c_str());
        if (ImGui::Selectable(label.c_str(), file == current, ImGuiSelectableFlags_AllowDoubleClick)) {
            selected = file;
            openRequest = file;
        }
        if (ImGui::BeginPopupContextItem()) {
            context(file, false);
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    if (filter.empty()) {
        if (showedProject)
            ImGui::Separator();
        if (tree.empty() || tree.front().children.empty())
            ui::caption("No scripts yet. Right-click to create one.");
        else
            for (auto& child : tree.front().children)
                node(child, current);
    } else {
        int matches = 0;
        for (auto& file : sources) {
            if (file.parent_path() == project)
                continue;
            auto label = file.lexically_relative(assets).generic_string();
            if (!ui::contains(label, filter))
                continue;
            ++matches;
            ImGui::PushID(label.c_str());
            if (ImGui::Selectable(label.c_str(), file == current, ImGuiSelectableFlags_AllowDoubleClick)) {
                selected = file;
                openRequest = file;
            }
            if (ImGui::BeginPopupContextItem()) {
                context(file, false);
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        if (matches == 0)
            ui::caption("No matching files");
    }
    if (ImGui::GetContentRegionAvail().y > 8) {
        ImGui::InvisibleButton("explorer-empty", {-1, std::max(8.f, ImGui::GetContentRegionAvail().y)});
        if (ImGui::BeginPopupContextItem("Create in project")) {
            context(assets, true);
            ImGui::EndPopup();
        }
    }
    if (!selected.empty() && ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) &&
        ImGui::IsKeyPressed(ImGuiKey_Delete) && selected != assets &&
        selected.parent_path() != project)
        ask(Prompt::Remove, selected, fs::is_directory(selected, exists), selected.filename().string());
    if (!notice.empty())
        ImGui::TextWrapped("%s", notice.c_str());
    if (sources.size() >= 4000)
        ui::caption("Listing stopped at 4000 files");
    ImGui::PopStyleColor(3);
    dialogs();
}

fs::path Explorer::destination(const fs::path& directory, const std::string& name) const {
    fs::path filename(name);
    if (filename.empty() || filename == "." || filename == ".." || filename.has_parent_path() ||
        filename.is_absolute() || filename.string().starts_with('.'))
        throw std::runtime_error("Enter a name without directories or a leading dot.");
    auto folder = fs::is_directory(directory) ? directory : directory.parent_path();
    if (folder.empty())
        folder = assets;
    auto safe = assetPath(assets, (folder / filename).lexically_relative(assets));
    if (safe.empty())
        throw std::runtime_error("Choose a location inside this project's assets.");
    return safe;
}

void Explorer::createFile(bool header) {
    auto name = fs::path(promptName);
    auto ext = header ? fs::path(".hpp") : fs::path(".cpp");
    if (name.extension().empty())
        name += ext.string();
    auto file = destination(promptTarget, name.string());
    if (fs::exists(file) || fs::is_symlink(file))
        throw std::runtime_error("That name is already in use.");
    fs::create_directories(file.parent_path());
    writeText(file, header ? headerTemplate : scriptTemplate);
    mutated = true;
    selected = openRequest = file;
    refresh(true);
}

void Explorer::createFolder() {
    auto folder = destination(promptTarget, promptName);
    if (fs::exists(folder) || fs::is_symlink(folder))
        throw std::runtime_error("That name is already in use.");
    fs::create_directories(folder);
    mutated = true;
    selected = folder;
    refresh(true);
}

void Explorer::renamePath() {
    if (fs::is_symlink(promptTarget))
        throw std::runtime_error("Refusing to rename a symbolic link.");
    auto next = destination(promptTarget.parent_path(), promptName);
    if (next == promptTarget)
        return;
    if (fs::exists(next) || fs::is_symlink(next))
        throw std::runtime_error("That name is already in use.");
    fs::rename(promptTarget, next);
    pending = {FileChange::Kind::Renamed, promptTarget, next};
    mutated = true;
    if (selected == promptTarget)
        selected = next;
    refresh(true);
}

void Explorer::removePath() {
    auto safe = assetPath(assets, promptTarget.lexically_relative(assets));
    if (safe.empty() || fs::is_symlink(safe))
        throw std::runtime_error("Refusing to delete a file outside the project or a symbolic link.");
    std::error_code ec;
    if (fs::is_directory(safe))
        fs::remove_all(safe, ec);
    else
        fs::remove(safe, ec);
    if (ec)
        throw std::runtime_error(ec.message());
    pending = {FileChange::Kind::Removed, safe, {}};
    mutated = true;
    if (selected == safe)
        selected.clear();
    refresh(true);
}

void Explorer::reveal(const fs::path& path) const {
    auto target = fs::is_directory(path) ? path : path.parent_path();
    std::string value = target.string();
    char program[] = "xdg-open";
    char* args[] = {program, value.data(), nullptr};
    pid_t pid = 0;
    if (posix_spawnp(&pid, program, nullptr, nullptr, args, environ) != 0)
        throw std::runtime_error("Could not open the file manager.");
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
}

void Explorer::dialogs() {
    if (promptArmed && prompt != Prompt::None) {
        ImGui::OpenPopup("Code file");
        promptArmed = false;
    }
    if (!ImGui::BeginPopupModal("Code file", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    const char* title = "File";
    const char* confirm = "Create";
    switch (prompt) {
    case Prompt::Script: title = "Create C++ script"; break;
    case Prompt::Header: title = "Create header"; break;
    case Prompt::Folder: title = "Create folder"; break;
    case Prompt::Rename: title = "Rename"; confirm = "Rename"; break;
    case Prompt::Remove: title = "Delete"; confirm = "Delete"; break;
    case Prompt::None: break;
    }
    ImGui::TextUnformatted(title);
    bool submit = false;
    if (prompt == Prompt::Remove) {
        ImGui::Text("Delete %s%s?", promptName.c_str(), promptDirectory ? " and everything inside it" : "");
        ImGui::TextDisabled("This cannot be undone.");
    } else if (prompt != Prompt::None) {
        if (ImGui::IsWindowAppearing())
            ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(280);
        submit = ImGui::InputText("Name", &promptName, ImGuiInputTextFlags_EnterReturnsTrue);
    }
    if (!promptError.empty())
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::red), "%s", promptError.c_str());
    auto finish = [&] {
        try {
            if (prompt == Prompt::Script)
                createFile(false);
            else if (prompt == Prompt::Header)
                createFile(true);
            else if (prompt == Prompt::Folder)
                createFolder();
            else if (prompt == Prompt::Rename)
                renamePath();
            else if (prompt == Prompt::Remove)
                removePath();
            prompt = Prompt::None;
            ImGui::CloseCurrentPopup();
        } catch (const std::exception& e) {
            promptError = e.what();
        }
    };
    if ((ImGui::Button(confirm, {110, 0}) || submit) && prompt != Prompt::None)
        finish();
    ImGui::SameLine();
    if (ImGui::Button("Cancel", {110, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        prompt = Prompt::None;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}
} // namespace vaelith::editor::code
