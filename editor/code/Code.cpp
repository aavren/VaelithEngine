#include "Code.hpp"
#include "Format.hpp"
#include "Language.hpp"
#include "Match.hpp"
#include "Text.hpp"
#include "editor/ui/Style.hpp"
#include "engine/scene/Files.hpp"
#include "engine/scripting/Native.hpp"
#include <algorithm>
#include <charconv>
#include <functional>
#include <cmath>
#include <deque>
#include <format>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>

namespace vaelith::editor {
using namespace code;
namespace {
struct Problem {
    fs::path file;
    int line, column, finish;
    std::string message;
    bool warning;
};
struct Option {
    std::string label, detail, insert;
    int begin, end;
};
struct Symbol {
    std::string name;
    int line = 0, column = 0, depth = 0;
};
struct Query {
    int id = 0, version = 0, position = 0;
    fs::path file;
    bool matches(const Text& text, int response) const {
        return id == response && text.version == version && text.file == file;
    }
};
Json position(const Text& text, int offset) {
    auto line = text.row(offset);
    return {{"line", line}, {"character", offset - text.lines[line]}};
}
int offset(const Text& text, const Json& point) {
    return text.offset(point.at("line").get<int>(), point.at("character").get<int>());
}
std::string plain(const Json& value) {
    if (value.is_string())
        return value.get<std::string>();
    if (value.is_object())
        return value.value("value", "");
    if (value.is_array()) {
        std::string result;
        for (auto& child : value)
            result += plain(child) + "\n";
        return result;
    }
    return {};
}
std::string normalize(std::string text) {
    std::erase(text, '\r');
    return text;
}
enum Action {
    Save, SaveAll, Format, FormatSelection, Search, Files, Complete, Definition, References, Signature, Count
};
constexpr const char* labels[] = {"Save",           "Save all",    "Format document", "Format selection",
                                  "Find and replace", "Open file", "Complete",        "Definition",
                                  "References",       "Signature"};
constexpr ImGuiKeyChord defaults[] = {ImGuiMod_Ctrl | ImGuiKey_S,
                                      ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S,
                                      ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_I,
                                      ImGuiMod_Ctrl | ImGuiKey_K,
                                      ImGuiMod_Ctrl | ImGuiKey_F,
                                      ImGuiMod_Ctrl | ImGuiKey_P,
                                      ImGuiMod_Ctrl | ImGuiKey_Space,
                                      ImGuiKey_F12,
                                      ImGuiMod_Shift | ImGuiKey_F12,
                                      ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Space};
std::string plainSnippet(std::string text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '$' || i + 1 >= text.size()) {
            out.push_back(text[i]);
            continue;
        }
        if (text[i + 1] == '{') {
            auto end = text.find('}', i + 2);
            if (end == std::string::npos)
                break;
            auto body = text.substr(i + 2, end - (i + 2));
            auto colon = body.find(':');
            if (colon != std::string::npos)
                out += body.substr(colon + 1);
            i = end;
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(text[i + 1]))) {
            ++i;
            while (i + 1 < text.size() && std::isdigit(static_cast<unsigned char>(text[i + 1])))
                ++i;
            continue;
        }
        out.push_back(text[i]);
    }
    return out;
}
} // namespace

struct Code::Impl {
    fs::path root, current;
    std::deque<Text> tabs;
    std::unique_ptr<Language> language;
    std::vector<Problem> diagnostics, compiler, locations;
    std::vector<Option> options;
    Query completion, hover, signature, lookup;
    int selected = 0, hoverAt = -1;
    double completeAt = -1, hoverTime = 0;
    int retries = 0;
    std::string help, tip, notice, find, replacement, filter, buildLog;
    std::vector<Symbol> symbols;
    Query symbolQuery;
    fs::path symbolFile;
    int symbolVersion = -1;
    double symbolRequested = 0;
    bool focus = false, follow = false, search = false, searchFocus = false, nav = false, refs = false,
         drag = false, accepted = false;
    bool filePicker = false, settings = false, showExplorer = true, showSymbols = false;
    float explorerWidth = 252, symbolWidth = 220;
    Explorer explorer;
    FileChange pendingChange;
    fs::path closeFile;
    std::vector<fs::path> files;
    bool formatOnSave = true;
    std::array<ImGuiKeyChord, Count> shortcuts;
    int binding = -1;

