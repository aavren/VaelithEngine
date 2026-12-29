#include "engine/scripting/Native.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <nlohmann/json.hpp>
#include <spawn.h>
#include <sstream>
#include <stdexcept>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;
namespace vaelith {
namespace {
using Args = std::vector<std::string>;
using json = nlohmann::json;
std::string compilerPath();
std::string glmInclude();

struct Sources {
    fs::path root;
    std::vector<fs::path> files, headerFiles;
    std::string headers;
    explicit Sources(const fs::path& assets) : root(fs::canonical(assets)) {
        for (fs::recursive_directory_iterator it(root), end; it != end; ++it) {
            if (it->path().filename().string().starts_with('.') || it->is_symlink()) {
                it.disable_recursion_pending();
                continue;
            }
            auto name = it->path().filename().string();
            if (it->is_directory() && (name == "build" || name == "build-release" || name == "build-sanitize" ||
                                       name == "CMakeFiles" || name == "__pycache__")) {
                it.disable_recursion_pending();
                continue;
            }
            if (!it->is_regular_file())
                continue;
            auto ext = it->path().extension();
            if (ext == ".cpp" || ext == ".cc" || ext == ".cxx")
                files.push_back(it->path());
            if (ext == ".hpp" || ext == ".h" || ext == ".hh" || ext == ".hxx" || ext == ".inl") {
                headerFiles.push_back(it->path());
                headers += it->path().string() + '\n' + readText(it->path()) + '\n';
            }
        }
        std::ranges::sort(files);
        std::ranges::sort(headerFiles);
    }

