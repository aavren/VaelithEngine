#include "engine/networking/Network.hpp"
#include "engine/networking/Enet.hpp"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <enet/enet.h>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>

namespace vaelith::net {
namespace {

constexpr std::uint32_t protocol = 0x56414502; // VAE, version two
constexpr unsigned maxPeers = 8, maxReplicatedPerPacket = 128;
constexpr std::size_t maxString = 256, maxPacket = 8192;
constexpr float authorityTick = 1.f / 60.f, worldBound = 4.f, moveSpeed = 3.f;

enum Kind : std::uint32_t { Welcome = 1, Input = 2, Snapshot = 3, Spawn = 4, Destroy = 5, Ownership = 6 };
constexpr std::uint32_t SpawnMesh = 1, SpawnVisible = 2, SpawnShadow = 4, SpawnSprite = 8, SpawnInterpolate = 16;

struct Counters {
    std::uint64_t sentPackets = 0, receivedPackets = 0, sentBytes = 0, receivedBytes = 0, rejected = 0;
};

using Host = std::unique_ptr<ENetHost, decltype(&enet_host_destroy)>;

float clampDelta(float dt) {
    return std::isfinite(dt) ? std::clamp(dt, 0.f, .1f) : 0.f;
}

glm::vec2 axes(const vaelith::Input& input) {
    float x = float(input.keys[GLFW_KEY_D] || input.keys[GLFW_KEY_RIGHT]) -
              float(input.keys[GLFW_KEY_A] || input.keys[GLFW_KEY_LEFT]);
    float z = float(input.keys[GLFW_KEY_S] || input.keys[GLFW_KEY_DOWN]) -
              float(input.keys[GLFW_KEY_W] || input.keys[GLFW_KEY_UP]);
    return glm::clamp(glm::vec2(x, z), -1.f, 1.f);
}

glm::vec2 normalized(glm::vec2 value) {
    if (!std::isfinite(value.x) || !std::isfinite(value.y))
        value = {};
    value = glm::clamp(value, -1.f, 1.f);
    const float length = glm::length(value);
    return length > 1 ? value / length : value;
}

struct Writer {
    std::vector<std::uint32_t> words;
    explicit Writer(Kind kind) {
        word(protocol);
        word(static_cast<std::uint32_t>(kind));
    }
    void word(std::uint32_t value) { words.push_back(ENET_HOST_TO_NET_32(value)); }
    void f32(float value) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof bits);
        word(bits);
    }
    void vec3(glm::vec3 value) {
        f32(value.x);
        f32(value.y);
        f32(value.z);
    }
    void vec4(glm::vec4 value) {
        f32(value.x);
        f32(value.y);
        f32(value.z);
        f32(value.w);
    }
    void str(std::string_view value) {
        const std::size_t length = std::min(value.size(), maxString);
        word(static_cast<std::uint32_t>(length));
        for (std::size_t i = 0; i < length; i += 4) {
            std::uint32_t packed = 0;
            for (std::size_t j = 0; j < 4 && i + j < length; ++j)
                packed |= static_cast<std::uint32_t>(static_cast<unsigned char>(value[i + j])) << (24 - 8 * j);
            word(packed);
        }
    }
    bool send(ENetPeer* peer, bool reliable, Counters& counters) const {
        if (!peer || words.size() * 4 > maxPacket)
            return false;
        const std::size_t length = words.size() * 4;
        std::unique_ptr<ENetPacket, decltype(&enet_packet_destroy)> packet(
            enet_packet_create(words.data(), length, reliable ? ENET_PACKET_FLAG_RELIABLE : 0),
            enet_packet_destroy);
        if (!packet)
            return false;
        if (enet_peer_send(peer, reliable ? 0 : 1, packet.get()) < 0)
            return false;
        ++counters.sentPackets;
        counters.sentBytes += length;
        packet.release(); // ENet owns the packet after a successful send.
        return true;
    }
};

std::uint32_t rawWord(const ENetPacket& packet, unsigned index) {
    const auto* p = packet.data + 4 * index;
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | p[3];
}

struct Reader {
    const ENetPacket* packet;
    unsigned cursor = 0;
    explicit Reader(const ENetPacket& p) : packet(&p) {}
    unsigned words() const { return unsigned(packet->dataLength / 4); }
    std::uint32_t word() {
        if (cursor >= words())
            throw std::runtime_error("Truncated network packet");
        return rawWord(*packet, cursor++);
    }
    float f32() {
        const std::uint32_t bits = word();
        float value = 0;
        std::memcpy(&value, &bits, sizeof value);
        if (!std::isfinite(value))
            throw std::runtime_error("Non-finite network float");
        return value;
    }
    glm::vec3 vec3() { return {f32(), f32(), f32()}; }
    glm::vec4 vec4() { return {f32(), f32(), f32(), f32()}; }
    std::string str() {
        const std::uint32_t length = word();
        if (length > maxString)
            throw std::runtime_error("Network string too long");
        const unsigned count = (length + 3) / 4;
        if (cursor + count > words())
            throw std::runtime_error("Truncated network string");
        std::string out;
        out.reserve(length);
        for (std::uint32_t i = 0; i < length; ++i) {
            const std::uint32_t packed = cursor + i / 4 < words() ? rawWord(*packet, cursor + i / 4) : 0;
            out.push_back(char((packed >> (24 - 8 * (i % 4))) & 0xFF));
        }
        cursor += count;
        return out;
    }
    bool done() const { return cursor == words(); }
};

