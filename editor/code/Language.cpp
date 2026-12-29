#include "Language.hpp"
#include <algorithm>
#include <chrono>
#include <cerrno>
#include <charconv>
#include <deque>
#include <mutex>
#include <poll.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char** environ;
namespace vaelith::editor::code {
std::string uri(const fs::path& file) {
    std::string result = "file://";
    for (unsigned char c : file.string()) {
        if (std::isalnum(c) || std::string_view("/._-~").contains(c))
            result += c;
        else {
            static constexpr char hex[] = "0123456789ABCDEF";
            result += '%';
            result += hex[c >> 4];
            result += hex[c & 15];
        }
    }
    return result;
}
fs::path path(std::string_view value) {
    if (!value.starts_with("file:///"))
        return {};
    value.remove_prefix(7);
    std::string result;
    for (size_t i = 0; i < value.size(); i++) {
        if (value[i] != '%')
            result += value[i];
        else {
            if (i + 2 >= value.size())
                return {};
            unsigned number;
            auto last = value.data() + i + 3;
            auto [end, ec] = std::from_chars(value.data() + i + 1, last, number, 16);
            if (ec != std::errc{} || end != last || !number)
                return {};
            result += char(number);
            i += 2;
        }
    }
    return result;
}

struct Language::Worker {
    mutable std::mutex mutex;
    std::deque<Json> outgoing;
    std::vector<Json> incoming;
    std::string state = "Starting clangd";
    std::jthread thread;

