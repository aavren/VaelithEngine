#pragma once
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace vaelith::editor::code {

struct TextEdit {
    int offset = 0, length = 0;
    std::string text;
};

struct FormatResult {
    std::string text;
    int caret = 0, anchor = 0;
    bool changed = false, available = false;
    std::string notice;
};

// Map a position through clang-format replacements. Edits must be sorted by offset.
inline int mapOffset(int position, const std::vector<TextEdit>& edits) {
    int shift = 0;
    for (const auto& edit : edits) {
        if (position <= edit.offset)
            break;
        if (position >= edit.offset + edit.length)
            shift += int(edit.text.size()) - edit.length;
        else
            return edit.offset + int(edit.text.size()) + shift;
    }
    return position + shift;
}

inline std::string applyEdits(std::string source, std::vector<TextEdit> edits, int& caret, int& anchor) {
    std::ranges::sort(edits, {}, &TextEdit::offset);
    caret = mapOffset(std::clamp(caret, 0, int(source.size())), edits);
    anchor = mapOffset(std::clamp(anchor, 0, int(source.size())), edits);
    for (auto it = edits.rbegin(); it != edits.rend(); ++it) {
        if (it->offset < 0 || it->length < 0 || it->offset + it->length > int(source.size()))
            continue;
        source.replace(size_t(it->offset), size_t(it->length), it->text);
    }
    caret = std::clamp(caret, 0, int(source.size()));
    anchor = std::clamp(anchor, 0, int(source.size()));
    return source;
}

// lineBegin and lineEnd are 1-based and inclusive. Zero formats the whole buffer.
// An empty tool searches PATH for clang-format. A missing tool leaves the text unchanged.
FormatResult formatSource(const std::filesystem::path& filename, std::string source, int caret, int anchor,
                           int lineBegin = 0, int lineEnd = 0, const std::filesystem::path& tool = {});

} // namespace vaelith::editor::code