Reader openPacket(const ENetPacket& packet, Kind kind, unsigned expectedWords = 0) {
    if (packet.dataLength % 4 != 0 || packet.dataLength < 8)
        throw std::runtime_error("Malformed network packet size");
    Reader reader{packet};
    if (reader.word() != protocol || reader.word() != static_cast<std::uint32_t>(kind))
        throw std::runtime_error("Unexpected network packet");
    if (expectedWords && reader.words() != expectedWords)
        throw std::runtime_error("Invalid network packet length");
    return reader;
}

void validateTransform(const Transform& t) {
    const auto finiteBound = [](glm::vec3 v, float bound) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
               std::abs(v.x) <= bound && std::abs(v.y) <= bound && std::abs(v.z) <= bound;
    };
    if (!finiteBound(t.position, 100000.f) || !finiteBound(t.rotation, 1e6f) ||
        !finiteBound(t.scale, 100000.f))
        throw std::runtime_error("Invalid network transform");
}

glm::vec4 playerColor(NetworkId owner) {
    switch (owner % 4) {
    case 1: return {.62f, .42f, .98f, 1};
    case 2: return {.18f, .82f, .78f, 1};
    case 3: return {.96f, .58f, .25f, 1};
    default: return {.45f, .85f, .42f, 1};
    }
}

Transform mixTransform(const Transform& a, const Transform& b, float t) {
    Transform out;
    out.position = glm::mix(a.position, b.position, t);
    out.rotation = glm::mix(a.rotation, b.rotation, t);
    out.scale = glm::mix(a.scale, b.scale, t);
    return out;
}

} // namespace

struct Network::Impl {
    Scene* scene = nullptr;
    Role role = Role::Offline;
    Status status = Status::Offline;
    std::string message, addressNote;
    int tickRate = 30;
    Host host{nullptr, &enet_host_destroy};
    ENetPeer* peer = nullptr;
    NetworkId localId = 0, nextClientId = 2;
    mutable Counters counters;

    struct ServerPeer {
        NetworkId id = 0;
        glm::vec2 move{};
        float stale = 0, credits = 64;
    };
    struct Replicated {
        NetworkId netId = 0, owner = 0;
        Id entity = 0;
        bool interpolate = true;
    };
    struct Interp {
        Transform from, to;
        NetworkId owner = 0;
        float age = 0;
        bool initialized = false;
        bool interpolate = true;
    };

    std::map<ENetPeer*, ServerPeer> peers;
    std::map<NetworkId, Replicated> entries;
    std::map<NetworkId, Id> byNetId;
    std::map<Id, NetworkId> byEntity;
    std::map<NetworkId, Interp> interp;
    std::set<Id> dynamicEntities; // client-spawned entities removed on disconnect
    std::set<Id> serverCreated;   // host-owned avatar entities removed when hosting stops
    std::map<Id, NetworkIdentity> authoredBefore; // restored on client disconnect
    std::uint32_t snapshotSeq = 0, inputSeq = 0, lastSnapshotSeq = 0;
    float moveAccumulator = 0, sendAccumulator = 0, inputAccumulator = 0, connectAge = 0;
    glm::vec2 localMove{};

    void resetState() {
        peers.clear();
        entries.clear();
        byNetId.clear();
        byEntity.clear();
        interp.clear();
        dynamicEntities.clear();
        serverCreated.clear();
        authoredBefore.clear();
        counters = {};
        localId = 0;
        nextClientId = 2;
        snapshotSeq = inputSeq = lastSnapshotSeq = 0;
        moveAccumulator = sendAccumulator = inputAccumulator = connectAge = 0;
        localMove = {};
        peer = nullptr;
        host.reset();
    }

    void clearClientEntities() {
        if (scene) {
            for (Id id : dynamicEntities)
                if (scene->find(id))
                    scene->destroy(id);
            for (auto& [id, original] : authoredBefore) {
                if (auto* entity = scene->find(id))
                    entity->network = original;
            }
        }
        dynamicEntities.clear();
        authoredBefore.clear();
        byNetId.clear();
        byEntity.clear();
        interp.clear();
        lastSnapshotSeq = 0;
    }

    void createServerHost(std::uint16_t port) {
        ensureEnet();
        ENetAddress addr{};
        addr.host = ENET_HOST_ANY; // listen on all IPv4 interfaces for LAN or loopback play
        addr.port = port;
        host.reset(enet_host_create(&addr, maxPeers, 2, 128 * 1024, 128 * 1024));
        if (!host)
            throw std::runtime_error("Could not create ENet server. Check that the port is available.");
        host->maximumPacketSize = maxPacket;
        host->maximumWaitingData = 64 * 1024;
        if (enet_socket_get_address(host->socket, &addr) != 0)
            throw std::runtime_error("Could not query local ENet port");
        addressNote = "0.0.0.0:" + std::to_string(addr.port);
    }