    Impl() {
        std::ranges::copy(defaults, shortcuts.begin());
        try {
            auto file = preferencesDir() / "code-shortcuts.json";
            if (fs::is_regular_file(file)) {
                auto saved = Json::parse(readText(file)).get<decltype(shortcuts)>();
                if (std::ranges::all_of(saved, [](int chord) {
                        int key = chord & ~ImGuiMod_Mask_;
                        return key >= ImGuiKey_Tab && key <= ImGuiKey_F24 &&
                               ((chord & ImGuiMod_Mask_) || key >= ImGuiKey_F1);
                    }))
                    shortcuts = saved;
            }
        } catch (const std::exception& e) {
            warn(e.what());
        }
    }
    Text* active() {
        for (auto& tab : tabs)
            if (tab.file == current)
                return &tab;
        return nullptr;
    }
    bool allowed(const fs::path& file) const {
        std::error_code ec;
        if (!fs::is_regular_file(file, ec) || fs::is_symlink(file, ec))
            return false;
        if (file == resourceRoot() / "include/Vaelith.hpp")
            return true;
        if (!assetPath(root, file.lexically_relative(root)).empty())
            return true;
        auto project = fs::weakly_canonical(root.parent_path(), ec);
        auto parent = fs::weakly_canonical(file.parent_path(), ec);
        return !ec && file.extension() == ".vaelith" && parent == project;
    }
    bool semantic(const fs::path& file) const { return language && isCppSource(file); }
    void clearSuggestions() {
        options.clear();
        completeAt = -1;
        retries = 0;
        completion = {};
        tip.clear();
        hover = {};
        hoverAt = -1;
    }
    void open(fs::path file, int line, int column) {
        std::error_code ec;
        auto safe = fs::weakly_canonical(file, ec);
        if (ec)
            safe = file;
        bool api = safe == resourceRoot() / "include/Vaelith.hpp";
        if (!allowed(safe))
            throw std::runtime_error("Choose a project file");
        if (std::ranges::find(tabs, safe, &Text::file) == tabs.end()) {
            auto content = readText(safe);
            if (content.size() > 2 * 1024 * 1024 || content.contains('\0'))
                throw std::runtime_error("Choose a text file up to 2 MiB");
            Text tab;
            tab.file = safe;
            tab.readOnly = api;
            tab.crlf = content.contains("\r\n");
            tab.saved = tab.source = normalize(std::move(content));
            tab.refresh();
            if (isCppSource(safe)) {
                if (!language && !root.empty())
                    language = std::make_unique<Language>(root);
                if (language)
                    language->notify("textDocument/didOpen", {{"textDocument",
                                                               {{"uri", uri(safe)},
                                                                {"languageId", "cpp"},
                                                                {"version", tab.version},
                                                                {"text", tab.source}}}});
            }
            tabs.push_back(std::move(tab));
        }
        current = safe;
        auto& text = *active();
        if (line > 0)
            text.move(text.offset(line - 1, std::max(0, column - 1)));
        clearSuggestions();
        focus = follow = true;
        help.clear();
        notice.clear();
    }
    void close(const fs::path& path) {
        if (semantic(path))
            language->notify("textDocument/didClose", {{"textDocument", {{"uri", uri(path)}}}});
        std::erase_if(tabs, [&](auto& tab) { return tab.file == path; });
        std::erase_if(diagnostics, [&](auto& d) { return d.file == path; });
        if (current == path)
            current = tabs.empty() ? fs::path{} : tabs.back().file;
        clearSuggestions();
        focus = follow = true;
    }
    bool formatTab(Text& text, bool selection) {
        if (text.readOnly || !isCppSource(text.file))
            return false;
        int lineBegin = 0, lineEnd = 0;
        if (selection && text.first() != text.last()) {
            lineBegin = text.row(text.first()) + 1;
            lineEnd = text.row(std::max(text.first(), text.last() - 1)) + 1;
        }
        auto result = formatSource(text.file, text.source, text.caret, text.anchor, lineBegin, lineEnd);
        if (!result.notice.empty())
            notice = result.notice;
        if (!result.available)
            return false;
        if (!result.changed)
            return true;
        text.replace(0, int(text.source.size()), result.text, result.caret);
        text.anchor = result.anchor;
        follow = true;
        changed(text);
        return true;
    }
    void writeTab(Text& tab) {
        if (!tab.dirty())
            return;
        if (normalize(readText(tab.file)) != tab.saved)
            throw std::runtime_error("File changed on disk. Save a copy before closing " + tab.file.string());
        std::string data = tab.source;
        if (tab.crlf) {
            data.clear();
            for (char c : tab.source) {
                if (c == '\n')
                    data += '\r';
                data += c;
            }
        }
        writeText(tab.file, data);
        tab.saved = tab.source;
        if (semantic(tab.file))
            language->notify("textDocument/didSave", {{"textDocument", {{"uri", uri(tab.file)}}}});
    }
    void saveActive() {
        auto* tab = active();
        if (!tab)
            return;
        if (formatOnSave)
            formatTab(*tab, false);
        writeTab(*tab);
        if (notice.empty() || notice == "Saved")
            notice = "Saved";
    }
    void save() {
        for (auto& tab : tabs) {
            if (formatOnSave && tab.dirty() && isCppSource(tab.file))
                formatTab(tab, false);
            writeTab(tab);
        }
        if (notice.empty() || notice == "Saved")
            notice = "Saved";
    }
    bool trySave() {
        try {
            save();
            return true;
        } catch (const std::exception& e) {
            error(e.what());
            notice = e.what();
            return false;
        }
    }
    Query request(Text& text, const char* method, int point) {
        if (!language)
            throw std::runtime_error("clangd is not available for this file");
        Json params = {{"textDocument", {{"uri", uri(text.file)}}}, {"position", position(text, point)}};
        if (std::string_view(method) == "textDocument/references")
            params["context"] = {{"includeDeclaration", true}};
        auto id = language->request(method, std::move(params));
        return {id, text.version, point, text.file};
    }
    void changed(Text& text) {
        if (!semantic(text.file)) {
            notice.clear();
            return;
        }
        language->notify("textDocument/didChange",
                         {{"textDocument", {{"uri", uri(text.file)}, {"version", text.version}}},
                          {"contentChanges", Json::array({{{"text", text.source}}})}});
        auto stale = [&](auto& d) { return d.file == text.file; };
        std::erase_if(compiler, stale);
        std::erase_if(diagnostics, stale);
        notice.clear();
    }
    void publish(const Json& params) {
        auto file = path(params.at("uri").get<std::string>());
        auto it = std::ranges::find(tabs, file, &Text::file);
        if (it == tabs.end() || params.value("version", it->version) != it->version)
            return;
        std::erase_if(diagnostics, [&](auto& d) { return d.file == file; });
        for (auto& diagnostic : params.at("diagnostics")) {
            auto& start = diagnostic.at("range").at("start");
            auto& end = diagnostic.at("range").at("end");
            int line = start.at("line").get<int>();
            if (line < 0 || line >= int(it->lines.size()))
                continue;
            int finish =
                end.value("line", line) == line ? end.value("character", 0) : it->end(line) - it->lines[line];
            diagnostics.push_back({file, line, start.value("character", 0), finish,
                                   diagnostic.at("message").get<std::string>(),
                                   diagnostic.value("severity", 1) > 1});
        }
    }
    void rankOptions(const Text& text) {
        // clangd can truncate an unfiltered list before every enum value arrives.
        // Missing names come from the same public header used to compile scripts.
        static const auto api = [] {
            auto header = readText(resourceRoot() / "include/Vaelith.hpp");
            auto namesIn = [&](std::string_view marker, std::string_view token) {
                std::vector<std::string> names;
                auto start = header.find(marker);
                if (start == std::string::npos)
                    return names;
                auto end = header.find("};", start);
                if (end == std::string::npos)
                    return names;
                for (auto pos = header.find(token, start); pos < end; pos = header.find(token, pos + token.size()))
                    names.push_back(header.substr(pos, header.find_first_of(" ,\n=", pos) - pos));
                return names;
            };
            auto named = [&](std::string_view body, bool requireUpper) {
                std::vector<std::string> names;
                for (size_t line = 0; line < body.size();) {
                    auto next = body.find('\n', line);
                    auto row = body.substr(line, next == std::string::npos ? std::string::npos : next - line);
                    line = next == std::string::npos ? body.size() : next + 1;
                    if (row.contains("operator") || row.contains("struct "))
                        continue;
                    auto cut = row.find('(');
                    if (cut == std::string::npos)
                        continue;
                    auto nameEnd = cut;
                    while (nameEnd > 0 && std::isspace((unsigned char)row[nameEnd - 1]))
                        --nameEnd;
                    auto nameStart = nameEnd;
                    while (nameStart > 0 &&
                           (std::isalnum((unsigned char)row[nameStart - 1]) || row[nameStart - 1] == '_'))
                        --nameStart;
                    if (nameStart >= nameEnd)
                        continue;
                    std::string name(row.substr(nameStart, nameEnd - nameStart));
                    if (requireUpper && std::ranges::none_of(name, [](unsigned char c) { return std::isupper(c); }))
                        continue;
                    if (name != "if" && name != "for" && name != "while" &&
                        std::ranges::find(names, name) == names.end())
                        names.push_back(name);
                }
                return names;
            };
            struct Api {
                std::vector<std::string> keys, mouse, members, functions;
            };
            auto object = header.find("struct Object {");
            auto objectEnd = object == std::string::npos ? std::string::npos : header.find("};", object);
            auto members = object == std::string::npos || objectEnd == std::string::npos
                               ? std::vector<std::string>{}
                               : named(header.substr(object, objectEnd - object), false);
            std::erase(members, "Object");
            Api result{namesIn("enum Key ", "KEY_"), namesIn("enum Mouse ", "MOUSE_"), std::move(members),
                       named(header, true)};
            return result;
        }();
        int begin = text.caret;
        while (begin > 0 && (std::isalnum((unsigned char)text.source[begin - 1]) || text.source[begin - 1] == '_'))
            --begin;
        std::string prefix(text.source.data() + begin, text.source.data() + text.caret);
        auto symbol = [](std::string_view label) {
            auto cut = label.find_first_of(" (<");
            return cut == std::string_view::npos ? label : label.substr(0, cut);
        };
        auto insideCall = [&](std::string_view name) {
            auto head = text.source.substr(0, size_t(begin));
            auto call = head.rfind(name);
            if (call == std::string::npos)
                return false;
            auto paren = head.find('(', call + name.size());
            return paren != std::string::npos && head.find(')', paren) == std::string::npos;
        };
        bool member = begin > 0 && text.source[begin - 1] == '.';
        bool keyCall = insideCall("IsKeyDown") || insideCall("IsKeyPressed") || prefix.starts_with("KEY") ||
                       help.contains("Key key");
        bool mouseCall = insideCall("IsMouseDown") || insideCall("IsMousePressed") || prefix.starts_with("MOUSE") ||
                         help.contains("Mouse");
        auto scoreOf = [&](std::string_view name) {
            int score = identifierScore(prefix, name);
            if (!score)
                return 0;
            constexpr std::string_view preferred[] = {"KEY_W", "KEY_A", "KEY_S", "KEY_D", "KEY_SPACE",
                                                      "KEY_CAPS_LOCK", "MOUSE_LEFT", "MOUSE_RIGHT", "MOUSE_MIDDLE"};
            if (auto it = std::ranges::find(preferred, name); it != std::end(preferred))
                score += 80 - int(it - std::begin(preferred));
            if (member && std::ranges::find(api.members, name) != api.members.end())
                score += 500;
            if (keyCall && name.starts_with("KEY_"))
                score += 400;
            if (mouseCall && name.starts_with("MOUSE_"))
                score += 400;
            return score;
        };
        if (!prefix.empty())
            std::erase_if(options, [&](const Option& item) { return scoreOf(symbol(item.label)) == 0; });
        auto add = [&](const std::vector<std::string>& names, std::string_view detail) {
            for (auto& name : names) {
                if (scoreOf(name) == 0 && !(prefix.empty() && (member || keyCall || mouseCall)))
                    continue;
                if (std::ranges::any_of(options, [&](const Option& item) { return symbol(item.label) == name; }))
                    continue;
                options.push_back({name, std::string(detail), name, begin, text.caret});
            }
        };
        if (text.source.contains("Vaelith.hpp")) {
            if (member)
                add(api.members, "Object");
            else if (keyCall)
                add(api.keys, "Key");
            else if (mouseCall)
                add(api.mouse, "Mouse");
            else if (!prefix.empty()) {
                add(api.functions, "Vaelith");
                add(api.keys, "Key");
                add(api.mouse, "Mouse");
            }
        }
        if (keyCall || mouseCall) {
            auto token = keyCall ? std::string_view("KEY_") : std::string_view("MOUSE_");
            std::erase_if(options, [&](const Option& item) { return !symbol(item.label).starts_with(token); });
        }
        std::ranges::stable_sort(options, std::greater{}, [&](const Option& item) { return scoreOf(symbol(item.label)); });
        selected = std::clamp(selected, 0, std::max(0, int(options.size()) - 1));
    }
    void complete(Text& text, const Json& result) {
        options.clear();
        selected = 0;
        auto& items = result.is_array() ? result : result.at("items");
        int begin = text.caret;
        while (begin > 0 &&
               (std::isalnum((unsigned char)text.source[begin - 1]) || text.source[begin - 1] == '_'))
            --begin;
        for (auto& item : items) {
            auto label = item.at("label").get<std::string>();
            auto insert = item.value("insertText", item.value("filterText", label));
            if (item.value("insertTextFormat", 1) == 2)
                insert = plainSnippet(std::move(insert));
            int start = begin, finish = text.caret;
            if (item.contains("textEdit")) {
                auto& edit = item.at("textEdit");
                insert = edit.value("newText", insert);
                if (item.value("insertTextFormat", 1) == 2)
                    insert = plainSnippet(std::move(insert));
                auto& range = edit.at("range");
                start = offset(text, range.at("start"));
                finish = offset(text, range.at("end"));
            }
            if (start > finish || insert.empty() || item.contains("additionalTextEdits"))
                continue;
            if ((item.value("kind", 0) == 3 || item.value("kind", 0) == 2) && !insert.contains('('))
                insert += "()";
            if (auto first = label.find_first_not_of(" "); first != std::string::npos)
                label.erase(0, first);
            options.push_back({std::move(label), item.value("detail", ""), std::move(insert), start, finish});
        }
        rankOptions(text);
        // clangd can answer before the initial preamble has finished building.
        if (options.empty() && retries < 4)
            completeAt = ImGui::GetTime() + .3 * (++retries);
        else if (options.empty())
            notice = "No completions";
    }
    void receive() {
        if (!language)
            return;
        for (auto& message : language->receive()) {
            try {
                if (message.contains("method")) {
                    publish(message.at("params"));
                    continue;
                }
                auto* text = active();
                if (!text || !message.contains("result") || message.at("result").is_null())
                    continue;
                int id = message.at("id").get<int>();
                auto& result = message.at("result");
                if (completion.matches(*text, id) && text->caret == completion.position)
                    complete(*text, result);
                if (hover.matches(*text, id) && hover.position == hoverAt)
                    tip = plain(result.at("contents"));
                if (signature.matches(*text, id)) {
                    auto& signatures = result.at("signatures");
                    if (!signatures.empty())
                        help =
                            signatures.at(result.value("activeSignature", 0)).at("label").get<std::string>();
                    if (completion.id && !options.empty())
                        rankOptions(*text);
                }
                if (id == symbolQuery.id && text->file == symbolQuery.file &&
                    text->version == symbolQuery.version) {
                    symbols.clear();
                    auto flatten = [&](auto& self, const Json& list, int depth) -> void {
                        if (!list.is_array())
                            return;
                        for (auto& item : list) {
                            int line = 0, column = 0;
                            if (item.contains("selectionRange")) {
                                line = item.at("selectionRange").at("start").value("line", 0);
                                column = item.at("selectionRange").at("start").value("character", 0);
                            } else if (item.contains("location")) {
                                auto& start = item.at("location").at("range").at("start");
                                line = start.value("line", 0);
                                column = start.value("character", 0);
                            }
                            symbols.push_back({item.value("name", ""), line, column, depth});
                            if (item.contains("children"))
                                self(self, item.at("children"), depth + 1);
                        }
                    };
                    flatten(flatten, result, 0);
                }
                if (lookup.matches(*text, id)) {
                    locations.clear();
                    Json list = result.is_array() ? result : Json::array({result});
                    for (auto& location : list) {
                        auto file = path(location.at("uri").get<std::string>());
                        if (file != resourceRoot() / "include/Vaelith.hpp" &&
                            assetPath(root, file.lexically_relative(root)).empty())
                            continue;
                        auto& start = location.at("range").at("start");
                        locations.push_back(
                            {file, start.value("line", 0), start.value("character", 0), 0, "", false});
                    }
                    if (locations.empty())
                        notice = "No project locations";
                    else if (!refs && locations.size() == 1)
                        open(locations.front().file, locations.front().line + 1,
                             locations.front().column + 1);
                    else
                        nav = true;
                }
            } catch (const std::exception& e) {
                notice = e.what();
            }
        }
    }
    void accept(Text& text) {
        if (options.empty())
            return;
        auto& choice = options[selected];
        std::string value = choice.insert;
        int target = choice.begin + int(value.size());
        if (value.ends_with("()") && choice.label.contains('(') && !choice.label.contains("()"))
            --target;
        if (value.ends_with("()") && text.source[choice.end] == '(') {
            value.resize(value.size() - 2);
            target = choice.begin + int(value.size()) + 1;
        }
        text.replace(choice.begin, choice.end, value, target);
        accepted = true;
        clearSuggestions();
    }
    void selectMatch(Text& text, bool reverse = false) {
        if (find.empty())
            return;
        size_t position;
        if (reverse) {
            position = text.first() ? text.source.rfind(find, text.first() - 1) : std::string::npos;
            if (position == std::string::npos)
                position = text.source.rfind(find);
        } else {
            position = text.source.find(find, text.last());
            if (position == std::string::npos)
                position = text.source.find(find);
        }
        if (position == std::string::npos)
            notice = "No match";
        else {
            text.anchor = int(position);
            text.move(int(position + find.size()), true);
            follow = true;
            notice.clear();
        }
    }
    void keyboard(Text& text);
    void canvas(Text& text);
    void searchBar(Text& text);
    void dialogs();
    void apply(const FileChange& change);
    void symbolsPanel(Text& text);
    void draw();
};

