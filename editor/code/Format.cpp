#include "editor/code/Format.hpp"

#include <algorithm>
#include <cstdlib>
#include <fcntl.h>
#include <spawn.h>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

extern char** environ;

namespace vaelith::editor::code {
namespace {

std::filesystem::path findTool(const std::filesystem::path& requested) {
    namespace fs = std::filesystem;
    if (!requested.empty()) {
        if (requested.is_absolute())
            return fs::is_regular_file(requested) ? requested : fs::path{};
        if (fs::is_regular_file(requested))
            return requested;
    }
    const char* path = std::getenv("PATH");
    if (!path)
        return {};
    std::stringstream stream(path);
    std::string directory;
    while (std::getline(stream, directory, ':')) {
        if (directory.empty())
            continue;
        auto candidate = fs::path(directory) / "clang-format";
        std::error_code ec;
        if (fs::is_regular_file(candidate, ec))
            return candidate;
    }
    return {};
}

std::string decodeXml(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '&') {
            out.push_back(text[i]);
            continue;
        }
        auto end = text.find(';', i);
        auto token = end == std::string_view::npos ? std::string_view{} : text.substr(i, end - i + 1);
        if (token == "&amp;")
            out.push_back('&');
        else if (token == "&lt;")
            out.push_back('<');
        else if (token == "&gt;")
            out.push_back('>');
        else if (token == "&quot;")
            out.push_back('"');
        else if (token == "&apos;")
            out.push_back('\'');
        else {
            out.push_back(text[i]);
            continue;
        }
        i = end;
    }
    return out;
}

std::vector<TextEdit> parseReplacements(std::string_view xml) {
    std::vector<TextEdit> edits;
    constexpr std::string_view marker = "<replacement ";
    for (size_t pos = 0; (pos = xml.find(marker, pos)) != std::string_view::npos;) {
        auto end = xml.find("</replacement>", pos);
        auto open = xml.find('>', pos);
        if (end == std::string_view::npos || open == std::string_view::npos || open > end)
            break;
        auto header = xml.substr(pos, open - pos);
        auto value = [&](std::string_view name) {
            auto key = std::string(name) + "='";
            auto at = header.find(key);
            if (at == std::string_view::npos)
                return 0;
            return std::atoi(header.data() + at + key.size());
        };
        TextEdit edit;
        edit.offset = value("offset");
        edit.length = value("length");
        edit.text = decodeXml(xml.substr(open + 1, end - open - 1));
        edits.push_back(std::move(edit));
        pos = end + 14;
    }
    return edits;
}

int run(const std::filesystem::path& tool, const std::vector<std::string>& args, const std::string& input,
        std::string& output) {
    int pipes[2];
    if (pipe2(pipes, O_CLOEXEC) < 0)
        return -1;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, pipes[1], STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&actions, pipes[1], STDERR_FILENO);
    int inputPipe[2] = {-1, -1};
    if (pipe2(inputPipe, O_CLOEXEC) == 0) {
        posix_spawn_file_actions_adddup2(&actions, inputPipe[0], STDIN_FILENO);
    }
    std::vector<std::string> storage = args;
    std::vector<char*> argv;
    auto program = tool.string();
    argv.push_back(program.data());
    for (auto& arg : storage)
        argv.push_back(arg.data());
    argv.push_back(nullptr);
    pid_t pid = 0;
    int spawned = posix_spawn(&pid, program.c_str(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    close(pipes[1]);
    if (inputPipe[1] >= 0) {
        size_t sent = 0;
        while (sent < input.size()) {
            auto wrote = ::write(inputPipe[1], input.data() + sent, input.size() - sent);
            if (wrote <= 0)
                break;
            sent += size_t(wrote);
        }
        close(inputPipe[1]);
        close(inputPipe[0]);
    }
    if (spawned) {
        close(pipes[0]);
        return -1;
    }
    char buffer[4096];
    while (true) {
        auto count = ::read(pipes[0], buffer, sizeof(buffer));
        if (count <= 0)
            break;
        output.append(buffer, buffer + count);
    }
    close(pipes[0]);
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

} // namespace

FormatResult formatSource(const std::filesystem::path& filename, std::string source, int caret, int anchor,
                           int lineBegin, int lineEnd, const std::filesystem::path& tool) {
    FormatResult result;
    result.text = source;
    result.caret = caret;
    result.anchor = anchor;
    auto executable = findTool(tool);
    if (executable.empty()) {
        result.notice = "clang-format was not found. The file was saved without formatting.";
        return result;
    }
    std::vector<std::string> args = {"--style=file", "--fallback-style=LLVM", "-output-replacements-xml",
                                     "--assume-filename=" + filename.filename().string()};
    if (lineBegin > 0 && lineEnd >= lineBegin)
        args.push_back("--lines=" + std::to_string(lineBegin) + ":" + std::to_string(lineEnd));
    std::string xml;
    if (run(executable, args, source, xml) != 0 || xml.find("<replacements") == std::string::npos) {
        result.available = true;
        result.notice = "clang-format could not format this file. It was saved unchanged.";
        return result;
    }
    auto edits = parseReplacements(xml);
    result.available = true;
    if (edits.empty())
        return result;
    auto edited = applyEdits(source, std::move(edits), result.caret, result.anchor);
    result.changed = edited != source;
    result.text = std::move(edited);
    return result;
}

} // namespace vaelith::editor::code