    void createClientHost(const std::string& address, std::uint16_t port) {
        ensureEnet();
        host.reset(enet_host_create(nullptr, 1, 2, 128 * 1024, 128 * 1024));
        if (!host)
            throw std::runtime_error("Could not create ENet client host");
        host->maximumPacketSize = maxPacket;
        host->maximumWaitingData = 64 * 1024;
        ENetAddress addr{};
        addr.port = port;
        if (enet_address_set_host(&addr, address.c_str()) != 0)
            throw std::runtime_error("Cannot resolve server address " + address);
        peer = enet_host_connect(host.get(), &addr, 2, protocol);
        if (!peer)
            throw std::runtime_error("Cannot connect to ENet server");
        addressNote = address + ":" + std::to_string(port);
    }

    NetworkId assignNetworkId(Entity& entity) {
        if (!entity.network)
            entity.network.emplace();
        auto& identity = *entity.network;
        NetworkId chosen = 0;
        if (identity.id != 0) {
            if (!byNetId.contains(identity.id) && identity.id < 0xFFFFFFFFu)
                chosen = identity.id;
            else
                warn("Duplicate network identity ignored for " + entity.name);
        }
        if (chosen == 0) {
            if (entity.id > 0 && entity.id < 0xFFFFFFFFu && !byNetId.contains(NetworkId(entity.id)))
                chosen = NetworkId(entity.id);
        }
        if (chosen == 0) {
            for (NetworkId candidate = 1; candidate < 0xFFFFFFFFu; ++candidate)
                if (!byNetId.contains(candidate)) {
                    chosen = candidate;
                    break;
                }
        }
        if (chosen == 0)
            throw std::runtime_error("Network entity ID space exhausted");
        identity.id = chosen;
        return chosen;
    }

    Id spawnPlayerEntity(NetworkId owner) {
        if (!scene)
            return 0;
        const std::string label = owner == 1 ? "Host Player" : "Player " + std::to_string(owner);
        auto& entity = scene->create(label);
        const float x = owner % 2 ? -1.5f : 1.5f;
        const float z = ((owner / 2) % 2) ? 1.5f : 0.f;
        entity.transform.position = {x, .5f, z};
        entity.transform.scale = {.85f, .85f, .85f};
        auto& mesh = entity.mesh.emplace();
        mesh.shape = Shape::Cube;
        mesh.material.color = playerColor(owner);
        entity.network = NetworkIdentity{0, 0, true, true};
        const Id id = entity.id;
        auto* created = scene->find(id);
        NetworkId netId = assignNetworkId(*created);
        created->network->owner = owner;
        Replicated rep{netId, owner, id, true};
        entries.emplace(netId, rep);
        byNetId.emplace(netId, id);
        byEntity.emplace(id, netId);
        serverCreated.insert(id);
        return id;
    }

    void sendSpawn(ENetPeer* target, const Replicated& rep) const {
        if (!scene)
            return;
        const auto* entity = scene->find(rep.entity);
        if (!entity)
            return;
        Writer writer(Spawn);
        writer.word(rep.netId);
        writer.word(rep.owner);
        std::uint32_t flags = 0;
        if (entity->mesh) {
            flags |= SpawnMesh;
            if (entity->mesh->visible)
                flags |= SpawnVisible;
            if (entity->mesh->castShadow)
                flags |= SpawnShadow;
        }
        if (entity->sprite)
            flags |= SpawnSprite;
        if (rep.interpolate)
            flags |= SpawnInterpolate;
        writer.word(flags);
        writer.word(entity->mesh ? static_cast<std::uint32_t>(entity->mesh->shape) : 0);
        writer.vec4(entity->mesh ? entity->mesh->material.color : glm::vec4(1));
        writer.vec3(entity->transform.position);
        writer.vec3(entity->transform.rotation);
        writer.vec3(entity->transform.scale);
        writer.vec4(entity->sprite ? entity->sprite->color : glm::vec4(1));
        writer.str(entity->name);
        writer.str(entity->mesh ? entity->mesh->model : "");
        writer.str(entity->sprite ? entity->sprite->texture : "");
        writer.send(target, true, counters);
    }

    void sendDestroy(ENetPeer* target, NetworkId netId) const {
        Writer writer(Destroy);
        writer.word(netId);
        writer.send(target, true, counters);
    }

    void sendOwnership(ENetPeer* target, NetworkId netId, NetworkId owner) const {
        Writer writer(Ownership);
        writer.word(netId);
        writer.word(owner);
        writer.send(target, true, counters);
    }

    void broadcastSpawn(const Replicated& rep) {
        for (auto& [peerPtr, state] : peers)
            sendSpawn(peerPtr, rep);
    }

    void broadcastDestroy(NetworkId netId) {
        for (auto& [peerPtr, state] : peers)
            sendDestroy(peerPtr, netId);
    }

    void broadcastOwnership(NetworkId netId, NetworkId owner) {
        for (auto& [peerPtr, state] : peers)
            sendOwnership(peerPtr, netId, owner);
    }

