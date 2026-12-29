#include "engine/core/Console.hpp"
#include <GLFW/glfw3.h>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace vaelith;

void check(bool value, const char* why) {
    if (!value)
        throw std::runtime_error(why);
}

int main() try {
    Console console;
    check(!console.open, "Console starts closed");
    console.print("hello\nworld");
    check(console.lines().size() == 2 && console.lines()[1].text == "world", "Newline split");

    // Binding, parsing and errors.
    std::vector<std::string> received;
    console.bind("echo", "echo <words>   echo arguments", [&](const std::vector<std::string>& args) {
        received = args;
        console.print(args.empty() ? "(empty)" : args.front());
    });
    console.bind("fail", "fail   throw", [](const std::vector<std::string>&) {
        throw std::runtime_error("boom");
    });
    check(console.submit("echo \"hello world\" 'two words' plain"), "Bound command found");
    check(received.size() == 3 && received[0] == "hello world" && received[1] == "two words" &&
              received[2] == "plain",
          "Quoted arguments");
    check(console.submit(R"(echo back\ slash)"), "Escaped command found");
    check(received.size() == 1 && received[0] == "back slash", "Escaped spaces");
    check(!console.submit("missing"), "Unknown command returns false");
    check(console.lines().back().level == Level::Warning, "Unknown command warns");
    check(console.submit("fail"), "Failing command found");
    check(console.lines().back().level == Level::Error && console.lines().back().text.find("boom") != std::string::npos,
          "Command exception is printed");
    check(console.submit("help"), "Help command");
    bool listedHelp = false, listedEcho = false;
    for (const auto& line : console.lines()) {
        listedHelp |= line.text.find("clear") != std::string::npos;
        listedEcho |= line.text.find("echo <words>") != std::string::npos;
    }
    check(listedHelp && listedEcho, "Help lists bound commands");
    check(console.completions("ec") == std::vector<std::string>{"echo"}, "Completion list");
    console.clear();
    check(console.lines().empty(), "Clear empties output");

    // Text editing, completion, submission and history through Input.
    Input input;
    console.setOpen(true);
    input.text = "ec";
    console.update(input);
    check(console.input() == "ec", "Typing inserts text");
    input = {};
    input.pressed[GLFW_KEY_TAB] = true;
    console.update(input);
    check(console.input() == "echo ", "Tab completes a unique command");
    input = {};
    input.text = "one";
    input.pressed[GLFW_KEY_ENTER] = true;
    console.update(input);
    check(received.size() == 1 && received[0] == "one", "Enter submits typed input");
    check(console.input().empty(), "Prompt clears after submit");
    input = {};
    input.text = "echo two";
    input.pressed[GLFW_KEY_BACKSPACE] = true;
    console.update(input);
    check(console.input() == "echo tw", "Backspace removes one character");
    input = {};
    input.pressed[GLFW_KEY_ENTER] = true;
    console.update(input);
    check(received.size() == 1 && received[0] == "tw", "Enter submits current text");
    input = {};
    input.pressed[GLFW_KEY_UP] = true;
    console.update(input);
    check(console.input() == "echo tw", "Up recalls last command");
    input = {};
    input.pressed[GLFW_KEY_UP] = true;
    console.update(input);
    check(console.input() == "echo one", "Up recalls older command");
    input = {};
    input.pressed[GLFW_KEY_DOWN] = true;
    console.update(input);
    check(console.input() == "echo tw", "Down moves forward in history");
    input = {};
    input.pressed[GLFW_KEY_DOWN] = true;
    console.update(input);
    check(console.input().empty(), "Down returns to the edited prompt");
    input = {};
    input.text = "abc";
    console.update(input);
    console.setOpen(false);
    check(console.input().empty(), "Closing clears the prompt");
    console.setOpen(true);
    input = {};
    input.text = "ignored?";
    // No update while closed is verified separately below.
    console.setOpen(false);
    Input closed;
    closed.text = "ignored";
    console.update(closed);
    check(console.input().empty(), "Closed console ignores typing");

    // Word wrapping and scrollback limits.
    console.clear();
    console.print("alpha beta gamma delta epsilon");
    auto wrapped = console.wrapped(10);
    check(wrapped.size() >= 3, "Long line wraps");
    for (const auto& line : wrapped)
        check(line.text.size() <= 10, "Wrapped line exceeds column count");
    check(wrapped.front().text.find("alpha") != std::string::npos, "Wrapped content preserved");
    for (int i = 0; i < 500; ++i)
        console.print(std::to_string(i));
    check(console.lines().size() == 400, "Output line limit");
    // Caret movement, Home/End, Delete, Ctrl editing and argument completion.
    console.clear();
    console.setOpen(true);
    input = {};
    input.text = "echo hello world";
    console.update(input);
    check(console.input() == "echo hello world" && console.caret() == 16, "Typing places caret at end");
    auto press = [&](int key, bool ctrl = false) {
        input = {};
        if (ctrl)
            input.keys[GLFW_KEY_LEFT_CONTROL] = true;
        input.pressed[key] = true;
        console.update(input);
    };
    press(GLFW_KEY_HOME);
    check(console.caret() == 0, "Home moves caret to start");
    press(GLFW_KEY_RIGHT);
    check(console.caret() == 1, "Right moves caret one byte");
    press(GLFW_KEY_END);
    check(console.caret() == 16, "End moves caret to end");
    press(GLFW_KEY_LEFT);
    check(console.caret() == 15, "Left moves caret backwards");
    press(GLFW_KEY_DELETE);
    check(console.input() == "echo hello worl" && console.caret() == 15, "Delete removes forward character");
    press(GLFW_KEY_HOME);
    press(GLFW_KEY_DELETE);
    check(console.input() == "cho hello worl", "Delete at start removes first character");
    input = {};
    input.text = "e";
    console.update(input);
    check(console.input() == "echo hello worl" && console.caret() == 1, "Typing inserts at caret");
    press(GLFW_KEY_END);
    input = {};
    input.text = "d";
    console.update(input);
    check(console.input() == "echo hello world", "Insert restores text");
    // UTF-8 caret movement crosses whole code points.
    console.setOpen(false);
    console.setOpen(true);
    input = {};
    input.text = "aé";
    console.update(input);
    check(console.input().size() == 3 && console.caret() == 3, "UTF-8 input length");
    press(GLFW_KEY_LEFT);
    check(console.caret() == 1, "Left skips a full UTF-8 code point");
    press(GLFW_KEY_BACKSPACE);
    check(console.input() == "é" && console.caret() == 0, "Backspace removes preceding code point");
    // Ctrl+U and Ctrl+W.
    console.setOpen(false);
    console.setOpen(true);
    input = {};
    input.text = "echo one two";
    console.update(input);
    press(GLFW_KEY_W, true);
    check(console.input() == "echo one " && console.caret() == 9, "Ctrl+W deletes previous word");
    press(GLFW_KEY_U, true);
    check(console.input().empty() && console.caret() == 0, "Ctrl+U clears before caret");

    // Argument completion through a bound completer.
    console.bind("pick", "pick <thing>   choose", [&](const std::vector<std::string>& args) {
        received = args;
    }, [](std::size_t index, std::string_view prefix) {
        std::vector<std::string> values{"alpha", "alpine", "beta"};
        std::vector<std::string> result;
        if (index == 0)
            for (const auto& value : values)
                if (value.starts_with(prefix)) result.push_back(value);
        return result;
    });
    input = {};
    input.text = "pick al";
    console.update(input);
    press(GLFW_KEY_TAB);
    check(console.input() == "pick alp", "Tab completes common argument prefix");
    input = {};
    input.text = "h";
    console.update(input);
    check(console.input() == "pick alph", "Typing narrows argument prefix");
    press(GLFW_KEY_TAB);
    check(console.input() == "pick alpha", "Tab completes unique argument");
    input = {};
    input.text = " ";
    console.update(input);
    check(console.input() == "pick alpha ", "Space separates completed argument");
    press(GLFW_KEY_ENTER);
    check(received.size() == 1 && received[0] == "alpha", "Completed argument submits");

    // Severity filtering affects wrapped output.
    console.clear();
    console.print("info line", Level::Info);
    console.print("warn line", Level::Warning);
    console.print("error line", Level::Error);
    check(console.wrapped(80).size() == 3, "All severities visible by default");
    check(console.levelVisible(Level::Warning), "Warning visibility default");
    console.setLevelVisible(Level::Info, false);
    console.setLevelVisible(Level::Error, false);
    auto filtered = console.wrapped(80);
    check(filtered.size() == 1 && filtered[0].text == "warn line", "Severity filter hides levels");
    console.setLevelVisible(Level::Info, true);
    console.setLevelVisible(Level::Error, true);
    check(console.wrapped(80).size() == 3, "Restoring visibility");
    console.setOpen(false);

    std::cout << "Console parsing, editing, history, completion and wrapping passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
