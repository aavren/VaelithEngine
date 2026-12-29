#include "engine/networking/Local.hpp"
#include "engine/networking/Enet.hpp"
#include <algorithm>
#include <cmath>
#include <enet/enet.h>
#include <stdexcept>
#include <vector>

namespace vaelith::net {
namespace {
constexpr unsigned peerLimit = 8;
constexpr float tick = 1.f / 60, interval = 1.f / 30, boundary = 4.f;
constexpr std::uint32_t protocol = 0x56414501; // VAE, version one
enum Kind : unsigned { Welcome = 1, Input = 2, Snapshot = 3 };
using Host = std::unique_ptr<ENetHost, decltype(&enet_host_destroy)>;
using Packet = std::unique_ptr<ENetPacket, decltype(&enet_packet_destroy)>;
ENetAddress loopback(std::uint16_t port) {
    ENetAddress address{};
    address.port = port;
    if (enet_address_set_host_ip(&address, "127.0.0.1") != 0)
        throw std::runtime_error("Loopback address unavailable");
    return address;
}
Host createHost(const ENetAddress* address) {
    ensureEnet();
    Host host(enet_host_create(address, address ? peerLimit : 1, 2, 128 * 1024, 128 * 1024),
              enet_host_destroy);
    if (!host)
        throw std::runtime_error("Could not create ENet host. Check that the port is available.");
    host->maximumPacketSize = 256;
    host->maximumWaitingData = 32 * 1024;
    return host;
}
float delta(float dt) {
    return std::isfinite(dt) ? std::clamp(dt, 0.f, .1f) : 0;
}

// Encode whole 32-bit words in network order. Positions are millimeters, input
// is a signed axis in thousandths. Both use a positive bias to avoid signed casts.
struct Message {
    std::vector<std::uint32_t> words;
    explicit Message(Kind type) {
        add(protocol);
        add(type);
    }
    void add(std::uint32_t word) { words.push_back(ENET_HOST_TO_NET_32(word)); }
    void axis(float x) { add(unsigned(std::lround(1000 * x) + 5000)); }
    void send(ENetPeer* peer, bool reliable = false) const {
        Packet packet(
            enet_packet_create(words.data(), words.size() * 4, reliable ? ENET_PACKET_FLAG_RELIABLE : 0),
            enet_packet_destroy);
        if (!packet || enet_peer_send(peer, reliable ? 0 : 1, packet.get()) < 0)
            throw std::runtime_error("Unable to queue ENet packet");
        packet.release(); // ownership transfers to ENet after a successful send
    }
};
struct Reader {
    const ENetPacket& packet;
    unsigned word(unsigned i) const {
        const auto* p = packet.data + 4 * i;
        return (unsigned(p[0]) << 24) | (unsigned(p[1]) << 16) | (unsigned(p[2]) << 8) | unsigned(p[3]);
    }
    bool matches(Kind kind, unsigned count) const {
        return packet.dataLength == count * 4 && word(0) == protocol && word(1) == kind;
    }
    float axis(unsigned i) const { return (float(word(i)) - 5000.f) / 1000; }
};
struct Player {
    NetworkId id;
    glm::vec2 move{};
    float stale = 0, credits = 64;
};
} // namespace

struct Server::Impl {
    ENetAddress address;
    Host host;
    std::map<ENetPeer*, Player> peers;
    Positions positions;
    NetworkId next = 1;
    unsigned rejected = 0;
    float accumulator = 0, sendTime = 0;
    explicit Impl(std::uint16_t port) : address(loopback(port)), host(createHost(&address)) {
        if (enet_socket_get_address(host->socket, &address) != 0)
            throw std::runtime_error("Could not query local ENet port");
    }
    void service() {
        ENetEvent ev{};
        for (int i = 0; i < 256 && enet_host_service(host.get(), &ev, 0) > 0; ++i) {
            if (ev.type == ENET_EVENT_TYPE_CONNECT) {
                NetworkId id = next++;
                peers.emplace(ev.peer, Player{id});
                positions.emplace(id, glm::vec3(id % 2 ? -1.5f : 1.5f, 0, 0));
                Message hello(Welcome);
                hello.add(id);
                hello.send(ev.peer, true);
            } else if (ev.type == ENET_EVENT_TYPE_DISCONNECT) {
                if (auto it = peers.find(ev.peer); it != peers.end()) {
                    positions.erase(it->second.id);
                    peers.erase(it);
                }
            } else if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
                Packet packet(ev.packet, enet_packet_destroy);
                Reader msg{*packet};
                auto it = peers.find(ev.peer);
                if (it == peers.end() || it->second.credits < 1 || ev.channelID != 1 ||
                    !msg.matches(Input, 4) || std::abs(msg.axis(2)) > 1 || std::abs(msg.axis(3)) > 1) {
                    ++rejected;
                    continue;
                }
                auto& player = it->second;
                --player.credits;
                player.move = {msg.axis(2), msg.axis(3)};
                player.move /= std::max(1.f, glm::length(player.move));
                player.stale = 0;
            }
        }
    }
    void step() {
        // Clients never supply positions, IDs or elapsed time. Only the server integrates movement.
        for (auto& [peer, p] : peers) {
            p.credits = std::min(64.f, p.credits + 60 * tick);
            p.stale += tick;
            if (p.stale > .25f)
                continue;
            auto& pos = positions.at(p.id);
            pos = glm::clamp(pos + glm::vec3(p.move.x, 0, p.move.y) * (3 * tick), -boundary, boundary);
        }
    }
    void broadcast() {
        Message update(Snapshot);
        update.add(unsigned(positions.size()));
        for (auto& [id, pos] : positions) {
            update.add(id);
            update.axis(pos.x);
            update.axis(pos.z);
        }
        for (auto& [peer, p] : peers)
            update.send(peer);
    }
};
Server::Server(std::uint16_t port) : impl(std::make_unique<Impl>(port)) {}
Server::~Server() = default;
std::uint16_t Server::port() const {
    return impl->address.port;
}
const Positions& Server::positions() const {
    return impl->positions;
}
unsigned Server::rejectedPackets() const {
    return impl->rejected;
}
void Server::update(float seconds) {
    impl->service();
    impl->accumulator += delta(seconds);
    while (impl->accumulator >= tick) {
        impl->step();
        impl->accumulator -= tick;
        impl->sendTime += tick;
        if (impl->sendTime >= interval) {
            impl->broadcast();
            impl->sendTime -= interval;
        }
    }
    enet_host_flush(impl->host.get());
}