    void broadcastSnapshot() {
        std::vector<const Replicated*> live;
        if (scene)
            for (const auto& [netId, rep] : entries)
                if (scene->find(rep.entity))
                    live.push_back(&rep);
        const std::size_t chunks = live.empty() ? 1 : (live.size() + maxReplicatedPerPacket - 1) / maxReplicatedPerPacket;
        for (std::size_t chunk = 0; chunk < chunks; ++chunk) {
            const std::size_t start = chunk * maxReplicatedPerPacket;
            const std::size_t count = std::min<std::size_t>(maxReplicatedPerPacket, live.size() - start);
            Writer writer(Snapshot);
            writer.word(++snapshotSeq);
            writer.word(static_cast<std::uint32_t>(count));
            for (std::size_t i = 0; i < count; ++i) {
                const auto& rep = *live[start + i];
                const auto* entity = scene->find(rep.entity);
                writer.word(rep.netId);
                writer.word(rep.owner);
                writer.vec3(entity->transform.position);
                writer.vec3(entity->transform.rotation);
                writer.vec3(entity->transform.scale);
            }
            for (auto& [peerPtr, state] : peers)
                writer.send(peerPtr, false, counters);
        }
    }

    void syncServerEntities() {
        if (!scene)
            return;
        std::vector<NetworkId> removed;
        for (const auto& [netId, rep] : entries) {
            const auto* entity = scene->find(rep.entity);
            if (!entity || !entity->network || !entity->network->replicated || entity->network->id != netId)
                removed.push_back(netId);
        }
        for (NetworkId netId : removed) {
            auto it = entries.find(netId);
            if (it == entries.end())
                continue;
            const Id entityId = it->second.entity;
            byNetId.erase(netId);
            byEntity.erase(entityId);
            serverCreated.erase(entityId);
            entries.erase(it);
            broadcastDestroy(netId);
        }
        for (auto& [id, entity] : scene->entities) {
            if (!entity.network || !entity.network->replicated)
                continue;
            auto mapped = byEntity.find(id);
            if (mapped == byEntity.end()) {
                const NetworkId netId = assignNetworkId(entity);
                Replicated rep{netId, entity.network->owner, id, entity.network->interpolate};
                entries.emplace(netId, rep);
                byNetId.emplace(netId, id);
                byEntity.emplace(id, netId);
                broadcastSpawn(entries.at(netId));
            } else {
                const NetworkId netId = mapped->second;
                auto& rep = entries.at(netId);
                if (entity.network->id != netId)
                    entity.network->id = netId;
                if (rep.owner != entity.network->owner) {
                    rep.owner = entity.network->owner;
                    broadcastOwnership(netId, rep.owner);
                }
                if (rep.interpolate != entity.network->interpolate) {
                    rep.interpolate = entity.network->interpolate;
                    broadcastSpawn(rep);
                }
            }
        }
    }

    void stepAuthority(float dt) {
        for (auto& [peerPtr, state] : peers) {
            state.credits = std::min(64.f, state.credits + 60.f * dt);
            state.stale += dt;
        }
        if (!scene)
            return;
        for (auto& [netId, rep] : entries) {
            auto* entity = scene->find(rep.entity);
            if (!entity)
                continue;
            glm::vec2 movement{};
            if (rep.owner == localId) {
                movement = localMove;
            } else if (rep.owner != 0) {
                for (const auto& [peerPtr, state] : peers)
                    if (state.id == rep.owner && state.stale <= .25f) {
                        movement = state.move;
                        break;
                    }
            }
            entity->transform.position.x =
                std::clamp(entity->transform.position.x + movement.x * moveSpeed * dt, -worldBound, worldBound);
            entity->transform.position.z =
                std::clamp(entity->transform.position.z + movement.y * moveSpeed * dt, -worldBound, worldBound);
        }
    }

