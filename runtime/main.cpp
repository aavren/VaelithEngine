#include "engine/scripting/Native.hpp"
#include "engine/core/Console.hpp"
#include "engine/game/Simulation.hpp"
#include "engine/platform/Window.hpp"
#include "engine/scene/Files.hpp"
#include "engine/ui/Canvas.hpp"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <format>
#include <glad/gl.h>
#include <iomanip>
#include <iostream>
#include <fstream>
#include <stdexcept>
#include <vector>
#if defined(__linux__)
#include <unistd.h>
#endif

namespace {
using namespace vaelith;
using Clock = std::chrono::steady_clock;

std::optional<double> residentMB() {
#if defined(__linux__)
    std::ifstream input("/proc/self/statm");
    std::uint64_t total = 0, resident = 0;
    const auto page = sysconf(_SC_PAGESIZE);
    if ((input >> total >> resident) && page > 0)
        return double(resident) * double(page) / 1048576.0;
#endif
    return {};
}

struct Measurements {
    int frames = 0, gpuSamples = 0;
    double cpu = 0, gpu = 0, physics = 0, scripts = 0;
    long long draws = 0, triangles = 0;
    Clock::time_point start = Clock::now();
    RenderStats lastRender;
    SimStats lastSim;
    double emaFrame = 16.7, emaCpu = 0, emaGpu = 0, emaPhysics = 0, emaScripts = 0;
    std::array<float, 60> history{};
    int historyIndex = 0;
    bool live = false;
    void add(double cpuTime, double frameTime, const RenderStats& render, const SimStats& sim) {
        ++frames;
        cpu += cpuTime;
        if (render.gpuMs > 0) {
            gpu += render.gpuMs;
            ++gpuSamples;
        }
        physics += sim.physicsMs;
        scripts += sim.scriptMs;
        draws += render.draws;
        triangles += render.triangles;
        lastRender = render;
        lastSim = sim;
        const double frameMs = frameTime * 1000.0;
        history[std::size_t(historyIndex)] = float(frameMs);
        historyIndex = (historyIndex + 1) % int(history.size());
        if (!live) {
            emaFrame = frameMs;
            emaCpu = cpuTime;
            emaGpu = render.gpuMs;
            emaPhysics = sim.physicsMs;
            emaScripts = sim.scriptMs;
            live = true;
        } else {
            constexpr double alpha = 0.1;
            emaFrame += alpha * (frameMs - emaFrame);
            emaCpu += alpha * (cpuTime - emaCpu);
            emaGpu += alpha * ((render.gpuMs > 0 ? render.gpuMs : emaGpu) - emaGpu);
            emaPhysics += alpha * (sim.physicsMs - emaPhysics);
            emaScripts += alpha * (sim.scriptMs - emaScripts);
        }
    }
    void report(glm::ivec2 size) const {
        if (!frames)
            return;
        double seconds = std::chrono::duration<double>(Clock::now() - start).count();
        std::cout << std::fixed << std::setprecision(3) << "Runtime " << size.x << "x" << size.y << " | "
                  << frames << " measured frames | " << frames / seconds << " FPS | "
                  << 1000 * seconds / frames << " ms/frame | CPU " << cpu / frames << " ms | physics "
                  << physics / frames << " ms | Scripts " << scripts / frames << " ms";
        if (gpuSamples)
            std::cout << " | GPU scene " << gpu / gpuSamples << " ms";
        std::cout << " | scene draws " << double(draws) / frames << " | triangles "
                  << double(triangles) / frames << '\n';
    }
};

void panel(Scene& overlay, glm::vec2 position, glm::vec2 size, glm::vec4 color) {
    auto& widget = overlay.create().ui.emplace();
    widget.type = Widget::Panel;
    widget.anchor = {0, 0};
    widget.offset = position;
    widget.size = size;
    widget.color = color;
}

void label(Scene& overlay, std::string text, glm::vec2 position, float fontSize, glm::vec4 color) {
    auto& widget = overlay.create().ui.emplace();
    widget.type = Widget::Label;
    widget.anchor = {0, 0};
    widget.offset = position;
    widget.size = {0, 0};
    widget.fontSize = fontSize;
    widget.color = color;
    widget.text = std::move(text);
}

glm::vec4 lineColor(Level level) {
    switch (level) {
    case Level::Warning: return {0.95f, 0.74f, 0.43f, 1};
    case Level::Error: return {0.99f, 0.5f, 0.55f, 1};
    default: return {0.86f, 0.88f, 0.93f, 1};
    }
}

bool containsNoCase(const std::string& text, const std::string& needle) {
    if (needle.empty())
        return true;
    auto lower = [](unsigned char c) { return char(std::tolower(c)); };
    std::string haystack(text.size(), '\0'), pattern(needle.size(), '\0');
    std::ranges::transform(text, haystack.begin(), lower);
    std::ranges::transform(needle, pattern.begin(), lower);
    return haystack.find(pattern) != std::string::npos;
}

int run(Options options) {
    if (options.project.empty()) {
        auto packaged = resourceRoot() / "game.vaelith";
        options.project = fs::exists(packaged) ? packaged : resourceRoot() / "examples/Showcase/Showcase.vaelith";
    }
    auto project = Project::open(options.project);
    if (!options.scriptPackage.empty()) {
        auto result = buildNative(project.root(), options.scriptPackage);
        if (!result.output.empty())
            std::cerr << result.output << '\n';
        return result.success ? 0 : 1;
    }
    auto scene = loadScene(project.start());
    Window window(project.name + " | Vaelith", options.width ? options.width : project.width,
                  options.height ? options.height : project.height, options.hidden,
                  project.vsync && !options.noVsync);
    Renderer renderer;
    renderer.setAssets(project.root());
    RenderTarget target;
    Canvas canvas;
    Simulation game;
    auto applyProjectSettings = [&](Scene& destination) {
        destination.graphics.shadowSize = project.graphics.shadowSize;
        destination.graphics.shadowCascades = project.graphics.shadowCascades;
        destination.graphics.shadowDistance = project.graphics.shadowDistance;
        destination.graphics.bloom = project.graphics.bloom;
        destination.graphics.exposure = project.graphics.exposure;
        destination.graphics.gamma = project.graphics.gamma;
        destination.graphics.vignette = project.graphics.vignette;
        destination.graphics.ambient = project.graphics.ambient;
        destination.graphics.ssao = project.graphics.ssao;
        destination.graphics.ssaoRadius = project.graphics.ssaoRadius;
        destination.graphics.ssaoStrength = project.graphics.ssaoStrength;
        destination.graphics.fogDensity = project.graphics.fogDensity;
        destination.graphics.fogStart = project.graphics.fogStart;
        destination.graphics.fogColor = project.graphics.fogColor;
        destination.graphics.objectCullDistance = project.graphics.objectCullDistance;
        destination.graphics.fxaa = project.graphics.fxaa;
        destination.graphics.toneMapping = project.graphics.toneMapping;
        destination.gravity = project.physics.gravity;
    };
    applyProjectSettings(scene);
    game.setFixedRate(project.physics.tickRate);
    game.setInputActions(project.inputActions);
    game.start(scene, project.root());
    game.volumes(project.audio.master, project.audio.music, project.audio.effects);
    bool paused = false;
    float timeScale = 1;
    bool showProfiler = options.profiler;
    bool debugPhysics = options.physicsDebug;
    const int defaultPort = options.portSet ? options.port : project.network.port;
    const int defaultNetTick = options.tickRateSet ? options.tickRate : project.network.tickRate;
    auto pause = [&](bool state) {
        paused = state;
        game.pause(state);
    };
    auto changeScene = [&](const std::string& path) -> bool {
        try {
            auto file = assetPath(project.root(), path);
            if (file.empty() || file.extension() != ".scene")
                throw std::runtime_error("Expected a relative .scene path");
            auto next = loadScene(file);
            if (game.network().online())
                warn("Changing scene disconnects the active network session.");
            carryPersistent(scene, next);
            applyProjectSettings(next);
            game.stop();
            scene = std::move(next);
            game.start(scene, project.root());
            game.volumes(project.audio.master, project.audio.music, project.audio.effects);
            paused = false;
            return true;
        } catch (const std::exception& e) {
            error("Cannot load " + path + ": " + e.what());
            return false;
        }
    };
    auto parseEndpoint = [](const std::string& text, std::uint16_t fallbackPort) {
        std::string host = text;
        int port = fallbackPort;
        if (auto colon = text.rfind(':'); colon != std::string::npos) {
            host = text.substr(0, colon);
            const std::string portText = text.substr(colon + 1);
            int value = 0;
            auto [end, ec] = std::from_chars(portText.data(), portText.data() + portText.size(), value);
            if (ec != std::errc{} || end != portText.data() + portText.size() || value < 1 || value > 65535)
                throw std::runtime_error("Invalid port in " + text);
            port = value;
        }
        if (host.empty())
            throw std::runtime_error("Missing network address");
        return std::pair{host, std::uint16_t(port)};
    };
    auto hostNetwork = [&](std::uint16_t port, int tickRate) -> bool {
        try {
            game.network().host(port, tickRate);
            return true;
        } catch (const std::exception& e) {
            error(std::string("Host failed: ") + e.what());
            return false;
        }
    };
    auto joinNetwork = [&](const std::string& address, int tickRate) -> bool {
        try {
            auto [host, port] = parseEndpoint(address, 27200);
            game.network().connect(host, port, tickRate);
            return true;
        } catch (const std::exception& e) {
            error(std::string("Connect failed: ") + e.what());
            return false;
        }
    };
    if (options.smoke)
        options.frames = std::max(24, options.frames);
    int frame = 0;
    Measurements metrics;

    auto profilerLines = [&]() {
        std::vector<std::string> result;
        const double fps = metrics.emaFrame > 0 ? 1000.0 / metrics.emaFrame : 0;
        result.push_back(std::format("Performance   {:.0f} FPS   {:.2f} ms", fps, metrics.emaFrame));
        result.push_back(std::format("CPU {:.2f} ms   GPU scene {:.2f} ms", metrics.emaCpu, metrics.emaGpu));
        result.push_back(std::format("Physics {:.3f} ms   Scripts {:.3f} ms", metrics.emaPhysics, metrics.emaScripts));
        result.push_back(std::format("Draws {}   Triangles {}", metrics.lastRender.draws,
                                     metrics.lastRender.triangles));
        result.push_back(std::format("Culled {}   Assets {}   Entities {}", metrics.lastRender.culled,
                                     metrics.lastRender.assets, scene.entities.size()));
        const auto sim = game.stats();
        const auto network = game.network().stats();
        result.push_back(std::format("Particles {}   Time x{:.2f}{}", game.particles().size(), timeScale,
                                     paused ? "   PAUSED" : ""));
        result.push_back(std::format("Net {:.3f} ms   Audio {:.3f} ms   Particles {:.3f} ms",
                                     sim.networkMs, sim.audioMs, sim.particlesMs));
        result.push_back(std::format("Net {} {}   ID {}   Peers {}   Replicas {}   Ping {:.1f} ms",
                                     net::toString(network.role), net::toString(network.status),
                                     network.localId, network.peers, network.replicated, network.pingMs));
        result.push_back(std::format("Packets {} sent / {} recv   Rejected {}",
                                     network.packetsSent, network.packetsReceived, network.rejected));
        if (auto memory = residentMB())
            result.push_back(std::format("Resident memory {:.1f} MiB", *memory));
        return result;
    };

    Console console;
    console.print("Vaelith developer console. Type help for commands. Press F3 for the profiler.");
    if (options.console)
        console.setOpen(true);
    auto requireCount = [&](const std::vector<std::string>& args, std::size_t count, const char* usage) {
        if (args.size() == count)
            return true;
        console.print(std::string("Usage: ") + usage, Level::Warning);
        return false;
    };
    auto matching = [](const std::vector<std::string>& values, std::string_view prefix) {
        std::vector<std::string> result;
        for (const auto& value : values)
            if (containsNoCase(value, std::string(prefix)) || value.starts_with(prefix))
                result.push_back(value);
        std::ranges::sort(result);
        result.erase(std::unique(result.begin(), result.end()), result.end());
        return result;
    };
    auto sceneFiles = [&]() {
        std::vector<std::string> result;
        std::error_code ec;
        for (fs::recursive_directory_iterator it(project.root(), ec), end; !ec && it != end; it.increment(ec)) {
            if (it->is_symlink(ec) || !it->is_regular_file(ec) || it->path().extension() != ".scene")
                continue;
            result.push_back(it->path().lexically_relative(project.root()).generic_string());
        }
        std::ranges::sort(result);
        return result;
    };
    auto levelNames = [] {
        return std::vector<std::string>{"info", "warning", "error", "all", "none"};
    };
    console.bind("stats", "stats                    show live frame and scene measurements",
                 [&](const std::vector<std::string>& args) {
                     if (!requireCount(args, 0, "stats"))
                         return;
                     for (const auto& line : profilerLines())
                         console.print(line);
                 });
    console.bind("pause", "pause                    pause gameplay (the console stays active)",
                 [&](const std::vector<std::string>& args) {
                     if (!requireCount(args, 0, "pause"))
                         return;
                     if (paused)
                         console.print("Already paused.", Level::Warning);
                     else {
                         pause(true);
                         console.print("Paused.");
                     }
                 });
    console.bind("resume", "resume                   resume gameplay",
                 [&](const std::vector<std::string>& args) {
                     if (!requireCount(args, 0, "resume"))
                         return;
                     if (!paused)
                         console.print("Already running.", Level::Warning);
                     else {
                         pause(false);
                         console.print("Resumed.");
                     }
                 });
    console.bind("restart", "restart                  reload the project's default scene",
                 [&](const std::vector<std::string>& args) {
                     if (!requireCount(args, 0, "restart"))
                         return;
                     paused = false;
                     if (changeScene(project.defaultScene))
                         console.print("Restarted " + project.defaultScene);
                     else
                         console.print("Could not load the default scene.", Level::Error);
                 });
    console.bind("scene", "scene <path>             load a project-relative .scene file",
                 [&](const std::vector<std::string>& args) {
                     if (!requireCount(args, 1, "scene <path>"))
                         return;
                     if (changeScene(args[0]))
                         console.print("Loaded " + args[0]);
                     else
                         console.print("Could not load " + args[0] + ". See the log for details.", Level::Error);
                 },
                 [&](std::size_t index, std::string_view prefix) {
                     if (index == 0)
                         return matching(sceneFiles(), prefix);
                     return std::vector<std::string>{};
                 });
    console.bind("entities", "entities [filter]        list scene entities",
                 [&](const std::vector<std::string>& args) {
                     if (args.size() > 1) {
                         requireCount(args, 1, "entities [filter]");
                         return;
                     }
                     const std::string filter = args.empty() ? std::string{} : args[0];
                     int shown = 0, matches = 0;
                     for (const auto& [id, entity] : scene.entities) {
                         if (!containsNoCase(entity.name, filter))
                             continue;
                         ++matches;
                         if (shown < 20) {
                             console.print(std::format("{:>5}  {}", id, entity.name));
                             ++shown;
                         }
                     }
                     if (matches == 0)
                         console.print("No matching entities.", Level::Warning);
                     else if (matches > shown)
                         console.print(std::format("... and {} more", matches - shown));
                 },
                 [&](std::size_t index, std::string_view prefix) {
                     std::vector<std::string> names;
                     if (index == 0)
                         for (const auto& [id, entity] : scene.entities)
                             names.push_back(entity.name);
                     return matching(names, prefix);
                 });
    console.bind("net", "net                      show network role, peers and packet statistics",
                 [&](const std::vector<std::string>& args) {
                     if (!requireCount(args, 0, "net"))
                         return;
                     const auto stats = game.network().stats();
                     if (stats.role == net::Role::Offline && stats.status == net::Status::Offline) {
                         console.print("Networking is offline. Use host [port] or connect <host[:port]>.");
                         return;
                     }
                     console.print(std::format("Role {}   Status {}   Local ID {}   Tick {} Hz",
                                               net::toString(stats.role), net::toString(stats.status),
                                               stats.localId, stats.tickRate));
                     console.print(std::format("Peers {}   Replicas {}   Ping {:.1f} ms   Address {}",
                                               stats.peers, stats.replicated, stats.pingMs, stats.address));
                     console.print(std::format("Sent {} pkts / {} B   Recv {} pkts / {} B   Rejected {}",
                                               stats.packetsSent, stats.bytesSent, stats.packetsReceived,
                                               stats.bytesReceived, stats.rejected));
                     if (!stats.message.empty())
                         console.print(stats.message);
                 });
    console.bind("host", "host [port]              host an authoritative session",
                 [&](const std::vector<std::string>& args) {
                     if (args.size() > 1) {
                         requireCount(args, 1, "host [port]");
                         return;
                     }
                     int port = defaultPort;
                     if (!args.empty()) {
                         port = 0;
                         auto [end, ec] = std::from_chars(args[0].data(), args[0].data() + args[0].size(), port);
                         if (ec != std::errc{} || end != args[0].data() + args[0].size() || port < 1 ||
                             port > 65535) {
                             console.print("Expected a port from 1 to 65535.", Level::Warning);
                             return;
                         }
                     }
                     if (hostNetwork(std::uint16_t(port), defaultNetTick))
                         console.print(game.network().stats().message);
                     else
                         console.print("Could not host. See the log for details.", Level::Error);
                 });
    console.bind("connect", "connect <host[:port]>    join an authoritative session",
                 [&](const std::vector<std::string>& args) {
                     if (!requireCount(args, 1, "connect <host[:port]>"))
                         return;
                     if (joinNetwork(args[0], defaultNetTick))
                         console.print(game.network().stats().message);
                     else
                         console.print("Could not begin connecting. See the log for details.", Level::Error);
                 });
    console.bind("disconnect", "disconnect               leave the current network session",
                 [&](const std::vector<std::string>& args) {
                     if (!requireCount(args, 0, "disconnect"))
                         return;
                     if (!game.network().online() &&
                         game.network().status() == net::Status::Offline) {
                         console.print("Already offline.", Level::Warning);
                         return;
                     }
                     game.network().disconnect();
                     console.print("Disconnected.");
                 });
    console.bind("replicate", "replicate <id> [owner]   replicate an entity (server only)",
                 [&](const std::vector<std::string>& args) {
                     if (args.empty() || args.size() > 2) {
                         requireCount(args, 2, "replicate <id> [owner]");
                         return;
                     }
                     auto parseId = [](const std::string& text) -> std::optional<std::uint64_t> {
                         std::uint64_t value = 0;
                         auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
                         if (ec != std::errc{} || end != text.data() + text.size() || value == 0)
                             return std::nullopt;
                         return value;
                     };
                     const auto entityId = parseId(args[0]);
                     if (!entityId) {
                         console.print("Expected a positive entity ID.", Level::Warning);
                         return;
                     }
                     std::optional<NetworkId> owner;
                     if (args.size() == 2) {
                         const auto parsed = parseId(args[1]);
                         if (!parsed || *parsed > 0xFFFFFFFEu) {
                             console.print("Expected an owner ID from 1 to 4294967294.", Level::Warning);
                             return;
                         }
                         owner = NetworkId(*parsed);
                     }
                     if (game.network().replicate(*entityId, owner))
                         console.print(std::format("Replicating entity {}.", *entityId));
                     else
                         console.print("Replication requires a running server and a valid entity.",
                                       Level::Warning);
                 });
    console.bind("filter", "filter [info|warning|error|all|none] [on|off]   filter log severities",
                 [&](const std::vector<std::string>& args) {
                     auto label = [](Level level) {
                         switch (level) {
                         case Level::Warning: return "warning";
                         case Level::Error: return "error";
                         default: return "info";
                         }
                     };
                     if (args.empty()) {
                         console.print(std::format("Severity filter: info {}   warning {}   error {}",
                                                   console.levelVisible(Level::Info) ? "on" : "off",
                                                   console.levelVisible(Level::Warning) ? "on" : "off",
                                                   console.levelVisible(Level::Error) ? "on" : "off"));
                         return;
                     }
                     const std::string& name = args[0];
                     if (name == "all" || name == "none") {
                         if (args.size() > 1) {
                             requireCount(args, 1, "filter all|none");
                             return;
                         }
                         const bool on = name == "all";
                         for (auto level : {Level::Info, Level::Warning, Level::Error})
                             console.setLevelVisible(level, on);
                         console.print(std::string("All severities ") + (on ? "visible" : "hidden"));
                         return;
                     }
                     std::optional<Level> level;
                     for (auto candidate : {Level::Info, Level::Warning, Level::Error})
                         if (name == label(candidate))
                             level = candidate;
                     if (!level) {
                         console.print("Usage: filter [info|warning|error|all|none] [on|off]", Level::Warning);
                         return;
                     }
                     bool on = !console.levelVisible(*level);
                     if (args.size() >= 2) {
                         if (args[1] == "on")
                             on = true;
                         else if (args[1] == "off")
                             on = false;
                         else {
                             console.print("Expected on or off.", Level::Warning);
                             return;
                         }
                     }
                     if (args.size() > 2) {
                         requireCount(args, 2, "filter <level> [on|off]");
                         return;
                     }
                     console.setLevelVisible(*level, on);
                     console.print(std::format("{} messages {}", label(*level), on ? "visible" : "hidden"));
                 },
                 [&](std::size_t index, std::string_view prefix) {
                     if (index == 0)
                         return matching(levelNames(), prefix);
                     if (index == 1)
                         return matching({"on", "off"}, prefix);
                     return std::vector<std::string>{};
                 });
    console.bind("profiler", "profiler [on|off|toggle] toggle the performance overlay",
                 [&](const std::vector<std::string>& args) {
                     if (args.size() > 1) {
                         requireCount(args, 1, "profiler [on|off|toggle]");
                         return;
                     }
                     if (args.empty() || args[0] == "toggle")
                         showProfiler = !showProfiler;
                     else if (args[0] == "on")
                         showProfiler = true;
                     else if (args[0] == "off")
                         showProfiler = false;
                     else {
                         console.print("Usage: profiler [on|off|toggle]", Level::Warning);
                         return;
                     }
                     console.print(std::string("Profiler ") + (showProfiler ? "shown" : "hidden"));
                 },
                 [](std::size_t index, std::string_view prefix) {
                     if (index != 0)
                         return std::vector<std::string>{};
                     std::vector<std::string> result;
                     for (const char* option : {"on", "off", "toggle"})
                         if (std::string_view(option).starts_with(prefix))
                             result.emplace_back(option);
                     return result;
                 });
    console.bind("colliders", "colliders [on|off|toggle] show physics collider shapes",
                 [&](const std::vector<std::string>& args) {
                     if (args.size() > 1) {
                         requireCount(args, 1, "colliders [on|off|toggle]");
                         return;
                     }
                     if (args.empty() || args[0] == "toggle")
                         debugPhysics = !debugPhysics;
                     else if (args[0] == "on")
                         debugPhysics = true;
                     else if (args[0] == "off")
                         debugPhysics = false;
                     else {
                         console.print("Usage: colliders [on|off|toggle]", Level::Warning);
                         return;
                     }
                     console.print(std::string("Physics colliders ") + (debugPhysics ? "shown" : "hidden"));
                 },
                 [&](std::size_t index, std::string_view prefix) {
                     return index == 0 ? matching({"on", "off", "toggle"}, prefix)
                                       : std::vector<std::string>{};
                 });
    console.bind("gravity", "gravity [x y z]          show or set scene gravity",
                 [&](const std::vector<std::string>& args) {
                     if (args.empty()) {
                         console.print(std::format("Gravity {:.2f} {:.2f} {:.2f}", scene.gravity.x,
                                                   scene.gravity.y, scene.gravity.z));
                         return;
                     }
                     if (!requireCount(args, 3, "gravity <x y z>"))
                         return;
                     glm::vec3 value{};
                     float* parts[] = {&value.x, &value.y, &value.z};
                     for (int i = 0; i < 3; ++i) {
                         char* end = nullptr;
                         *parts[i] = std::strtof(args[std::size_t(i)].c_str(), &end);
                         if (!end || *end != '\0' || !std::isfinite(*parts[i])) {
                             console.print("Expected three finite numbers.", Level::Warning);
                             return;
                         }
                     }
                     scene.gravity = value;
                     console.print(std::format("Gravity {:.2f} {:.2f} {:.2f}", value.x, value.y, value.z));
                 });
    console.bind("timescale", "timescale <0..4>         scale simulation time",
                 [&](const std::vector<std::string>& args) {
                     if (!requireCount(args, 1, "timescale <0..4>"))
                         return;
                     char* end = nullptr;
                     const float value = std::strtof(args[0].c_str(), &end);
                     if (!end || *end != '\0' || !std::isfinite(value) || value < 0 || value > 4) {
                         console.print("Expected a time scale from 0 to 4.", Level::Warning);
                         return;
                     }
                     timeScale = value;
                     console.print(std::format("Time scale x{:.2f}", timeScale));
                 });
    console.bind("quit", "quit                     close the game",
                 [&](const std::vector<std::string>& args) {
                     if (!requireCount(args, 0, "quit"))
                         return;
                     glfwSetWindowShouldClose(window.handle(), true);
                 });

    if (options.server) {
        if (hostNetwork(std::uint16_t(defaultPort), defaultNetTick))
            console.print(game.network().stats().message);
        else
            console.print("Could not host. See the log for details.", Level::Error);
    } else if (!options.client.empty()) {
        if (joinNetwork(options.client, defaultNetTick))
            console.print(game.network().stats().message);
        else
            console.print("Could not connect. See the log for details.", Level::Error);
    }

    while (window.running()) {
        float dt = window.poll();
        auto size = window.size();
        if (size.x < 1 || size.y < 1) {
            glfwWaitEventsTimeout(0.1);
            continue;
        }
        // Exclude initialization and lazy uploads from longer, fixed-length timing runs.
        if (options.frames >= 120 && frame == 30) {
            glFinish();
            metrics = {};
        }
        auto begin = Clock::now();
        auto input = window.input();
        if (input.pressed[GLFW_KEY_F3])
            showProfiler = !showProfiler;
        if (input.pressed[GLFW_KEY_F4])
            debugPhysics = !debugPhysics;
        const bool toggled = input.pressed[GLFW_KEY_GRAVE_ACCENT];
        if (toggled)
            console.setOpen(!console.open);
        bool consumedEscape = false;
        if (console.open && input.pressed[GLFW_KEY_ESCAPE]) {
            console.setOpen(false);
            consumedEscape = true;
        }
        if (console.open) {
            Input typing = input;
            // The grave accent that opened the console is not typed into the prompt.
            if (toggled)
                typing.text.clear();
            console.update(typing);
        }
        if (!console.open && !consumedEscape) {
            if (input.pressed[GLFW_KEY_ESCAPE])
                pause(!paused);
            if (input.pressed[GLFW_KEY_F5])
                changeScene(project.defaultScene);
        }
        if (options.smoke) {
            if (frame == 2) {
                showProfiler = true;
                console.setOpen(true);
                console.submit("stats");
                console.print("Console overlay smoke");
            }
            if (frame == 4)
                console.setOpen(false);
            if (frame == 6)
                pause(true);
            if (frame == 9)
                pause(false);
            if (frame == 12)
                glfwSetWindowSize(window.handle(), 800, 480);
            dt = 1.f / 60;
        }
        window.captureMouse(!options.hidden && !console.open && game.wantsMouseCapture());
        Input gameplay = input;
        if (console.open) {
            gameplay = {};
            gameplay.viewport = input.viewport;
            gameplay.mouse = {-1, -1};
        }
        game.update(frame == 0 ? 1.f / 60 : dt * timeScale, gameplay);
        auto request = game.takeSceneRequest();
        if (!request.empty())
            changeScene(request);
        target.resize(size.x, size.y);
        auto view = gameView(scene, float(target.width()) / target.height());
        RenderOptions settings;
        settings.particles = game.particles();
        settings.colliders = debugPhysics;
        auto stats = renderer.render(target, scene, view, settings);
        Input uiInput = console.open ? Input{} : input;
        auto action = canvas.draw(target, renderer, scene, uiInput, paused);
        if (action == "pause")
            pause(true);
        else if (action == "resume")
            pause(false);
        else if (action == "restart")
            changeScene(project.defaultScene);
        else if (action == "quit")
            glfwSetWindowShouldClose(window.handle(), true);
        else if (!action.empty())
            game.event(action);

        if (showProfiler || console.open) {
            Scene overlay;
            const float uiScale = std::min({target.width() / 960.f, target.height() / 540.f, 1.5f});
            const float designWidth = target.width() / uiScale;
            const float designHeight = target.height() / uiScale;
            constexpr float lineHeight = 19.f;
            if (showProfiler) {
                const auto lines = profilerLines();
                const float width = 400.f;
                constexpr float graphHeight = 54.f;
                const float height = 18.f + lineHeight * float(lines.size()) + graphHeight;
                const float x = std::max(8.f, designWidth - width - 16.f);
                panel(overlay, {x, 16}, {width, height}, {0.05f, 0.06f, 0.09f, 0.78f});
                for (std::size_t i = 0; i < lines.size(); ++i)
                    label(overlay, lines[i], {x + 10, 24 + float(i) * lineHeight}, 14,
                          i == 0 ? glm::vec4(0.72f, 0.62f, 1, 1) : glm::vec4(0.86f, 0.88f, 0.93f, 1));
                // Rolling 60-frame time graph drawn from lightweight UI panels (no GPU readback).
                const float graphTop = 24.f + lineHeight * float(lines.size()) + 2.f;
                panel(overlay, {x + 10, graphTop}, {width - 20, 42}, {0.02f, 0.03f, 0.05f, 0.72f});
                float peak = 16.7f;
                for (float sample : metrics.history)
                    peak = std::max(peak, sample);
                const float scale = std::max(16.7f, peak * 1.08f);
                const float step = (width - 20.f) / float(metrics.history.size());
                for (std::size_t i = 0; i < metrics.history.size(); ++i) {
                    const float sample = metrics.history[(std::size_t(metrics.historyIndex) + i) % metrics.history.size()];
                    const float barHeight = std::clamp(sample / scale * 40.f, 1.f, 40.f);
                    glm::vec4 color = sample > 25.f ? glm::vec4(0.95f, 0.38f, 0.42f, 0.9f)
                                    : sample > 16.7f ? glm::vec4(0.95f, 0.7f, 0.36f, 0.9f)
                                                     : glm::vec4(0.55f, 0.45f, 0.95f, 0.9f);
                    panel(overlay, {x + 10 + float(i) * step, graphTop + 41.f - barHeight}, {step - 1.f, barHeight}, color);
                }
            }
            if (console.open) {
                const float width = std::max(280.f, designWidth - 32.f);
                const float fontSize = 14.f;
                const int columns = std::max(20, int((width - 24.f) / (fontSize * 0.56f)));
                const auto lines = console.wrapped(std::size_t(columns));
                const float header = 31.f, footer = 30.f;
                const int maxLines = std::max(3, int((designHeight - 32.f - header - footer) / lineHeight));
                const int start = int(lines.size()) > maxLines ? int(lines.size()) - maxLines : 0;
                const int shown = int(lines.size()) - start;
                const float height = header + float(std::max(1, shown)) * lineHeight + footer;
                panel(overlay, {16, 16}, {width, height}, {0.04f, 0.05f, 0.08f, 0.88f});
                const std::string headerText =
                    std::format("Console   ` toggle   Tab complete   Esc close   |   I {}  W {}  E {}", 
                                console.levelVisible(Level::Info) ? "on" : "off",
                                console.levelVisible(Level::Warning) ? "on" : "off",
                                console.levelVisible(Level::Error) ? "on" : "off");
                label(overlay, headerText, {26, 24}, 13, {0.62f, 0.66f, 0.78f, 1});
                for (int i = 0; i < shown; ++i) {
                    const auto& line = lines[std::size_t(start + i)];
                    label(overlay, line.text, {26, 16 + header + float(i) * lineHeight}, fontSize,
                          lineColor(line.level));
                }
                const auto caret = std::min(console.caret(), console.input().size());
                const std::string prompt = console.input().substr(0, caret) + "_" + console.input().substr(caret);
                label(overlay, "> " + prompt, {26, 16 + header + float(shown) * lineHeight},
                      fontSize, {0.72f, 0.95f, 0.72f, 1});
            }
            canvas.draw(target, renderer, overlay, Input{}, true);
        }

        target.present(size.x, size.y);
        metrics.add(std::chrono::duration<double, std::milli>(Clock::now() - begin).count(), dt, stats,
                    game.stats());
        bool finalFrame = (options.frames > 0 && frame + 1 >= options.frames) || !window.running();
        if (finalFrame && !options.screenshot.empty())
            window.screenshot(options.screenshot);
        if (options.smoke && glGetError() != GL_NO_ERROR)
            throw std::runtime_error("OpenGL error during runtime smoke test");
        window.swap();
        ++frame;
        if (finalFrame)
            break;
    }
    glFinish();
    metrics.report(window.size());
    game.stop();
    return 0;
}
} // namespace
int main(int argc, char** argv) try {
    return run(vaelith::parseOptions(argc, argv));
} catch (const std::exception& e) {
    std::cerr << "Vaelith Runtime: " << e.what() << '\n';
    return 1;
}