void Code::Impl::keyboard(Text& text) {
    auto& io = ImGui::GetIO();
    auto key = [](ImGuiKey button) { return ImGui::IsKeyPressed(button); };
    auto action = [&](Action button) { return ImGui::IsKeyChordPressed(shortcuts[button]); };
    if (action(Save)) {
        try {
            saveActive();
        } catch (const std::exception& e) {
            error(e.what());
            notice = e.what();
        }
        return;
    }
    if (action(SaveAll)) {
        trySave();
        return;
    }
    if (!text.readOnly && action(Format)) {
        formatTab(text, false);
        return;
    }
    if (!text.readOnly && action(FormatSelection)) {
        formatTab(text, true);
        return;
    }
    if (action(Search)) {
        search = searchFocus = true;
        if (text.first() != text.last())
            find = text.source.substr(text.first(), text.last() - text.first());
        return;
    }
    if (action(Files)) {
        filePicker = true;
        return;
    }
    if (action(Definition) || action(References)) {
        refs = action(References);
        lookup = request(text, refs ? "textDocument/references" : "textDocument/definition", text.caret);
        return;
    }
    if (action(Signature))
        signature = request(text, "textDocument/signatureHelp", text.caret);
    if (!text.readOnly && action(Complete)) {
        clearSuggestions();
        completeAt = ImGui::GetTime();
        return;
    }
    if (key(ImGuiKey_Escape)) {
        clearSuggestions();
        help.clear();
        search = false;
        return;
    }
    if (!options.empty()) {
        if (key(ImGuiKey_DownArrow) || key(ImGuiKey_UpArrow) || key(ImGuiKey_PageDown) ||
            key(ImGuiKey_PageUp)) {
            int amount = int(options.size());
            int step = key(ImGuiKey_PageDown) || key(ImGuiKey_PageUp) ? 8 : 1;
            if (key(ImGuiKey_UpArrow) || key(ImGuiKey_PageUp))
                step = -step;
            selected = (selected + amount + step) % amount;
            return;
        }
        if (key(ImGuiKey_Tab) || key(ImGuiKey_Enter) || key(ImGuiKey_KeypadEnter)) {
            accept(text);
            return;
        }
    }
    int row = text.row(text.caret);
    auto move = [&](int position) { text.move(position, io.KeyShift); };
    if (io.KeyCtrl && key(ImGuiKey_A)) {
        text.anchor = 0;
        text.move(int(text.source.size()), true);
    } else if (io.KeyCtrl && (key(ImGuiKey_C) || key(ImGuiKey_X))) {
        if (text.first() != text.last()) {
            ImGui::SetClipboardText(text.source.substr(text.first(), text.last() - text.first()).c_str());
            if (!text.readOnly && key(ImGuiKey_X))
                text.insert("");
        }
    } else if (!text.readOnly && io.KeyCtrl && key(ImGuiKey_V)) {
        if (auto data = ImGui::GetClipboardText())
            text.insert(normalize(data));
    } else if (io.KeyCtrl && (key(ImGuiKey_Z) || key(ImGuiKey_Y))) {
        text.step(key(ImGuiKey_Y) || io.KeyShift);
    } else if (key(ImGuiKey_LeftArrow) || key(ImGuiKey_RightArrow)) {
        bool left = key(ImGuiKey_LeftArrow);
        if (!io.KeyShift && text.first() != text.last())
            move(left ? text.first() : text.last());
        else if (io.KeyCtrl)
            move(text.word(text.caret, left ? -1 : 1));
        else
            move(left ? text.previous(text.caret) : text.next(text.caret));
    } else if (key(ImGuiKey_UpArrow) || key(ImGuiKey_DownArrow) || key(ImGuiKey_PageUp) ||
               key(ImGuiKey_PageDown)) {
        int step = key(ImGuiKey_UpArrow) ? -1 : key(ImGuiKey_DownArrow) ? 1 : key(ImGuiKey_PageUp) ? -20 : 20;
        int column = text.preferred < 0 ? text.caret - text.lines[row] : text.preferred;
        move(text.offset(row + step, column));
        text.preferred = column;
    } else if (key(ImGuiKey_Home))
        move(io.KeyCtrl ? 0 : text.lines[row]);
    else if (key(ImGuiKey_End))
        move(io.KeyCtrl ? int(text.source.size()) : text.end(row));
    else if (text.readOnly)
        return;
    else if (key(ImGuiKey_Delete) || key(ImGuiKey_Backspace)) {
        bool back = key(ImGuiKey_Backspace);
        if (text.first() != text.last())
            text.insert("");
        else if (back && text.caret > 0) {
            int begin = io.KeyCtrl ? text.word(text.caret, -1) : text.previous(text.caret);
            int end = text.caret;
            if (!io.KeyCtrl && text.brackets.contains(begin) && text.brackets.at(begin) == end)
                ++end;
            text.replace(begin, end, "");
        } else if (!back && text.caret < int(text.source.size())) {
            text.replace(text.caret, io.KeyCtrl ? text.word(text.caret, 1) : text.next(text.caret), "");
        }
    } else if (key(ImGuiKey_Enter) || key(ImGuiKey_KeypadEnter))
        text.type('\n');
    else if (key(ImGuiKey_Tab))
        text.insert("    ");
    else if (!io.KeyCtrl && !io.KeyAlt) {
        for (auto c : io.InputQueueCharacters) {
            if (c < 32 || c == 127)
                continue;
            if (c < 128)
                text.type(char(c));
            else {
                char utf[5];
                text.insert(ImTextCharToUtf8(utf, c));
            }
        }
        io.InputQueueCharacters.resize(0);
    }
}