    void serviceServer() {
        if (!host)
            return;
        ENetEvent event{};
        for (int guard = 0; guard < 256 && enet_host_service(host.get(), &event, 0) > 0; ++guard) {
            if (event.type == ENET_EVENT_TYPE_CONNECT) {
                const NetworkId id = nextClientId++;
                peers.emplace(event.peer, ServerPeer{id});
                Writer welcome(Welcome);
                welcome.word(id);
                welcome.word(static_cast<std::uint32_t>(tickRate));
                welcome.send(event.peer, true, counters);
                const Id avatar = spawnPlayerEntity(id);
                const auto* avatarEntity = scene ? scene->find(avatar) : nullptr;
                const NetworkId avatarNet = avatarEntity && avatarEntity->network ? avatarEntity->network->id : 0;
                // Give the new peer every replicated entity, including its own avatar.
                for (const auto& [netId, rep] : entries)
                    sendSpawn(event.peer, rep);
                if (avatarNet) {
                    auto it = entries.find(avatarNet);
                    if (it != entries.end())
                        for (auto& [peerPtr, state] : peers)
                            if (peerPtr != event.peer)
                                sendSpawn(peerPtr, it->second);
                }
                info("Network client " + std::to_string(id) + " connected");
            } else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
                auto it = peers.find(event.peer);
                if (it == peers.end())
                    continue;
                const NetworkId id = it->second.id;
                peers.erase(it);
                std::vector<NetworkId> owned;
                for (const auto& [netId, rep] : entries)
                    if (rep.owner == id)
                        owned.push_back(netId);
                for (NetworkId netId : owned) {
                    auto entry = entries.find(netId);
                    if (entry == entries.end())
                        continue;
                    const Id entityId = entry->second.entity;
                    byNetId.erase(netId);
                    byEntity.erase(entityId);
                    serverCreated.erase(entityId);
                    entries.erase(entry);
                    if (scene)
                        scene->destroy(entityId);
                    broadcastDestroy(netId);
                }
                info("Network client " + std::to_string(id) + " disconnected");
            } else if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                std::unique_ptr<ENetPacket, decltype(&enet_packet_destroy)> packet(event.packet, enet_packet_destroy);
                ++counters.receivedPackets;
                counters.receivedBytes += packet->dataLength;
                auto peerIt = peers.find(event.peer);
                if (peerIt == peers.end()) {
                    ++counters.rejected;
                    continue;
                }
                try {
                    if (event.channelID != 1)
                        throw std::runtime_error("Unexpected reliable client packet");
                    Reader reader = openPacket(*packet, Input, 5);
                    (void)reader.word(); // client input sequence
                    const float x = reader.f32(), z = reader.f32();
                    if (!reader.done() || std::abs(x) > 1.0001f || std::abs(z) > 1.0001f)
                        throw std::runtime_error("Invalid input axes");
                    if (peerIt->second.credits < 1) {
                        ++counters.rejected;
                        continue;
                    }
                    --peerIt->second.credits;
                    peerIt->second.move = normalized({x, z});
                    peerIt->second.stale = 0;
                } catch (const std::exception&) {
                    ++counters.rejected;
                }
            }
        }
    }

    void updateServer(float dt, const vaelith::Input& input) {
        serviceServer();
        if (!host)
            return;
        syncServerEntities();
        localMove = axes(input);
        moveAccumulator += dt;
        while (moveAccumulator >= authorityTick) {
            stepAuthority(authorityTick);
            moveAccumulator -= authorityTick;
        }
        sendAccumulator += dt;
        const float snapshotInterval = 1.f / tickRate;
        while (sendAccumulator >= snapshotInterval) {
            broadcastSnapshot();
            sendAccumulator -= snapshotInterval;
        }
        enet_host_flush(host.get());
    }

    void setSnapshotTransform(NetworkId netId, NetworkId owner, const Transform& target) {
        auto& state = interp[netId];
        if (!state.initialized) {
            state.from = state.to = target;
            state.age = 0;
            state.initialized = true;
        } else {
            const float interval = 1.f / tickRate;
            const float a = interval > 0 ? std::clamp(state.age / interval, 0.f, 1.f) : 1.f;
            state.from = mixTransform(state.from, state.to, a);
            state.to = target;
            state.age = 0;
        }
        state.owner = owner;
    }

    void applySpawn(NetworkId netId, NetworkId owner, std::uint32_t flags, Shape shape,
                    glm::vec4 meshColor, const Transform& transform, glm::vec4 spriteColor,
                    const std::string& name, const std::string& model, const std::string& texture) {
        if (!scene)
            return;
        const bool interpolate = (flags & SpawnInterpolate) != 0;
        Id local = 0;
        if (auto it = byNetId.find(netId); it != byNetId.end()) {
            local = it->second;
            if (!scene->find(local)) {
                byNetId.erase(it);
                byEntity.erase(local);
                local = 0;
            }
        }
        if (!local) {
            for (auto& [id, entity] : scene->entities) {
                if (byEntity.contains(id) || !entity.network || !entity.network->replicated)
                    continue;
                if (entity.network->id == netId || (entity.network->id == 0 && id == netId)) {
                    local = id;
                    byNetId[netId] = local;
                    byEntity[local] = netId;
                    break;
                }
            }
        }
        const bool created = local == 0;
        Entity* entity = nullptr;
        if (created) {
            entity = &scene->create(name.empty() ? "Network entity" : name);
            local = entity->id;
            byNetId[netId] = local;
            byEntity[local] = netId;
            dynamicEntities.insert(local);
            entity->transform = transform;
            if (flags & SpawnMesh) {
                auto& mesh = entity->mesh.emplace();
                mesh.shape = shape;
                mesh.material.color = meshColor;
                mesh.visible = (flags & SpawnVisible) != 0;
                mesh.castShadow = (flags & SpawnShadow) != 0;
                mesh.model = model;
            }
            if (flags & SpawnSprite) {
                auto& sprite = entity->sprite.emplace();
                sprite.texture = texture;
                sprite.color = spriteColor;
            }
        } else {
            entity = scene->find(local);
            if (!entity) {
                byNetId.erase(netId);
                byEntity.erase(local);
                return;
            }
            entity->transform = transform;
        }
        entity->network = NetworkIdentity{netId, owner, true, interpolate};
        auto state = interp.find(netId);
        if (state != interp.end() && state->second.initialized) {
            state->second.owner = owner;
            state->second.interpolate = interpolate;
            entity->transform = state->second.to;
        } else {
            auto& next = interp[netId];
            next.from = next.to = transform;
            next.owner = owner;
            next.interpolate = interpolate;
            next.age = 0;
            next.initialized = true;
        }
    }

    void applyDestroy(NetworkId netId) {
        auto it = byNetId.find(netId);
        if (it == byNetId.end())
            return;
        const Id local = it->second;
        byNetId.erase(it);
        byEntity.erase(local);
        dynamicEntities.erase(local);
        interp.erase(netId);
        if (scene && scene->find(local))
            scene->destroy(local);
    }

    void applyOwnership(NetworkId netId, NetworkId owner) {
        auto it = byNetId.find(netId);
        if (it == byNetId.end())
            return;
        if (auto* entity = scene ? scene->find(it->second) : nullptr) {
            if (!entity->network)
                entity->network.emplace();
            entity->network->owner = owner;
        }
        auto state = interp.find(netId);
        if (state != interp.end())
            state->second.owner = owner;
    }

    void decodeClientPacket(const ENetPacket& packet, unsigned channel) {
        if (packet.dataLength < 8 || packet.dataLength % 4 != 0)
            throw std::runtime_error("Malformed network packet size");
        Reader peek{packet};
        if (peek.word() != protocol)
            throw std::runtime_error("Wrong network protocol");
        const std::uint32_t kind = peek.word();
        switch (kind) {
        case Welcome: {
            if (channel != 0)
                throw std::runtime_error("Wrong welcome channel");
            Reader reader = openPacket(packet, Welcome, 4);
            const NetworkId id = reader.word();
            const std::uint32_t rate = reader.word();
            if (!id || rate < 1 || rate > 240 || !reader.done())
                throw std::runtime_error("Invalid welcome packet");
            localId = id;
            tickRate = int(rate);
            status = Status::Connected;
            message = "Connected to " + addressNote;
            info("Network connected to " + addressNote + " as player " + std::to_string(id));
            connectAge = 0;
            inputAccumulator = 1.f / tickRate;
            break;
        }
        case Spawn: {
            if (channel != 0)
                throw std::runtime_error("Wrong spawn channel");
            Reader reader = openPacket(packet, Spawn);
            const NetworkId netId = reader.word(), owner = reader.word();
            const std::uint32_t flags = reader.word(), shape = reader.word();
            if (!netId || owner >= 0xFFFFFFFEu || (flags & ~31u) || shape > static_cast<std::uint32_t>(Shape::Model))
                throw std::runtime_error("Invalid spawn metadata");
            const glm::vec4 meshColor = reader.vec4();
            Transform transform;
            transform.position = reader.vec3();
            transform.rotation = reader.vec3();
            transform.scale = reader.vec3();
            validateTransform(transform);
            const glm::vec4 spriteColor = reader.vec4();
            const std::string name = reader.str(), model = reader.str(), texture = reader.str();
            if (!reader.done())
                throw std::runtime_error("Trailing spawn data");
            applySpawn(netId, owner, flags, Shape(shape), meshColor, transform, spriteColor, name, model, texture);
            break;
        }
        case Destroy: {
            if (channel != 0)
                throw std::runtime_error("Wrong destroy channel");
            Reader reader = openPacket(packet, Destroy, 3);
            const NetworkId netId = reader.word();
            if (!netId)
                throw std::runtime_error("Invalid destroy metadata");
            applyDestroy(netId);
            break;
        }
        case Ownership: {
            if (channel != 0)
                throw std::runtime_error("Wrong ownership channel");
            Reader reader = openPacket(packet, Ownership, 4);
            const NetworkId netId = reader.word(), owner = reader.word();
            if (!netId || owner >= 0xFFFFFFFEu)
                throw std::runtime_error("Invalid ownership metadata");
            applyOwnership(netId, owner);
            break;
        }
        case Snapshot: {
            if (channel != 1)
                throw std::runtime_error("Wrong snapshot channel");
            Reader reader = openPacket(packet, Snapshot);
            const std::uint32_t seq = reader.word(), count = reader.word();
            if (count > maxReplicatedPerPacket || reader.words() != 4 + 11 * count)
                throw std::runtime_error("Invalid snapshot length");
            if (lastSnapshotSeq && seq <= lastSnapshotSeq)
                return; // Out-of-order unreliable snapshot.
            lastSnapshotSeq = seq;
            for (std::uint32_t i = 0; i < count; ++i) {
                const NetworkId netId = reader.word(), owner = reader.word();
                Transform transform;
                transform.position = reader.vec3();
                transform.rotation = reader.vec3();
                transform.scale = reader.vec3();
                if (!netId || owner >= 0xFFFFFFFEu)
                    throw std::runtime_error("Invalid snapshot entity");
                validateTransform(transform);
                setSnapshotTransform(netId, owner, transform);
            }
            if (!reader.done())
                throw std::runtime_error("Trailing snapshot data");
            break;
        }
        default:
            throw std::runtime_error("Unknown network message");
        }
    }

    void closeClient(bool failed) {
        if (peer)
            enet_peer_disconnect_now(peer, 0);
        peer = nullptr;
        host.reset();
        clearClientEntities();
        localId = 0;
        role = Role::Offline;
        status = failed ? Status::Failed : Status::Disconnected;
        message = failed ? "Connection failed: " + addressNote : "Disconnected from " + addressNote;
    }

    void pruneMissingMappings() {
        if (!scene)
            return;
        std::vector<Id> missing;
        for (const auto& [id, netId] : byEntity)
            if (!scene->find(id))
                missing.push_back(id);
        for (Id id : missing) {
            auto it = byEntity.find(id);
            if (it == byEntity.end())
                continue;
            const NetworkId netId = it->second;
            byEntity.erase(it);
            byNetId.erase(netId);
            dynamicEntities.erase(id);
            interp.erase(netId);
        }
    }

    void applyClientTransforms(float dt) {
        if (!scene)
            return;
        const float interval = 1.f / tickRate;
        for (auto& [netId, state] : interp) {
            state.age = std::min(interval, state.age + dt);
            auto mapped = byNetId.find(netId);
            if (mapped == byNetId.end())
                continue;
            auto* entity = scene->find(mapped->second);
            if (!entity)
                continue;
            const bool own = localId && state.owner == localId;
            if (own || !state.interpolate) {
                entity->transform = state.to;
            } else {
                const float alpha = interval > 0 ? std::clamp(state.age / interval, 0.f, 1.f) : 1.f;
                entity->transform = mixTransform(state.from, state.to, alpha);
            }
        }
    }

    void serviceClient() {
        if (!host)
            return;
        bool lost = false, wasConnecting = false;
        ENetEvent event{};
        for (int guard = 0; guard < 128 && enet_host_service(host.get(), &event, 0) > 0; ++guard) {
            if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                std::unique_ptr<ENetPacket, decltype(&enet_packet_destroy)> packet(event.packet, enet_packet_destroy);
                ++counters.receivedPackets;
                counters.receivedBytes += packet->dataLength;
                if (event.peer != peer) {
                    ++counters.rejected;
                    continue;
                }
                try {
                    decodeClientPacket(*packet, event.channelID);
                } catch (const std::exception&) {
                    ++counters.rejected;
                }
            } else if (event.type == ENET_EVENT_TYPE_DISCONNECT && event.peer == peer) {
                lost = true;
                wasConnecting = status == Status::Connecting || localId == 0;
                break;
            }
        }
        if (lost)
            closeClient(wasConnecting || status == Status::Failed);
    }

    void updateClient(float dt, const vaelith::Input& input) {
        serviceClient();
        if (!host)
            return;
        if (status == Status::Connecting && localId == 0) {
            connectAge += dt;
            if (connectAge > 5.f) {
                closeClient(true);
                return;
            }
        }
        if (status == Status::Connected) {
            inputAccumulator += dt;
            const float interval = 1.f / tickRate;
            if (inputAccumulator >= interval && peer) {
                inputAccumulator = std::fmod(inputAccumulator, interval);
                const glm::vec2 axesValue = normalized(axes(input));
                Writer writer(Input);
                writer.word(++inputSeq);
                writer.f32(axesValue.x);
                writer.f32(axesValue.y);
                writer.send(peer, false, counters);
            }
        }
        applyClientTransforms(dt);
        pruneMissingMappings();
        enet_host_flush(host.get());
    }

    void updatePing() {
        double sum = 0;
        int count = 0;
        if (role == Role::Server) {
            for (const auto& [peerPtr, state] : peers)
                if (peerPtr->state == ENET_PEER_STATE_CONNECTED) {
                    sum += peerPtr->roundTripTime;
                    ++count;
                }
        } else if (peer && peer->state == ENET_PEER_STATE_CONNECTED) {
            sum = peer->roundTripTime;
            count = 1;
        }
        lastPingMs = count ? sum / count : 0;
    }
    double lastPingMs = 0;
};

