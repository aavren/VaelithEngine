#include "engine/core/Console.hpp"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <utility>

namespace vaelith {
namespace {
constexpr std::size_t maxOutputLines = 400, maxHistory = 100, maxInput = 512;
std::string trim(std::string_view text) {
    auto isSpace = [](unsigned char c) { return std::isspace(c) != 0; };
    while (!text.empty() && isSpace(static_cast<unsigned char>(text.front())))
        text.remove_prefix(1);
    while (!text.empty() && isSpace(static_cast<unsigned char>(text.back())))
        text.remove_suffix(1);
    return std::string(text);
}
// Spaces separate arguments. Single or double quotes group words, and a backslash
// escapes the next character inside or outside quotes.
std::vector<std::string> tokenize(std::string_view line) {
    std::vector<std::string> tokens;
    std::string token;
    bool quoted = false, have = false;
    char quote = 0;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quoted) {
            if (c == '\\' && i + 1 < line.size()) {
                token.push_back(line[++i]);
            } else if (c == quote) {
                quoted = false;
            } else {
                token.push_back(c);
            }
            have = true;
        } else if (c == '"' || c == '\'') {
            quoted = true;
            quote = c;
            have = true;
        } else if (c == '\\' && i + 1 < line.size()) {
            token.push_back(line[++i]);
            have = true;
        } else if (std::isspace(static_cast<unsigned char>(c))) {
            if (have) {
                tokens.push_back(std::move(token));
                token.clear();
                have = false;
            }
        } else {
            token.push_back(c);
            have = true;
        }
    }
    if (have)
        tokens.push_back(std::move(token));
    return tokens;
}
std::size_t previousCodepoint(std::string_view text, std::size_t position) {
    if (position == 0)
        return 0;
    --position;
    while (position > 0 && (static_cast<unsigned char>(text[position]) & 0xC0) == 0x80)
        --position;
    return position;
}
std::size_t nextCodepoint(std::string_view text, std::size_t position) {
    if (position >= text.size())
        return text.size();
    ++position;
    while (position < text.size() && (static_cast<unsigned char>(text[position]) & 0xC0) == 0x80)
        ++position;
    return position;
}
bool isSpace(char c) {
    return std::isspace(static_cast<unsigned char>(c)) != 0;
}
std::size_t wordStart(std::string_view text, std::size_t position) {
    while (position > 0 && isSpace(text[position - 1]))
        --position;
    while (position > 0 && !isSpace(text[position - 1]))
        --position;
    return position;
}
std::size_t wordEnd(std::string_view text, std::size_t position) {
    while (position < text.size() && isSpace(text[position]))
        ++position;
    while (position < text.size() && !isSpace(text[position]))
        ++position;
    return position;
}
std::string commonPrefix(const std::vector<std::string>& values) {
    if (values.empty())
        return {};
    std::string prefix = values.front();
    for (const auto& value : values) {
        std::size_t i = 0;
        while (i < prefix.size() && i < value.size() && prefix[i] == value[i])
            ++i;
        prefix.resize(i);
    }
    return prefix;
}
} // namespace

Console::Console() {
    bind("help", "help                     list commands and usage", [this](const std::vector<std::string>&) {
        auto sorted = commands;
        std::ranges::sort(sorted, [](const CommandEntry& a, const CommandEntry& b) { return a.name < b.name; });
        for (const auto& entry : sorted)
            print(entry.usage);
    });
    bind("clear", "clear                    clear console output", [this](const std::vector<std::string>&) {
        output.clear();
    });
}

void Console::setOpen(bool value) {
    open = value;
    if (!open) {
        current.clear();
        saved.clear();
        inputCaret = 0;
        historyIndex = entries.size();
    }
}

void Console::bind(std::string name, std::string usage, Command command, ArgumentCompletion completion) {
    if (name.empty() || !command)
        return;
    for (auto& entry : commands) {
        if (entry.name == name) {
            entry.usage = std::move(usage);
            entry.run = std::move(command);
            entry.complete = std::move(completion);
            return;
        }
    }
    commands.push_back({std::move(name), std::move(usage), std::move(command), std::move(completion)});
}

void Console::print(std::string text, Level level) {
    std::size_t start = 0;
    do {
        const auto end = text.find('\n', start);
        auto line = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (line.size() > 1024)
            line.resize(1024);
        output.push_back({level, std::move(line)});
        if (output.size() > maxOutputLines)
            output.erase(output.begin());
        if (end == std::string::npos)
            break;
        start = end + 1;
    } while (start <= text.size());
}