    Args flags() const {
        return {compilerPath(),
                "-std=c++23",
                "-fPIC",
                "-fvisibility=hidden",
                "-DVAELITH_MODULE",
                "-I" + (resourceRoot() / "include").string(),
                "-I" + root.string(),
                "-I" + glmInclude()};
    }
};

std::string searchPath(const char* name) {
    const char* path = std::getenv("PATH");
    if (!path)
        return {};
    std::stringstream stream(path);
    std::string directory;
    while (std::getline(stream, directory, ':')) {
        if (directory.empty())
            continue;
        auto candidate = fs::path(directory) / name;
        std::error_code ec;
        if (fs::is_regular_file(candidate, ec))
            return candidate.string();
    }
    return {};
}

std::string compilerPath() {
    if (const char* chosen = std::getenv("VAELITH_CXX"); chosen && *chosen && fs::is_regular_file(chosen))
        return chosen;
    if (fs::is_regular_file(VAELITH_CXX))
        return VAELITH_CXX;
    if (auto found = searchPath("g++"); !found.empty())
        return found;
    if (auto found = searchPath("clang++"); !found.empty())
        return found;
    throw std::runtime_error(
        "No C++23 compiler found. Install g++ (Arch Linux: base-devel, Debian or Ubuntu: g++) "
        "or set VAELITH_CXX to the compiler.");
}

std::string glmInclude() {
    auto usable = [](const fs::path& dir) {
        std::error_code ec;
        return fs::is_regular_file(dir / "glm" / "glm.hpp", ec);
    };
    if (const char* chosen = std::getenv("VAELITH_GLM"); chosen && *chosen && usable(chosen))
        return chosen;
    if (usable(VAELITH_GLM))
        return VAELITH_GLM;
    auto bundled = resourceRoot() / "include";
    if (usable(bundled))
        return bundled.string();
    if (usable("/usr/include"))
        return "/usr/include";
    throw std::runtime_error(
        "GLM headers were not found. Install glm (Arch Linux: glm, Debian or Ubuntu: libglm-dev) "
        "or set VAELITH_GLM to the include directory.");
}

int compile(Args args, std::string& output) {
    std::vector<char*> argv;
    for (auto& arg : args)
        argv.push_back(arg.data());
    argv.push_back(nullptr);
    int pipefd[2];
    if (pipe2(pipefd, O_CLOEXEC) < 0)
        throw std::runtime_error("Cannot create compiler pipe");
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, pipefd[1], STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&actions, pipefd[1], STDERR_FILENO);
    pid_t pid;
    int result = posix_spawnp(&pid, argv.front(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    close(pipefd[1]);
    if (result) {
        close(pipefd[0]);
        throw std::runtime_error("Cannot start C++ compiler: " + std::string(strerror(result)));
    }
    char buffer[4096];
    for (;;) {
        auto count = read(pipefd[0], buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            break;
        if (output.size() < 1024 * 1024)
            output.append(buffer, count);
    }
    close(pipefd[0]);
    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR)
            throw std::runtime_error("Cannot wait for compiler");
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

// Serialize publication of modules even when two editor instances build the same project.
struct Lock {
    int fd;
    explicit Lock(const fs::path& path) : fd(open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600)) {
        if (fd < 0 || flock(fd, LOCK_EX) != 0) {
            if (fd >= 0)
                close(fd);
            throw std::runtime_error("Cannot lock script cache");
        }
    }
    ~Lock() { close(fd); }
};
} // namespace

std::string developmentRequirements() {
    auto onPath = [](const char* name) {
        const char* path = std::getenv("PATH");
        if (!path)
            return false;
        std::stringstream stream(path);
        std::string directory;
        while (std::getline(stream, directory, ':')) {
            std::error_code ec;
            if (!directory.empty() && fs::is_regular_file(fs::path(directory) / name, ec))
                return true;
        }
        return false;
    };
    std::string missing;
    auto add = [&](bool present, const char* tool, const char* hint) {
        if (present)
            return;
        if (!missing.empty())
            missing += ' ';
        missing += tool;
        missing += " (";
        missing += hint;
        missing += ").";
    };
    bool compiler = fs::is_regular_file(VAELITH_CXX) || onPath("g++") || onPath("clang++");
    add(compiler, "A C++23 compiler", "Arch: base-devel, Debian/Ubuntu: g++");
    add(onPath("clangd"), "clangd", "Arch: clang, Debian/Ubuntu: clangd");
    add(onPath("clang-format"), "clang-format", "Arch: clang, Debian/Ubuntu: clang-format");
    if (missing.empty())
        return {};
    return "Install development tools before compiling scripts. Missing " + missing;
}

fs::path modulePath(const fs::path& assets, const fs::path& source) {
    auto root = fs::canonical(assets);
    auto relative = source.lexically_relative(root);
    relative += ".so";
    if (fs::is_regular_file(root.parent_path() / ".vaelith-native" / relative))
        return root.parent_path() / ".vaelith-native" / relative;
    auto key = std::to_string(std::hash<std::string>{}(root.string()));
    return preferencesDir() / "native" / key / relative;
}

void writeCompilationDatabase(const fs::path& assets) {
    Sources sources(assets);
    auto file = sources.root / "compile_commands.json";
    if (fs::exists(file) && !readText(file).contains("VAELITH_MODULE"))
        return;
    if (sources.files.empty() && sources.headerFiles.empty()) {
        if (fs::exists(file))
            fs::remove(file);
        return;
    }
    json entries = json::array();
    auto add = [&](const fs::path& source, bool header) {
        auto args = sources.flags();
        if (header)
            args.insert(args.end(), {"-x", "c++-header"});
        args.insert(args.end(), {"-c", source.string()});
        entries.push_back(
            {{"directory", sources.root.string()}, {"file", source.string()}, {"arguments", args}});
    };
    for (auto& source : sources.files)
        add(source, false);
    for (auto& source : sources.headerFiles)
        add(source, true);
    auto content = entries.dump(2) + "\n";
    if (!fs::exists(file) || readText(file) != content)
        writeText(file, content);
}

ScriptBuild buildNative(const fs::path& assets, const fs::path& package) {
    ScriptBuild result;
    try {
        Sources sources(assets);
        if (sources.files.empty())
            return result;
        if (fs::is_directory(sources.root.parent_path() / ".vaelith-native"))
            return result;

        auto cache = preferencesDir() / "native";
        fs::create_directories(cache);
        Lock lock(cache / "build.lock");
        const auto flags = sources.flags();
        const auto common = json(flags).dump() + readText(resourceRoot() / "include/Vaelith.hpp") +
                            sources.headers +
                            std::to_string(fs::last_write_time(VAELITH_CXX).time_since_epoch().count());
        for (const auto& source : sources.files) {
            auto module = modulePath(sources.root, source);
            auto stamp = fs::path(module.string() + ".stamp");
            auto signature = common + readText(source);
            if (fs::exists(module) && fs::exists(stamp) && readText(stamp) == signature) {
                ++result.cached;
            } else {
                fs::create_directories(module.parent_path());
                auto temp = fs::path(module.string() + ".tmp");
                auto args = flags;
                args.insert(args.end(), {"-shared", "-Wl,-z,defs", "-fdiagnostics-color=never",
                                         source.string(), "-o", temp.string()});
                if (compile(args, result.output)) {
                    fs::remove(temp);
                    result.success = false;
                    continue;
                }
                fs::rename(temp, module);
                writeText(stamp, signature);
                ++result.compiled;
            }
            if (!package.empty()) {
                auto dest = package / source.lexically_relative(sources.root);
                dest += ".so";
                fs::create_directories(dest.parent_path());
                fs::copy_file(module, dest);
            }
        }
    } catch (const std::exception& e) {
        result.success = false;
        result.output += e.what();
    }
    return result;
}
} // namespace vaelith