struct Client::Impl {
    Host host = createHost(nullptr);
    ENetPeer* peer = nullptr;
    NetworkId own = 0;
    Positions last, target, visible;
    float sendTime = interval, age = 0;
    explicit Impl(std::uint16_t port) {
        auto address = loopback(port);
        peer = enet_host_connect(host.get(), &address, 2, protocol);
        if (!peer)
            throw std::runtime_error("Cannot connect to local ENet server");
    }
    void decode(Reader msg, unsigned channel) {
        if (channel == 0 && msg.matches(Welcome, 3) && msg.word(2)) {
            own = msg.word(2);
            return;
        }
        if (channel != 1 || msg.packet.dataLength < 12)
            return;
        auto count = msg.word(2);
        if (count > peerLimit || !msg.matches(Snapshot, 3 + 3 * count))
            return;
        Positions next;
        for (unsigned i = 3; i < 3 + count * 3; i += 3) {
            auto id = msg.word(i);
            glm::vec3 pos(msg.axis(i + 1), 0, msg.axis(i + 2));
            if (!id || std::abs(pos.x) > boundary || std::abs(pos.z) > boundary ||
                !next.emplace(id, pos).second)
                return;
        }
        last = visible;
        target = std::move(next);
        age = 0;
    }
    void clear() {
        own = 0;
        last.clear();
        target.clear();
        visible.clear();
        peer = nullptr;
    }
};
Client::Client(std::uint16_t port) : impl(std::make_unique<Impl>(port)) {}
Client::~Client() {
    disconnect();
}
void Client::disconnect() {
    if (impl->peer)
        enet_peer_disconnect_now(impl->peer, 0);
    impl->clear();
}
NetworkId Client::id() const {
    return impl->own;
}
const Positions& Client::positions() const {
    return impl->visible;
}
const Positions& Client::snapshot() const {
    return impl->target;
}
void Client::update(float seconds, glm::vec2 move) {
    ENetEvent ev{};
    for (int i = 0; i < 128 && enet_host_service(impl->host.get(), &ev, 0) > 0; ++i) {
        if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
            Packet packet(ev.packet, enet_packet_destroy);
            if (ev.peer == impl->peer)
                impl->decode({*packet}, ev.channelID);
        } else if (ev.type == ENET_EVENT_TYPE_DISCONNECT)
            impl->clear();
    }
    float dt = delta(seconds);
    impl->age = std::min(interval, impl->age + dt);
    impl->visible.clear();
    for (auto& [id, pos] : impl->target) {
        auto it = impl->last.find(id);
        impl->visible[id] = it == impl->last.end() ? pos : glm::mix(it->second, pos, impl->age / interval);
    }
    impl->sendTime += dt;
    if (impl->own && impl->peer && impl->sendTime >= interval) {
        if (!std::isfinite(move.x) || !std::isfinite(move.y))
            move = {};
        auto axes = glm::clamp(move, -1.f, 1.f);
        Message command(Input);
        command.axis(axes.x);
        command.axis(axes.y);
        command.send(impl->peer);
        impl->sendTime = std::fmod(impl->sendTime, interval);
        enet_host_flush(impl->host.get());
    }
}
} // namespace vaelith::net