void Code::Impl::canvas(Text& text) {
    ImGui::PushFont(ui::mono);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::base);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    auto height = ImGui::GetTextLineHeight();
    float width = ImGui::CalcTextSize("M").x;
    const float gutter = std::max(4.f, float(std::to_string(text.lines.size()).size() + 2)) * width;
    ImGui::SetNextWindowContentSize({gutter + width * (text.longest + 2), height * (text.lines.size() + 1)});
    if (!ImGui::BeginChild(text.file.c_str(), {0, -ImGui::GetFrameHeightWithSpacing()}, 0,
                           ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_AlwaysVerticalScrollbar)) {
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        ImGui::PopFont();
        return;
    }
    auto& io = ImGui::GetIO();
    auto* out = ImGui::GetWindowDrawList();
    auto start = ImGui::GetCursorScreenPos();
    auto clip = ImGui::GetCurrentWindowRead()->InnerClipRect;
    float left = clip.Min.x + gutter;
    float x = start.x + gutter;
    auto point = [&](int position) {
        int line = text.row(position);
        auto begin = text.source.data() + text.lines[line];
        return ImVec2{x + ImGui::CalcTextSize(begin, text.source.data() + position, false).x,
                      start.y + height * line};
    };
    auto hit = [&](ImVec2 mouse) {
        int row = std::clamp(int((mouse.y - start.y) / height), 0, int(text.lines.size()) - 1);
        int begin = text.lines[row], end = text.end(row);
        if (mouse.x < left)
            return begin;
        const char* data = text.source.data();
        const char* endPtr = nullptr;
        ImGui::GetFont()->CalcTextSizeA(height, std::max(mouse.x - x + width * .5f, 0.01f), 0, data + begin,
                                        data + end, &endPtr);
        return int(endPtr - data);
    };
    if (focus) {
        ImGui::SetWindowFocus();
        focus = false;
    }
    auto caret = point(text.caret);
    float menuWidth = std::min(530.f, clip.GetWidth() - gutter);
    int visible = std::min(8, int(options.size()));
    int top = std::max(0, selected - visible + 1);
    float itemHeight = height + 5;
    float menuHeight = visible * itemHeight;
    float menuX = std::clamp(caret.x, left, std::max(left, clip.Max.x - menuWidth));
    float menuY = caret.y + height + 2;
    if (menuY + menuHeight > clip.Max.y)
        menuY = std::max(clip.Min.y, caret.y - menuHeight);
    bool overList =
        visible && ImRect(menuX, menuY, menuX + menuWidth, menuY + menuHeight).Contains(io.MousePos);
    bool over = ImGui::IsWindowHovered() && clip.Contains(io.MousePos);
    bool focused = ImGui::IsWindowFocused() && !ImGui::IsAnyItemActive();
    int version = text.version, position = text.caret;
    accepted = false;
    if (overList && io.MouseWheel != 0 && !options.empty())
        selected = std::clamp(selected - int(std::copysign(1.f, io.MouseWheel)), 0, int(options.size()) - 1);
    if (over && ImGui::IsMouseClicked(0)) {
        ImGui::SetWindowFocus();
        focused = true;
        if (overList) {
            selected = std::clamp(top + int((io.MousePos.y - menuY) / itemHeight), 0, int(options.size()) - 1);
            accept(text);
        } else {
            text.move(hit(io.MousePos), io.KeyShift);
            if (ImGui::IsMouseDoubleClicked(0)) {
                text.anchor = text.word(text.caret, -1);
                text.move(text.word(text.anchor, 1), true);
            }
            clearSuggestions();
            drag = true;
        }
    }
    if (!io.MouseDown[0])
        drag = false;
    if (drag && ImGui::IsMouseDragging(0))
        text.move(hit(io.MousePos), true);
    if (focused) {
        ImGui::SetNextFrameWantCaptureKeyboard(true);
        GImGui->WantTextInputNextFrame = 1;
        keyboard(text);
    }
    if (version != text.version || position != text.caret) {
        follow = true;
        if (version != text.version) {
            changed(text);
            char last = text.caret ? text.source[text.caret - 1] : 0;
            if (last == '(' || last == ',')
                signature = request(text, "textDocument/signatureHelp", text.caret);
            bool member = last == '.' || (text.caret > 1 && (text.source.substr(text.caret - 2, 2) == "::" ||
                                                             text.source.substr(text.caret - 2, 2) == "->"));
            bool word = std::isalnum((unsigned char)last) || last == '_';
            if (!accepted && (member || last == '(' || last == ',' || word)) {
                help.clear();
                rankOptions(text);
                completeAt = ImGui::GetTime() + (member ? .04 : .12);
                retries = 0;
            } else {
                clearSuggestions();
                help.clear();
            }
        } else {
            clearSuggestions();
            help.clear();
        }
        caret = point(text.caret);
    }
    if (focused && completeAt >= 0 && ImGui::GetTime() >= completeAt) {
        completion = request(text, "textDocument/completion", text.caret);
        completeAt = -1;
    }
    if (follow) {
        if (caret.y < clip.Min.y)
            ImGui::SetScrollY(caret.y - start.y);
        if (caret.y + height > clip.Max.y)
            ImGui::SetScrollY(caret.y - start.y + height - clip.GetHeight());
        if (caret.x < left)
            ImGui::SetScrollX(caret.x - x);
        if (caret.x + width > clip.Max.x)
            ImGui::SetScrollX(caret.x - start.x + width - clip.GetWidth());
        follow = false;
    }
    if (over && !overList && io.MousePos.x >= left && !drag && options.empty()) {
        auto at = hit(io.MousePos);
        if (at != hoverAt) {
            hoverAt = at;
            hoverTime = ImGui::GetTime();
            tip.clear();
        } else if (ImGui::GetTime() - hoverTime > .55 && hover.position != at)
            hover = request(text, "textDocument/hover", at);
        if (!tip.empty())
            ImGui::SetTooltip("%s", tip.c_str());
    } else {
        tip.clear();
        hover = {};
        hoverAt = -1;
    }
    int first = std::max(0, int((clip.Min.y - start.y) / height));
    int last = std::min(int(text.lines.size()), int((clip.Max.y - start.y) / height) + 1);
    int pair = text.brackets.contains(text.caret) ? text.caret : text.caret - 1;
    int match = text.brackets.contains(pair) ? text.brackets.at(pair) : -1;
    out->PushClipRect({left, clip.Min.y}, clip.Max, true);
    int row = text.row(text.caret);
    out->AddRectFilled({left, caret.y}, {clip.Max.x, caret.y + height}, ui::panel);
    for (int r = first; r < last; ++r) {
        int begin = text.lines[r], end = text.end(r);
        auto y = start.y + r * height;
        int from = std::max(begin, text.first()), to = std::min(end, text.last());
        if (text.first() != text.last() && from <= to) {
            float right = point(to).x + (text.last() > end ? width : 0);
            out->AddRectFilled({point(from).x, y}, {right, y + height}, ui::selection);
        }
        for (int p : {pair, match})
            if (match >= 0 && begin <= p && p < end) {
                auto pos = point(p);
                out->AddRectFilled(pos, {pos.x + width, pos.y + height}, ui::selection);
            }
        auto token = std::lower_bound(text.tokens.begin(), text.tokens.end(), begin,
                                      [](auto& t, int index) { return t.end <= index; });
        float at = x;
        auto data = text.source.data();
        while (token != text.tokens.end() && token->begin < end) {
            int a = std::max(token->begin, begin), b = std::min(token->end, end);
            out->AddText({at, y}, token->color, data + a, data + b);
            at += ImGui::CalcTextSize(data + a, data + b, false).x;
            ++token;
        }
    }
    auto underline = [&](const std::vector<Problem>& list) {
        for (auto& d : list) {
            if (d.file != text.file || d.line < first || d.line >= last)
                continue;
            auto p = point(text.offset(d.line, d.column));
            p.y += height - 1;
            float end = std::max(p.x + width, point(text.offset(d.line, d.finish)).x);
            out->AddLine(p, {end, p.y}, d.warning ? ui::orange : ui::red, 1.5f);
            if (over && io.MousePos.y >= p.y - height && io.MousePos.y <= p.y + 2 && io.MousePos.x >= p.x &&
                io.MousePos.x <= end)
                ImGui::SetTooltip("%s", d.message.c_str());
        }
    };
    underline(diagnostics);
    underline(compiler);
    if (focused)
        out->AddLine(caret, {caret.x, caret.y + height}, ui::caret, 1.5f);
    out->PopClipRect();
    out->AddRectFilled(clip.Min, {left, clip.Max.y}, ui::panel);
    for (int r = first; r < last; r++) {
        auto label = std::to_string(r + 1);
        out->AddText({left - width - ImGui::CalcTextSize(label.c_str()).x, start.y + r * height},
                     row == r ? ui::text : ui::muted, label.c_str());
    }
    if (!help.empty() && options.empty()) {
        auto size = ImGui::CalcTextSize(help.c_str());
        float box = std::min(size.x + 16, menuWidth);
        float y = caret.y - size.y - 10;
        if (y < clip.Min.y)
            y = caret.y + height + 4;
        out->AddRectFilled({menuX, y}, {menuX + box, y + size.y + 8}, ui::control, 2);
        out->AddRect({menuX, y}, {menuX + box, y + size.y + 8}, ui::rule, 2);
        ui::elide(help, {menuX + 8, y + 4}, box - 12, ui::text);
    }
    if (!options.empty()) {
        out->AddRectFilled({menuX, menuY}, {menuX + menuWidth, menuY + menuHeight}, ui::control, 2);
        out->AddRect({menuX, menuY}, {menuX + menuWidth, menuY + menuHeight}, ui::rule, 2);
        out->PushClipRect({menuX, menuY}, {menuX + menuWidth, menuY + menuHeight}, true);
        for (int i = 0; i < visible; i++) {
            auto& item = options[top + i];
            float y = menuY + i * itemHeight;
            if (top + i == selected) {
                out->AddRectFilled({menuX + 1, y}, {menuX + menuWidth - 1, y + itemHeight}, ui::selection);
                out->AddRectFilled({menuX + 1, y}, {menuX + 3, y + itemHeight}, ui::mark);
            }
            out->AddText({menuX + 10, y + 2}, ui::text, item.label.c_str());
            float detail = menuX + ImGui::CalcTextSize(item.label.c_str()).x + 22;
            if (detail < menuX + menuWidth - 8)
                ui::elide(item.detail, {detail, y + 2}, menuX + menuWidth - detail - 8, ui::muted);
        }
        out->PopClipRect();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    ImGui::PopFont();
    ImGui::TextDisabled("Ln %d   Col %d     %s%s", row + 1, text.caret - text.lines[row] + 1,
                        language->status().c_str(), text.readOnly ? "    Read only" : "");
    ImGui::SameLine();
    ImGui::TextUnformatted(help.empty() ? notice.c_str() : help.c_str());
}

