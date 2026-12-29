#pragma once
#include "engine/core/Core.hpp"
#include <imgui.h>

namespace vaelith::editor::code {
struct Token {
    int begin, end;
    ImU32 color;
};
struct Text {
    fs::path file;
    std::string source, saved;
    bool crlf = false, readOnly = false;
    int caret = 0, anchor = 0, preferred = -1, version = 1;
    std::vector<int> lines;
    std::vector<Token> tokens;
    std::map<int, int> brackets;
    int longest = 0;
    struct Change {
        int begin, oldCaret, oldAnchor, newCaret;
        std::string removed, inserted;
    };
    std::vector<Change> undo, redo;
    void refresh();
    int row(int position) const;
    int end(int row) const;
    int offset(int row, int column) const;
    int previous(int position) const;
    int next(int position) const;
    int word(int position, int direction) const;
    void move(int position, bool selecting = false);
    void replace(int begin, int end, std::string_view value, int cursor = -1);
    void insert(std::string_view value, int cursor = -1);
    void type(char c);
    void step(bool forward);
    bool dirty() const { return source != saved; }
    int first() const { return std::min(caret, anchor); }
    int last() const { return std::max(caret, anchor); }
};
} // namespace vaelith::editor::code