Network::Network() : impl(std::make_unique<Impl>()) {}
Network::~Network() {
    disconnect();
}

void Network::bind(Scene* scene) {
    disconnect();
    impl->resetState();
    impl->role = Role::Offline;
    impl->status = Status::Offline;
    impl->message.clear();
    impl->addressNote.clear();
    impl->scene = scene;
}

void Network::host(std::uint16_t port, int tickRate) {
    if (!impl->scene)
        throw std::runtime_error("Network scene is not bound");
    disconnect();
    impl->resetState();
    impl->scene = impl->scene;
    impl->tickRate = std::clamp(tickRate, 1, 240);
    impl->createServerHost(port);
    impl->role = Role::Server;
    impl->status = Status::Connected;
    impl->localId = 1;
    impl->nextClientId = 2;
    impl->message = "Hosting on " + impl->addressNote;
    impl->spawnPlayerEntity(1);
    impl->syncServerEntities();
    info("Network server listening on " + impl->addressNote);
}

void Network::connect(const std::string& hostName, std::uint16_t port, int tickRate) {
    if (!impl->scene)
        throw std::runtime_error("Network scene is not bound");
    disconnect();
    impl->resetState();
    impl->tickRate = std::clamp(tickRate, 1, 240);
    impl->authoredBefore.clear();
    for (const auto& [id, entity] : impl->scene->entities)
        if (entity.network)
            impl->authoredBefore.emplace(id, *entity.network);
    impl->role = Role::Client;
    impl->status = Status::Connecting;
    try {
        impl->createClientHost(hostName.empty() ? "127.0.0.1" : hostName, port);
        impl->message = "Connecting to " + impl->addressNote;
        info("Connecting to " + impl->addressNote);
    } catch (...) {
        impl->status = Status::Failed;
        impl->message = "Could not connect to " + hostName + ":" + std::to_string(port);
        impl->role = Role::Offline;
        impl->host.reset();
        throw;
    }
}

