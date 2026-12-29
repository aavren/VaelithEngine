#pragma once
#include "engine/core/Core.hpp"
#include <array>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace vaelith {
struct ConsoleLine {
    Level level = Level::Info;
    std::string text;
};

// A small command line shared by hosts that want an in-game developer console.
// It owns text editing, history, completion, parsing and output formatting, but
// never touches the scene directly. The game binds commands that know its state.
class Console {
  public:
    using Command = std::function<void(const std::vector<std::string>& args)>;
    // Complete an argument word. argumentIndex is zero based (first argument is 0).
    using ArgumentCompletion =
        std::function<std::vector<std::string>(std::size_t argumentIndex, std::string_view prefix)>;

    Console();

    bool open = false;
    void setOpen(bool value);
    void toggle() { setOpen(!open); }

    // Replace an existing command with the same name or add a new one.
    void bind(std::string name, std::string usage, Command command, ArgumentCompletion completion = {});
    // Split newline-separated messages into scrollback lines. Echoes the command for non-empty input.
    void print(std::string text, Level level = Level::Info);
    void clear();

    // Parse and run one line. Returns true when a command was found and ran.
    bool submit(std::string_view line);
    // Handle typing, editing, enter, history and tab completion while open.
    void update(const Input& input);

    const std::vector<ConsoleLine>& lines() const { return output; }
    const std::string& input() const { return current; }
    std::size_t caret() const { return inputCaret; }
    const std::vector<std::string>& history() const { return entries; }
    // Split long lines at word boundaries for a fixed-width text view.
    std::vector<ConsoleLine> wrapped(std::size_t columns) const;
    std::vector<std::string> completions(std::string_view prefix) const;

    // Severity visibility controls both wrapped() and host renderers.
    void setLevelVisible(Level level, bool visible);
    bool levelVisible(Level level) const;

  private:
    struct CommandEntry {
        std::string name, usage;
        Command run;
        ArgumentCompletion complete;
    };
    std::vector<CommandEntry> commands;
    std::vector<ConsoleLine> output;
    std::vector<std::string> entries;
    std::size_t historyIndex = 0;
    std::size_t inputCaret = 0;
    std::array<bool, 3> visible{true, true, true};
    std::string current, saved;
    void insert(std::string_view text);
    void complete();
    void moveCaret(std::size_t target);
    void eraseRange(std::size_t first, std::size_t last);
};
} // namespace vaelith
