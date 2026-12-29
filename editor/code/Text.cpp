#include "Text.hpp"
#include "editor/ui/Style.hpp"
#include <algorithm>
#include <cctype>
#include <unordered_set>

namespace vaelith::editor::code {
namespace {
constexpr ImU32 keyword = IM_COL32(168, 150, 184, 255), literal = IM_COL32(184, 164, 132, 255),
                comment = IM_COL32(110, 110, 110, 255), function = IM_COL32(206, 198, 186, 255),
                directive = IM_COL32(150, 138, 162, 255);
const std::unordered_set<std::string_view> keywords = {
    "alignas",       "alignof",     "and",       "and_eq",       "asm",       "auto",
    "bitand",        "bitor",       "bool",      "break",        "case",      "catch",
    "char",          "char8_t",     "char16_t",  "char32_t",     "class",     "compl",
    "concept",       "const",       "consteval", "constexpr",    "constinit", "const_cast",
    "continue",      "co_await",    "co_return", "co_yield",     "decltype",  "default",
    "delete",        "do",          "double",    "dynamic_cast", "else",      "enum",
    "explicit",      "export",      "extern",    "false",        "float",     "for",
    "friend",        "goto",        "if",        "import",       "inline",    "int",
    "long",          "module",      "mutable",   "namespace",    "new",       "noexcept",
    "not",           "not_eq",      "nullptr",   "operator",     "or",        "or_eq",
    "override",      "private",     "protected", "public",       "register",  "reinterpret_cast",
    "requires",      "return",      "short",     "signed",       "sizeof",    "static",
    "static_assert", "static_cast", "struct",    "switch",       "template",  "this",
    "thread_local",  "throw",       "true",      "try",          "typedef",   "typeid",
    "typename",      "union",       "unsigned",  "using",        "virtual",   "void",
    "volatile",      "wchar_t",     "while",     "xor",          "xor_eq",    "final"};
bool identifier(unsigned char c) {
    return std::isalnum(c) || c == '_' || c >= 128;
}
bool continuation(unsigned char c) {
    return (c & 0xC0) == 0x80;
}
} // namespace
void Text::refresh() {
    lines = {0};
    tokens.clear();
    brackets.clear();
    longest = 0;
    int length = 0;
    for (int i = 0; i < int(source.size()); i++) {
        if (source[i] == '\n') {
            lines.push_back(i + 1);
            longest = std::max(longest, length);
            length = 0;
        } else if (!continuation(source[i]))
            length += source[i] == '\t' ? 4 : 1;
    }
    longest = std::max(longest, length);
    std::vector<int> stack;
    const std::string_view input = source;
    const int size = int(input.size());
    for (int i = 0; i < size;) {
        const int begin = i;
        const char c = input[i++];
        ImU32 color = ui::text;
        if (c == '/' && input.substr(begin, 2) == "//") {
            color = comment;
            while (i < size && input[i] != '\n')
                ++i;
        } else if (c == '/' && input.substr(begin, 2) == "/*") {
            color = comment;
            auto stop = input.find("*/", i + 1);
            i = stop == input.npos ? size : int(stop) + 2;
        } else if (c == '"' || c == '\'') {
            color = literal;
            while (i < size && input[i] != '\n') {
                if (input[i++] == c)
                    break;
                if (input[i - 1] == '\\' && i < size)
                    ++i;
            }
        } else if (c == '#') {
            color = directive;
            while (i < size && input[i] != '\n')
                ++i;
        } else if (std::isdigit((unsigned char)c)) {
            color = literal;
            while (i < size && (identifier(input[i]) || input[i] == '.' || input[i] == '\''))
                ++i;
        } else if (identifier(c)) {
            while (i < size && identifier(input[i]))
                ++i;
            auto name = input.substr(begin, i - begin);
            if (keywords.contains(name))
                color = keyword;
            else if (i < size && input[i] == '(')
                color = function;
        } else if (std::string_view("([{").contains(c))
            stack.push_back(begin);
        else if (!stack.empty() && std::string_view(")]}").contains(c) &&
                 std::string_view(")]}").find(c) == std::string_view("([{").find(input[stack.back()])) {
            int open = stack.back();
            stack.pop_back();
            brackets[begin] = open;
            brackets[open] = begin;
        }
        if (!tokens.empty() && tokens.back().color == color)
            tokens.back().end = i;
        else
            tokens.push_back({begin, i, color});
    }
}
int Text::row(int position) const {
    return int(std::upper_bound(lines.begin(), lines.end(), position) - lines.begin()) - 1;
}
int Text::end(int r) const {
    return r + 1 < int(lines.size()) ? lines[r + 1] - 1 : int(source.size());
}
int Text::offset(int r, int column) const {
    r = std::clamp(r, 0, int(lines.size()) - 1);
    int position = std::clamp(lines[r] + column, lines[r], end(r));
    while (position > lines[r] && continuation(source[position]))
        --position;
    return position;
}
int Text::previous(int p) const {
    if (p > 0)
        --p;
    while (p > 0 && continuation(source[p]))
        --p;
    return p;
}
int Text::next(int p) const {
    if (p < int(source.size()))
        ++p;
    while (p < int(source.size()) && continuation(source[p]))
        ++p;
    return p;
}
int Text::word(int p, int direction) const {
    auto at = [&]() { return direction < 0 ? previous(p) : p; };
    auto available = [&]() { return direction < 0 ? p > 0 : p < int(source.size()); };
    auto advance = [&]() { p = direction < 0 ? previous(p) : next(p); };
    while (available() && std::isspace((unsigned char)source[at()]))
        advance();
    if (available()) {
        bool isWord = identifier(source[at()]);
        do
            advance();
        while (available() && !std::isspace((unsigned char)source[at()]) &&
               identifier(source[at()]) == isWord);
    }
    return p;
}
void Text::move(int position, bool selecting) {
    caret = std::clamp(position, 0, int(source.size()));
    if (!selecting)
        anchor = caret;
    preferred = -1;
}
void Text::replace(int begin, int finish, std::string_view value, int cursor) {
    if (cursor < 0)
        cursor = begin + int(value.size());
    Change change{begin, caret, anchor, cursor, source.substr(begin, finish - begin), std::string(value)};
    source.replace(begin, finish - begin, value);
    move(cursor);
    if (undo.size() >= 256)
        undo.erase(undo.begin());
    undo.push_back(std::move(change));
    redo.clear();
    ++version;
    refresh();
}
void Text::insert(std::string_view value, int cursor) {
    replace(first(), last(), value, cursor);
}
void Text::type(char c) {
    auto left = first(), right = last();
    if (c == '\n') {
        int start = lines[row(left)], indent = start;
        while (indent < left && (source[indent] == ' ' || source[indent] == '\t'))
            ++indent;
        std::string prefix = source.substr(start, indent - start);
        bool block = left > 0 && source[left - 1] == '{';
        std::string value = "\n" + prefix + (block ? "    " : "");
        int position = left + int(value.size());
        if (block && source[right] == '}')
            value += "\n" + prefix;
        insert(value, position);
        return;
    }
    constexpr std::string_view opening = "([{\"'", closing = ")]}\"'";
    if (left == right && source[right] == c && closing.contains(c)) {
        move(right + 1);
        return;
    }
    auto index = opening.find(c);
    if (index != opening.npos && (left != right || !identifier(source[right]))) {
        std::string value = std::string(1, c) + source.substr(left, right - left) + closing[index];
        insert(value, left + int(value.size()) - 1);
    } else
        insert(std::string_view(&c, 1));
}
void Text::step(bool forward) {
    auto& from = forward ? redo : undo;
    auto& to = forward ? undo : redo;
    if (from.empty())
        return;
    auto change = std::move(from.back());
    from.pop_back();
    auto& before = forward ? change.removed : change.inserted;
    auto& after = forward ? change.inserted : change.removed;
    source.replace(change.begin, before.size(), after);
    move(forward ? change.newCaret : change.oldCaret);
    if (!forward)
        anchor = change.oldAnchor;
    to.push_back(std::move(change));
    ++version;
    refresh();
}
} // namespace vaelith::editor::code