void Code::Impl::searchBar(Text& text) {
    if (searchFocus) {
        ImGui::SetKeyboardFocusHere();
        searchFocus = false;
    }
    ImGui::SetNextItemWidth(std::max(80.f, ImGui::GetContentRegionAvail().x - 230));
    bool submit = ImGui::InputTextWithHint("##find", "Find", &find, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button("Previous"))
        selectMatch(text, true);
    ImGui::SameLine();
    if (ImGui::Button("Next") || submit)
        selectMatch(text);
    ImGui::SameLine();
    if (ImGui::Button("Close")) {
        search = false;
        focus = true;
    }
    if (text.readOnly)
        return;
    ImGui::SetNextItemWidth(std::max(80.f, ImGui::GetContentRegionAvail().x - 230));
    ImGui::InputTextWithHint("##replacement", "Replace with", &replacement);
    ImGui::SameLine();
    if (ImGui::Button("Replace") && !find.empty()) {
        if (text.source.substr(text.first(), text.last() - text.first()) == find) {
            text.insert(replacement);
            changed(text);
        }
        selectMatch(text);
    }
    ImGui::SameLine();
    if (ImGui::Button("Replace all") && !find.empty()) {
        std::string source = text.source;
        for (size_t p = 0; (p = source.find(find, p)) != std::string::npos; p += replacement.size())
            source.replace(p, find.size(), replacement);
        if (source != text.source) {
            text.replace(0, int(text.source.size()), source, 0);
            changed(text);
        }
    }
}
void Code::Impl::dialogs() {
    if (filePicker) {
        files = listCodeFiles(root);
        filter.clear();
        ImGui::OpenPopup("Open source");
        filePicker = false;
    }
    ImGui::SetNextWindowSize({540, 380}, ImGuiCond_Appearing);
    if (ImGui::BeginPopup("Open source")) {
        if (ImGui::IsWindowAppearing())
            ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(-1);
        bool submit = ImGui::InputTextWithHint("##file", "Search project files", &filter,
                                               ImGuiInputTextFlags_EnterReturnsTrue);
        for (auto& file : files) {
            auto name = file.lexically_relative(root).string();
            if (ui::contains(name, filter) && (ImGui::Selectable(name.c_str()) || submit)) {
                open(file, 0, 0);
                ImGui::CloseCurrentPopup();
                break;
            }
        }
        ImGui::EndPopup();
    }
    if (nav) {
        ImGui::OpenPopup("Locations");
        nav = false;
    }
    if (ImGui::BeginPopup("Locations")) {
        for (auto& location : locations) {
            auto name = std::format("{}:{}:{}", location.file.lexically_relative(root).string(),
                                    location.line + 1, location.column + 1);
            if (ImGui::Selectable(name.c_str()))
                open(location.file, location.line + 1, location.column + 1);
        }
        ImGui::EndPopup();
    }
    if (settings) {
        ImGui::OpenPopup("Code shortcuts");
        binding = -1;
        settings = false;
    }
    if (ImGui::BeginPopup("Code shortcuts")) {
        for (int i = 0; i < Count; i++) {
            ImGui::PushID(i);
            ImGui::TextUnformatted(labels[i]);
            ImGui::SameLine(180);
            if (ImGui::Button(binding == i ? "Press shortcut" : ImGui::GetKeyChordName(shortcuts[i]),
                              {155, 0}))
                binding = i;
            ImGui::PopID();
        }
        if (binding >= 0) {
            auto mods = ImGui::GetIO().KeyMods;
            for (int i = ImGuiKey_Tab; i <= ImGuiKey_F24; i++) {
                if (!ImGui::IsKeyPressed(ImGuiKey(i), false))
                    continue;
                if (!mods && i < ImGuiKey_F1)
                    break;
                int chord = mods | i;
                auto duplicate = std::ranges::find(shortcuts, chord);
                if (duplicate != shortcuts.end())
                    *duplicate = shortcuts[binding];
                shortcuts[binding] = chord;
                binding = -1;
                break;
            }
        }
        if (ImGui::Button("Reset"))
            std::ranges::copy(defaults, shortcuts.begin());
        ImGui::SameLine();
        if (ImGui::Button("Apply")) {
            writeText(preferencesDir() / "code-shortcuts.json", Json(shortcuts).dump());
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!closeFile.empty())
        ImGui::OpenPopup("Unsaved script");
    if (ImGui::BeginPopupModal("Unsaved script", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Save changes to %s?", closeFile.filename().c_str());
        if (ImGui::Button("Save all and close") && trySave()) {
            close(closeFile);
            closeFile.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard")) {
            close(closeFile);
            closeFile.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            closeFile.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}
void Code::Impl::apply(const FileChange& change) {
    if (change.kind == FileChange::Kind::Attach || change.from.empty())
        return;
    auto affects = [&](const fs::path& file) {
        if (file == change.from)
            return true;
        auto relative = file.lexically_relative(change.from);
        return !relative.empty() && *relative.begin() != "..";
    };
    auto mapped = [&](const fs::path& file) {
        if (file == change.from)
            return change.to;
        return change.to / file.lexically_relative(change.from);
    };
    if (change.kind == FileChange::Kind::Removed) {
        std::vector<fs::path> closing;
        for (auto& tab : tabs)
            if (affects(tab.file))
                closing.push_back(tab.file);
        for (auto& file : closing)
            close(file);
        return;
    }
    for (auto& tab : tabs) {
        if (!affects(tab.file))
            continue;
        auto next = mapped(tab.file);
        if (semantic(tab.file))
            language->notify("textDocument/didClose", {{"textDocument", {{"uri", uri(tab.file)}}}});
        if (current == tab.file)
            current = next;
        tab.file = next;
        if (language && isCppSource(next))
            language->notify("textDocument/didOpen",
                             {{"textDocument",
                               {{"uri", uri(next)},
                                {"languageId", "cpp"},
                                {"version", tab.version},
                                {"text", tab.source}}}});
    }
}
void Code::Impl::symbolsPanel(Text& text) {
    ImGui::BeginChild("Symbols", {symbolWidth, 0}, ImGuiChildFlags_Borders);
    ui::caption("Symbols");
    if (symbolFile != text.file)
        symbols.clear();
    if (language && isCppSource(text.file) &&
        (symbolFile != text.file || symbolVersion != text.version) &&
        ImGui::GetTime() - symbolRequested > 0.35) {
        symbolQuery = {language->request("textDocument/documentSymbol",
                                         {{"textDocument", {{"uri", uri(text.file)}}}}),
                       text.version, 0, text.file};
        symbolRequested = ImGui::GetTime();
        symbolFile = text.file;
        symbolVersion = text.version;
    }
    if (symbols.empty())
        ImGui::TextDisabled(language ? "No symbols yet" : "Open a C++ file for symbols");
    for (int i = 0; i < int(symbols.size()); ++i) {
        auto& item = symbols[i];
        ImGui::PushID(i);
        std::string label(std::min(item.depth, 8) * 2, ' ');
        label += item.name;
        if (ImGui::Selectable(label.c_str())) {
            text.move(text.offset(item.line, item.column));
            follow = focus = true;
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
}
void Code::Impl::draw() {
    if (ui::tool(ui::Icon::Folder, "Project files", showExplorer))
        showExplorer = !showExplorer;
    ImGui::SameLine();
    if (ImGui::Button("Open"))
        filePicker = true;
    ImGui::SameLine();
    if (ImGui::Button("Save"))
        try {
            saveActive();
        } catch (const std::exception& e) {
            notice = e.what();
        }
    ImGui::SameLine();
    if (ImGui::Button("Save all"))
        trySave();
    ImGui::SameLine();
    if (ImGui::Button("Format"))
        if (auto* tab = active())
            formatTab(*tab, false);
    ImGui::SameLine();
    if (ImGui::Button("Find"))
        search = searchFocus = true;
    ImGui::SameLine();
    if (ImGui::Button("Symbols", {0, 0}))
        showSymbols = !showSymbols;
    ImGui::SameLine();
    if (ImGui::Button("Shortcuts"))
        settings = true;
    float side = showSymbols ? symbolWidth + 6 : 0;
    ImGui::BeginChild("Code body", {0, 0}, ImGuiChildFlags_None);
    if (showExplorer) {
        ImGui::BeginChild("Project files", {explorerWidth, 0}, ImGuiChildFlags_Borders);
        explorer.draw(current);
        ImGui::EndChild();
        ImGui::SameLine(0, 0);
        ImGui::PushStyleColor(ImGuiCol_Button, ui::rule);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ui::hover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ui::hover);
        ImGui::Button("##explorer-split", {4, -1});
        if (ImGui::IsItemActive())
            explorerWidth = std::clamp(explorerWidth + ImGui::GetIO().MouseDelta.x, 160.f, 480.f);
        ImGui::PopStyleColor(3);
        ImGui::SameLine(0, 0);
    }
    ImGui::BeginChild("Editor surface", {showSymbols ? -side : 0, 0}, ImGuiChildFlags_None);
    fs::path closing;
    if (ImGui::BeginTabBar("Sources", ImGuiTabBarFlags_FittingPolicyScroll)) {
        for (auto& tab : tabs) {
            bool shown = true;
            auto label = tab.file.filename().string() + "###" + tab.file.string();
            ImGuiTabItemFlags flags =
                tab.dirty() ? ImGuiTabItemFlags_UnsavedDocument : ImGuiTabItemFlags_None;
            if (tab.file == current && focus)
                flags |= ImGuiTabItemFlags_SetSelected;
            if (ImGui::BeginTabItem(label.c_str(), &shown, flags)) {
                if (current != tab.file && !focus) {
                    current = tab.file;
                    clearSuggestions();
                    follow = focus = true;
                }
                ImGui::EndTabItem();
            }
            if (!shown)
                closing = tab.file;
        }
        ImGui::EndTabBar();
    }
    if (!closing.empty()) {
        auto it = std::ranges::find(tabs, closing, &Text::file);
        if (it->dirty())
            closeFile = closing;
        else
            close(closing);
    }
    if (auto* text = active()) {
        if (search)
            searchBar(*text);
        canvas(*text);
        if (showSymbols) {
            ImGui::EndChild();
            ImGui::SameLine(0, 0);
            symbolsPanel(*text);
        } else
            ImGui::EndChild();
    } else {
        ImGui::TextDisabled("Select a script in the project list, or create one.");
        ImGui::EndChild();
    }
    ImGui::EndChild();
    if (auto file = explorer.takeOpen(); !file.empty())
        open(file, 0, 0);
    if (explorer.takeMutated()) {
        try {
            writeCompilationDatabase(root);
        } catch (const std::exception& e) {
            notice = e.what();
        }
    }
    if (auto change = explorer.takeChange(); change.kind != FileChange::Kind::None) {
        apply(change);
        pendingChange = change;
    }
    dialogs();
}
Code::Code() : impl(std::make_unique<Impl>()) {}
Code::~Code() = default;
void Code::reset(const fs::path& assets) {
    impl = std::make_unique<Impl>();
    if (!assets.empty()) {
        impl->root = fs::absolute(assets).lexically_normal();
        impl->explorer.setRoot(impl->root);
        impl->explorer.refresh(true);
    }
}
FileChange Code::takeChange() {
    return std::exchange(impl->pendingChange, {});
}
std::vector<fs::path> Code::sources() const {
    return impl->explorer.files();
}
void Code::open(const fs::path& file, int line, int column) {
    impl->open(file, line, column);
}
bool Code::dirty() const {
    return std::ranges::any_of(impl->tabs, [](auto& tab) { return tab.dirty(); });
}
void Code::formatOnSave(bool enabled) {
    impl->formatOnSave = enabled;
}
void Code::saveAll() {
    impl->save();
}
void Code::panel(bool& shown) {
    impl->receive();
    if (ImGui::Begin("Code", &shown)) {
        try {
            impl->draw();
        } catch (const std::exception& e) {
            impl->notice = e.what();
            error(e.what());
        }
    }
    ImGui::End();
}
void Code::output(bool& shown) {
    if (ImGui::Begin("Build output", &shown)) {
        if (impl->buildLog.empty())
            ImGui::TextDisabled("No build output");
        else {
            ImGui::PushFont(ui::mono);
            ImGui::TextUnformatted(impl->buildLog.c_str());
            ImGui::PopFont();
        }
    }
    ImGui::End();
}
void Code::buildOutput(const std::string& output) {
    impl->buildLog = output;
    impl->compiler.clear();
    // GCC prints one diagnostic per line, followed by source and caret lines.
    std::string_view remaining = output;
    while (!remaining.empty()) {
        auto newline = remaining.find('\n');
        auto row = remaining.substr(0, newline);
        remaining.remove_prefix(newline == remaining.npos ? remaining.size() : newline + 1);
        auto p = row.find(": error: ");
        bool warning = false;
        if (p == row.npos)
            p = row.find(": fatal error: ");
        if (p == row.npos) {
            p = row.find(": warning: ");
            warning = true;
        }
        if (p == row.npos)
            continue;
        auto location = row.substr(0, p);
        auto last = location.rfind(':');
        if (last == location.npos || last == 0)
            continue;
        auto first = location.rfind(':', last - 1);
        if (first == location.npos)
            continue;
        int line = 0, column = 0;
        if (std::from_chars(location.data() + first + 1, location.data() + last, line).ec != std::errc{} ||
            std::from_chars(location.data() + last + 1, location.data() + p, column).ec != std::errc{} ||
            line <= 0 || column <= 0)
            continue;
        fs::path file = location.substr(0, first);
        if (file.is_relative())
            file = impl->root / file;
        auto message = row.substr(row.find(": ", p + 2) + 2);
        impl->compiler.push_back({file, line - 1, column - 1, column - 1, std::string(message), warning});
    }
}
void Code::problems(bool& shown) {
    if (ImGui::Begin("Problems", &shown)) {
        if (impl->diagnostics.empty() && impl->compiler.empty())
            ImGui::TextDisabled("No problems");
        int id = 0;
        for (auto list : {&impl->compiler, &impl->diagnostics}) {
            for (auto& item : *list) {
                ImGui::PushID(id++);
                auto label = std::format("{}:{}:{}   {}", item.file.filename().string(), item.line + 1,
                                         item.column + 1, item.message);
                ImGui::PushStyleColor(ImGuiCol_Text, item.warning ? ui::orange : ui::red);
                if (ImGui::Selectable(label.c_str())) {
                    try {
                        open(item.file, item.line + 1, item.column + 1);
                        ImGui::SetWindowFocus("Code");
                    } catch (const std::exception& e) {
                        error(e.what());
                    }
                }
                ImGui::PopStyleColor();
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", item.message.c_str());
                ImGui::PopID();
            }
        }
    }
    ImGui::End();
}
} // namespace vaelith::editor