void Console::clear() {
    output.clear();
}

void Console::setLevelVisible(Level level, bool value) {
    const auto index = static_cast<std::size_t>(level);
    if (index < visible.size())
        visible[index] = value;
}

bool Console::levelVisible(Level level) const {
    const auto index = static_cast<std::size_t>(level);
    return index < visible.size() && visible[index];
}

bool Console::submit(std::string_view line) {
    auto text = trim(line);
    if (text.empty())
        return false;
    if (entries.empty() || entries.back() != text)
        entries.push_back(text);
    if (entries.size() > maxHistory)
        entries.erase(entries.begin());
    historyIndex = entries.size();
    print("> " + text);
    auto words = tokenize(text);
    if (words.empty())
        return false;
    const auto& name = words[0];
    std::vector<std::string> args(words.begin() + 1, words.end());
    for (const auto& entry : commands) {
        if (entry.name != name)
            continue;
        try {
            entry.run(args);
        } catch (const std::exception& e) {
            print("Error: " + std::string(e.what()), Level::Error);
        } catch (...) {
            print("Error: command failed", Level::Error);
        }
        return true;
    }
    print("Unknown command '" + name + "'. Type help for a list.", Level::Warning);
    return false;
}

std::vector<ConsoleLine> Console::wrapped(std::size_t columns) const {
    std::vector<ConsoleLine> result;
    if (columns < 8)
        columns = 8;
    for (const auto& line : output) {
        if (!levelVisible(line.level))
            continue;
        if (line.text.size() <= columns) {
            result.push_back(line);
            continue;
        }
        std::string_view rest = line.text;
        while (rest.size() > columns) {
            auto split = rest.rfind(' ', columns);
            if (split == std::string_view::npos || split < columns / 3)
                split = columns;
            // Avoid splitting in the middle of a UTF-8 sequence.
            while (split > 1 && split < rest.size() &&
                   (static_cast<unsigned char>(rest[split]) & 0xC0) == 0x80)
                --split;
            result.push_back({line.level, std::string(rest.substr(0, split))});
            rest.remove_prefix(split);
            while (!rest.empty() && rest.front() == ' ')
                rest.remove_prefix(1);
        }
        result.push_back({line.level, std::string(rest)});
    }
    return result;
}

std::vector<std::string> Console::completions(std::string_view prefix) const {
    std::vector<std::string> result;
    for (const auto& entry : commands)
        if (entry.name.starts_with(prefix))
            result.push_back(entry.name);
    std::ranges::sort(result);
    return result;
}

void Console::moveCaret(std::size_t target) {
    inputCaret = std::min(target, current.size());
    while (inputCaret > 0 && inputCaret < current.size() &&
           (static_cast<unsigned char>(current[inputCaret]) & 0xC0) == 0x80)
        --inputCaret;
}

void Console::eraseRange(std::size_t first, std::size_t last) {
    first = std::min(first, current.size());
    last = std::min(last, current.size());
    if (last <= first)
        return;
    current.erase(first, last - first);
    if (inputCaret > last)
        inputCaret -= last - first;
    else if (inputCaret > first)
        inputCaret = first;
    saved.clear();
}

void Console::insert(std::string_view text) {
    std::string added;
    const std::size_t capacity = maxInput - std::min(maxInput, current.size());
    added.reserve(std::min(capacity, text.size()));
    for (std::size_t i = 0; i < text.size();) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c < 32 || c == 127) {
            ++i;
            continue;
        }
        std::size_t length = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
        if (!length) {
            ++i;
            continue;
        }
        if (i + length > text.size()) {
            ++i;
            continue;
        }
        bool valid = true;
        for (std::size_t k = 1; k < length; ++k)
            if ((static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80) {
                valid = false;
                break;
            }
        if (!valid) {
            ++i;
            continue;
        }
        if (added.size() + length > capacity)
            break;
        added.append(text.substr(i, length));
        i += length;
    }
    if (added.empty())
        return;
    current.insert(inputCaret, added);
    inputCaret += added.size();
    saved.clear();
}