    void send(Json message) {
        message["jsonrpc"] = "2.0";
        std::lock_guard lock(mutex);
        // Drop superseded snapshots while clangd is busy indexing.
        if (!outgoing.empty() && message.value("method", "") == "textDocument/didChange" &&
            outgoing.back().value("method", "") == "textDocument/didChange" &&
            outgoing.back()["params"]["textDocument"]["uri"] == message["params"]["textDocument"]["uri"])
            outgoing.back() = std::move(message);
        else
            outgoing.push_back(std::move(message));
    }
    void status(std::string text) {
        std::lock_guard lock(mutex);
        state = std::move(text);
    }
    void parse(std::string& data) {
        while (true) {
            auto separator = data.find("\r\n\r\n");
            if (separator == std::string::npos)
                return;
            size_t length = 0;
            auto header = data.find("Content-Length: ");
            if (header >= separator ||
                std::from_chars(data.data() + header + 16, data.data() + separator, length).ec != std::errc{})
                throw std::runtime_error("Invalid clangd message");
            auto start = separator + 4;
            if (length > 32 * 1024 * 1024)
                throw std::runtime_error("Oversized clangd message");
            if (data.size() - start < length)
                return;
            Json message = Json::parse(data.data() + start, data.data() + start + length);
            data.erase(0, start + length);
            if (message.contains("method") && message.contains("id")) {
                send({{"id", message["id"]}, {"result", nullptr}});
            } else if (message.contains("id") ||
                       message.value("method", "") == "textDocument/publishDiagnostics") {
                std::lock_guard lock(mutex);
                incoming.push_back(std::move(message));
            }
        }
    }
    void transfer(std::stop_token stop, int fd) {
        std::string buffer, packet;
        char chunk[65536];
        auto deadline = std::chrono::steady_clock::time_point::max();
        bool exiting = false;
        while (std::chrono::steady_clock::now() < deadline) {
            if (stop.stop_requested() && deadline == std::chrono::steady_clock::time_point::max()) {
                deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
                send({{"id", -1}, {"method", "shutdown"}, {"params", nullptr}});
            }
            if (packet.empty()) {
                Json message;
                {
                    std::lock_guard lock(mutex);
                    if (!outgoing.empty()) {
                        message = std::move(outgoing.front());
                        outgoing.pop_front();
                    }
                }
                if (!message.is_null()) {
                    auto data = message.dump(-1, ' ', false, Json::error_handler_t::replace);
                    packet = "Content-Length: " + std::to_string(data.size()) + "\r\n\r\n" + data;
                }
            }
            pollfd io{fd, short(POLLIN | (packet.empty() ? 0 : POLLOUT)), 0};
            int ready = poll(&io, 1, 16);
            if (ready < 0 && errno == EINTR)
                continue;
            if (ready < 0 || (io.revents & (POLLERR | POLLHUP | POLLNVAL)))
                break;
            if (io.revents & POLLOUT) {
                auto count = ::send(fd, packet.data(), packet.size(), MSG_NOSIGNAL | MSG_DONTWAIT);
                if (count > 0)
                    packet.erase(0, size_t(count));
                else if (errno != EINTR && errno != EAGAIN)
                    break;
            }
            if (io.revents & POLLIN) {
                auto count = recv(fd, chunk, sizeof(chunk), MSG_DONTWAIT);
                if (count > 0) {
                    buffer.append(chunk, size_t(count));
                    parse(buffer);
                    if (stop.stop_requested() && !exiting) {
                        std::lock_guard lock(mutex);
                        if (std::ranges::any_of(incoming, [](const Json& item) { return item.contains("id") && item["id"] == -1; })) {
                            outgoing.push_back({{"jsonrpc","2.0"},{"method","exit"},{"params",nullptr}});
                            exiting = true;
                        }
                    }
                } else if (count == 0 || (errno != EINTR && errno != EAGAIN))
                    break;
            }
        }
    }
    void start(const fs::path& root) {
        thread = std::jthread([this, root](std::stop_token stop) {
            int pair[2];
            if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) != 0) {
                status("Cannot start clangd");
                return;
            }
            posix_spawn_file_actions_t actions;
            posix_spawn_file_actions_init(&actions);
            posix_spawn_file_actions_adddup2(&actions, pair[1], STDIN_FILENO);
            posix_spawn_file_actions_adddup2(&actions, pair[1], STDOUT_FILENO);
            std::string database = "--compile-commands-dir=" + root.string();
            char program[] = "clangd", quiet[] = "--log=error", encoding[] = "--offset-encoding=utf-8",
                 limit[] = "--limit-results=250", jobs[] = "-j=2", headers[] = "--header-insertion=never",
                 style[] = "--completion-style=detailed";
            char* args[] = {program, quiet, encoding, limit, jobs, headers, style, database.data(), nullptr};
            pid_t pid;
            int result = posix_spawnp(&pid, program, &actions, nullptr, args, environ);
            posix_spawn_file_actions_destroy(&actions);
            close(pair[1]);
            if (result != 0) {
                close(pair[0]);
                status("clangd unavailable");
                warn("clangd was not found. Completion and navigation need it. "
                     "Arch Linux: sudo pacman -S clang. Debian or Ubuntu: sudo apt install clangd.");
                return;
            }
            status("clangd");
            try {
                transfer(stop, pair[0]);
            } catch (const std::exception& e) {
                warn(std::string("clangd: ") + e.what());
            }
            close(pair[0]);
            if (waitpid(pid, nullptr, WNOHANG) == 0)
                kill(pid, SIGTERM);
            while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {
            }
            status("clangd stopped");
        });
    }
};
Language::Language(const fs::path& root) : worker(std::make_unique<Worker>()) {
    Json capabilities;
    capabilities["general"]["positionEncodings"] = Json::array({"utf-8"});
    capabilities["textDocument"]["hover"]["contentFormat"] = Json::array({"plaintext"});
    capabilities["textDocument"]["completion"]["completionItem"]["snippetSupport"] = false;
    capabilities["textDocument"]["signatureHelp"]["signatureInformation"]["documentationFormat"] =
        Json::array({"plaintext"});
    request("initialize", {{"processId", getpid()}, {"rootUri", uri(root)}, {"capabilities", capabilities}});
    notify("initialized", Json::object());
    worker->start(root);
}
Language::~Language() = default;
void Language::notify(std::string_view method, Json params) {
    worker->send({{"method", method}, {"params", std::move(params)}});
}
int Language::request(std::string_view method, Json params) {
    worker->send({{"id", ++serial}, {"method", method}, {"params", std::move(params)}});
    return serial;
}
std::vector<Json> Language::receive() {
    std::lock_guard lock(worker->mutex);
    return std::exchange(worker->incoming, {});
}
std::string Language::status() const {
    std::lock_guard lock(worker->mutex);
    return worker->state;
}
} // namespace vaelith::editor::code
