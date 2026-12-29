#include "editor/code/Format.hpp"
#include "editor/code/Match.hpp"

#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace {
using vaelith::editor::code::FormatResult;
using vaelith::editor::code::TextEdit;
using vaelith::editor::code::applyEdits;
using vaelith::editor::code::formatSource;
using vaelith::editor::code::identifierScore;

void check(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}

void matching() {
    check(identifierScore("key_w", "KEY_W") > identifierScore("key_w", "KEY_WORLD"),
          "key_w prefers KEY_W");
    check(identifierScore("keycaps", "KEY_CAPS_LOCK") > 0, "keycaps matches KEY_CAPS_LOCK");
    check(identifierScore("key_caps", "KEY_CAPS_LOCK") > identifierScore("key_caps", "KEY_LEFT_SHIFT"),
          "underscore-aware key match");
    check(identifierScore("findobj", "FindObject") > identifierScore("findobj", "Find"),
          "findobj matches FindObject");
    check(identifierScore("fixedup", "FixedUpdate") > 0, "fixedup matches FixedUpdate");
    check(identifierScore("rot", "rotation") > identifierScore("rot", "Destroy"),
          "rot prefers rotation");
    check(identifierScore("kcl", "KEY_CAPS_LOCK") > 0, "acronym matches KEY_CAPS_LOCK");
    check(identifierScore("xyz", "KEY_W") == 0, "unrelated identifier is rejected");
    check(identifierScore("KEY_W", "KEY_W") > identifierScore("key_w", "KEY_W"),
          "exact capitalization ranks first");
}

void replacement() {
    std::string source = "key_caps";
    int caret = int(source.size()), anchor = 0;
    std::vector<TextEdit> edits{{0, int(source.size()), "KEY_CAPS_LOCK"}};
    auto edited = applyEdits(source, edits, caret, anchor);
    check(edited == "KEY_CAPS_LOCK", "replacement uses the canonical identifier");
    check(caret == int(edited.size()) && anchor == 0, "cursor follows the replacement");
    source = "    self.rot";
    caret = int(source.size());
    anchor = caret;
    edits = {{9, 3, "rotation"}};
    edited = applyEdits(source, edits, caret, anchor);
    check(edited == "    self.rotation" && caret == int(edited.size()), "member replacement keeps the prefix");
}

void formatting() {
    int caret = 4, anchor = 4;
    auto unchanged = applyEdits("same", {}, caret, anchor);
    check(unchanged == "same" && caret == 4, "empty format keeps the cursor");
    auto missing = formatSource("player.cpp", "void Update(){self.position.x=1;}\n", 5, 5, 0, 0,
                                 "/missing/clang-format");
    check(!missing.available && missing.text.contains("void Update") && missing.caret == 5,
          "missing formatter leaves the buffer and cursor");
    check(missing.notice.contains("clang-format"), "missing formatter explains itself");
    auto formatted = formatSource("player.cpp", "void Update(){self.position.x=1;}\n", 16, 16);
    if (!formatted.available) {
        std::cout << "clang-format is not on PATH; skipped live format check\n";
        return;
    }
    check(formatted.text.contains("void Update()"), "formatter kept the function");
    check(formatted.caret >= 0 && formatted.caret <= int(formatted.text.size()), "formatted cursor stays in range");
    check(formatted.text != "void Update(){self.position.x=1;}\n" || !formatted.changed,
          "formatter reports whether the buffer changed");
}

} // namespace

int main() {
    try {
        matching();
        replacement();
        formatting();
        std::cout << "Completion tests passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Completion test failed: " << e.what() << '\n';
        return 1;
    }
}