void Network::disconnect() {
    if (!impl)
        return;
    const Role previous = impl->role;
    if (previous == Role::Server) {
        if (impl->host) {
            for (auto& [peerPtr, state] : impl->peers)
                enet_peer_disconnect_now(peerPtr, 0);
        }
        if (impl->scene) {
            for (Id id : impl->serverCreated)
                if (impl->scene->find(id))
                    impl->scene->destroy(id);
        }
        impl->serverCreated.clear();
        impl->host.reset();
        impl->resetState();
        impl->role = Role::Offline;
        impl->status = Status::Disconnected;
        impl->message = "Server stopped";
        return;
    }
    if (previous == Role::Client || impl->peer || impl->host) {
        if (impl->peer)
            enet_peer_disconnect_now(impl->peer, 0);
        impl->peer = nullptr;
        impl->host.reset();
        impl->clearClientEntities();
        impl->resetState();
        impl->role = Role::Offline;
        impl->status = Status::Disconnected;
        impl->message = "Disconnected";
    }
}

void Network::update(float seconds, const vaelith::Input& input) {
    if (!impl->host || !impl->scene)
        return;
    const float dt = clampDelta(seconds);
    if (impl->role == Role::Server) {
        impl->updateServer(dt, input);
        impl->updatePing();
    } else if (impl->role == Role::Client) {
        impl->updateClient(dt, input);
        impl->updatePing();
    }
}

