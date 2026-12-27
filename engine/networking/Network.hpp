#pragma once
#include "engine/core/Core.hpp"
#include "engine/networking/Local.hpp"
#include "engine/scene/Scene.hpp"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace vae::net {
enum class Role { Offline, Server, Client };
enum class Status { Offline, Connecting, Connected, Disconnected, Failed };

inline const char* toString(Role role) {
    switch (role) {
    case Role::Server: return "server";
    case Role::Client: return "client";
    default: return "offline";
    }
}
inline const char* toString(Status status) {
    switch (status) {
    case Status::Connecting: return "connecting";
    case Status::Connected: return "connected";
    case Status::Disconnected: return "disconnected";
    case Status::Failed: return "failed";
    default: return "offline";
    }
}

struct NetworkStats {
    Role role = Role::Offline;
    Status status = Status::Offline;
    std::uint32_t localId = 0, peers = 0, replicated = 0, tickRate = 30;
    std::uint64_t packetsSent = 0, packetsReceived = 0, bytesSent = 0, bytesReceived = 0, rejected = 0;
    double pingMs = 0;
    std::string address, message;
};

// Server-authoritative scene replication over ENet. The scene owns local entity IDs;
// NetworkIdentity stores stable network IDs, owners and interpolation preferences.
// Client input is validated and simulated by the server before snapshots are sent.
class Network {
  public:
    Network();
    ~Network();
    Network(const Network&) = delete;
    Network& operator=(const Network&) = delete;

    void bind(Scene* scene); // called by Simulation start/stop; disconnects if active
    void host(std::uint16_t port = 0, int tickRate = 30);
    void connect(const std::string& host, std::uint16_t port = 27200, int tickRate = 30);
    void disconnect();

    void update(float seconds, const Input& input);

    Role role() const;
    Status status() const;
    bool isServer() const;
    bool isClient() const;
    bool online() const; // hosting or connected/connecting
    NetworkStats stats() const;
    const std::string& address() const;

    // Queries used by runtime, editor and Lua bindings.
    Id localEntity() const; // local player avatar, or zero
    Id entityForNetwork(NetworkId id) const;
    NetworkId networkIdFor(Id entity) const;
    NetworkId ownerOf(Id entity) const;
    bool hasAuthority(Id entity) const; // offline/server always true; client only for owned entities

    // Server-only replication controls. replicate() adds NetworkIdentity when absent.
    bool replicate(Id entity, std::optional<NetworkId> owner = std::nullopt);
    bool setOwner(Id entity, NetworkId owner);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace vae::net