void Console::complete() {
    // Find the word ending at the caret and whether it is the command word.
    std::size_t start = inputCaret;
    while (start > 0 && !isSpace(current[start - 1]))
        --start;
    std::string_view prefix(current.data() + start, inputCaret - start);
    std::string_view before(current.data(), start);
    while (!before.empty() && isSpace(before.back()))
        before.remove_suffix(1);
    std::vector<std::string> matches;
    bool commandWord = before.empty();
    if (commandWord) {
        matches = completions(prefix);
    } else {
        auto tokens = tokenize(before);
        if (!tokens.empty()) {
            auto it = std::ranges::find_if(commands, [&](const CommandEntry& entry) {
                return entry.name == tokens.front();
            });
            if (it != commands.end() && it->complete) {
                const std::size_t argumentIndex = tokens.size() - 1;
                matches = it->complete(argumentIndex, prefix);
            }
        }
    }
    if (matches.empty())
        return;
    std::ranges::sort(matches);
    matches.erase(std::unique(matches.begin(), matches.end()), matches.end());
    std::string replacement;
    if (matches.size() == 1) {
        replacement = matches.front();
        if (commandWord)
            replacement.push_back(' ');
    } else {
        replacement = commonPrefix(matches);
        if (replacement.size() <= prefix.size())
            return; // Nothing unique to add.
    }
    if (current.size() - (inputCaret - start) + replacement.size() > maxInput)
        return;
    current.replace(start, inputCaret - start, replacement);
    inputCaret = start + replacement.size();
    saved.clear();
}

void Console::update(const Input& input) {
    if (!open)
        return;
    insert(input.text);
    const bool ctrl = input.keys[GLFW_KEY_LEFT_CONTROL] || input.keys[GLFW_KEY_RIGHT_CONTROL] ||
                      input.keys[GLFW_KEY_LEFT_SUPER] || input.keys[GLFW_KEY_RIGHT_SUPER];
    if (ctrl && input.pressed[GLFW_KEY_A]) {
        inputCaret = 0;
    } else if (ctrl && input.pressed[GLFW_KEY_E]) {
        inputCaret = current.size();
    } else if (ctrl && input.pressed[GLFW_KEY_U]) {
        eraseRange(0, inputCaret);
        inputCaret = 0;
    } else if (ctrl && input.pressed[GLFW_KEY_K]) {
        eraseRange(inputCaret, current.size());
    } else if (ctrl && input.pressed[GLFW_KEY_W]) {
        eraseRange(wordStart(current, inputCaret), inputCaret);
    } else if (input.pressed[GLFW_KEY_LEFT]) {
        moveCaret(ctrl ? wordStart(current, inputCaret) : previousCodepoint(current, inputCaret));
    } else if (input.pressed[GLFW_KEY_RIGHT]) {
        moveCaret(ctrl ? wordEnd(current, inputCaret) : nextCodepoint(current, inputCaret));
    } else if (input.pressed[GLFW_KEY_HOME]) {
        inputCaret = 0;
    } else if (input.pressed[GLFW_KEY_END]) {
        inputCaret = current.size();
    } else if (input.pressed[GLFW_KEY_BACKSPACE]) {
        if (inputCaret > 0) {
            std::size_t first = ctrl ? wordStart(current, inputCaret) : previousCodepoint(current, inputCaret);
            eraseRange(first, inputCaret);
        }
    } else if (input.pressed[GLFW_KEY_DELETE]) {
        if (inputCaret < current.size()) {
            std::size_t last = ctrl ? wordEnd(current, inputCaret) : nextCodepoint(current, inputCaret);
            eraseRange(inputCaret, last);
        }
    }
    if (input.pressed[GLFW_KEY_UP] && !entries.empty()) {
        if (historyIndex == entries.size())
            saved = current;
        if (historyIndex > 0) {
            --historyIndex;
            current = entries[historyIndex];
            inputCaret = current.size();
        }
    }
    if (input.pressed[GLFW_KEY_DOWN] && !entries.empty()) {
        if (historyIndex < entries.size()) {
            ++historyIndex;
            current = historyIndex == entries.size() ? saved : entries[historyIndex];
            inputCaret = current.size();
        }
    }
    if (input.pressed[GLFW_KEY_TAB]) {
        complete();
    }
    if (input.pressed[GLFW_KEY_ENTER] || input.pressed[GLFW_KEY_KP_ENTER]) {
        auto line = std::exchange(current, {});
        saved.clear();
        inputCaret = 0;
        submit(line);
        historyIndex = entries.size();
    }
}
} // namespace vaelith