Role Network::role() const {
    return impl->role;
}
Status Network::status() const {
    return impl->status;
}
bool Network::isServer() const {
    return impl->role == Role::Server;
}
bool Network::isClient() const {
    return impl->role == Role::Client;
}
bool Network::online() const {
    return impl->role != Role::Offline && (impl->status == Status::Connected || impl->status == Status::Connecting);
}

NetworkStats Network::stats() const {
    NetworkStats result;
    result.role = impl->role;
    result.status = impl->status;
    result.localId = impl->localId;
    result.tickRate = static_cast<std::uint32_t>(impl->tickRate);
    result.peers = impl->role == Role::Server ? static_cast<std::uint32_t>(impl->peers.size())
                                              : (impl->status == Status::Connected ? 1u : 0u);
    result.replicated = impl->role == Role::Server ? static_cast<std::uint32_t>(impl->entries.size())
                                                   : static_cast<std::uint32_t>(impl->byNetId.size());
    result.packetsSent = impl->counters.sentPackets;
    result.packetsReceived = impl->counters.receivedPackets;
    result.bytesSent = impl->counters.sentBytes;
    result.bytesReceived = impl->counters.receivedBytes;
    result.rejected = impl->counters.rejected;
    result.pingMs = impl->lastPingMs;
    result.address = impl->addressNote;
    result.message = impl->message;
    return result;
}

const std::string& Network::address() const {
    return impl->addressNote;
}

Id Network::localEntity() const {
    if (!impl->scene || !impl->localId)
        return 0;
    for (const auto& [id, entity] : impl->scene->entities)
        if (entity.network && entity.network->replicated && entity.network->owner == impl->localId)
            return id;
    return 0;
}

Id Network::entityForNetwork(NetworkId id) const {
    auto it = impl->byNetId.find(id);
    if (it == impl->byNetId.end() || !impl->scene || !impl->scene->find(it->second))
        return 0;
    return it->second;
}

NetworkId Network::networkIdFor(Id entity) const {
    if (!impl->scene)
        return 0;
    const auto* object = impl->scene->find(entity);
    return object && object->network && object->network->replicated ? object->network->id : 0;
}

NetworkId Network::ownerOf(Id entity) const {
    if (!impl->scene)
        return 0;
    const auto* object = impl->scene->find(entity);
    return object && object->network ? object->network->owner : 0;
}

bool Network::hasAuthority(Id entity) const {
    if (!impl->scene || !impl->scene->find(entity))
        return false;
    if (impl->role != Role::Client)
        return true;
    const auto* object = impl->scene->find(entity);
    return impl->localId != 0 && object->network && object->network->owner == impl->localId;
}

bool Network::replicate(Id entity, std::optional<NetworkId> owner) {
    if (!impl->scene || impl->role != Role::Server)
        return false;
    auto* object = impl->scene->find(entity);
    if (!object)
        return false;
    if (!object->network)
        object->network.emplace();
    auto& identity = *object->network;
    identity.replicated = true;
    if (owner)
        identity.owner = *owner;
    impl->syncServerEntities();
    return true;
}

bool Network::setOwner(Id entity, NetworkId owner) {
    if (!impl->scene || impl->role != Role::Server)
        return false;
    auto* object = impl->scene->find(entity);
    if (!object)
        return false;
    if (!object->network)
        object->network.emplace();
    object->network->replicated = true;
    object->network->owner = owner;
    impl->syncServerEntities();
    return true;
}
} // namespace vaelith::net
