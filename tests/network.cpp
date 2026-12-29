#include "engine/networking/Local.hpp"
#include "engine/networking/Network.hpp"
#include "engine/scene/Scene.hpp"
#include <GLFW/glfw3.h>
#include <enet/enet.h>
#include <iostream>
#include <stdexcept>
using namespace vaelith::net;

void check(bool value, const char* why) {
    if (!value)
        throw std::runtime_error(why);
}
int main() try {
    Server server;
    Client a(server.port()), b(server.port());
    auto step = [&](glm::vec2 m = {}, glm::vec2 n = {}) {
        a.update(1.f / 60, m);
        b.update(1.f / 60, n);
        server.update(1.f / 60);
    };
    for (int i = 0; i < 60; ++i)
        step();
    check(a.id() && b.id() && a.id() != b.id(), "Unique reliable player IDs missing");
    check(server.positions().size() == 2 && a.positions().size() == 2 && b.positions().size() == 2,
          "Join replication");
    auto start = server.positions().at(a.id());
    bool interpolated = false;
    for (int i = 0; i < 45; ++i) {
        step({0, 1}, {0, -1});
        interpolated |= a.positions().at(a.id()) != a.snapshot().at(a.id());
    }
    check(interpolated, "Interpolation never produced an intermediate sample");
    check(server.positions().at(a.id()).z > 1.8f && server.positions().at(b.id()).z < -1.8f,
          "Independent commands");
    check(glm::length(server.positions().at(a.id()) - start) <= 2.26f, "Exceeded speed limit");
    for (int i = 0; i < 60; ++i)
        step();
    for (auto& [id, pos] : server.positions()) {
        check(glm::length(pos - b.positions().at(id)) < .001f &&
                  glm::length(pos - a.positions().at(id)) < .001f,
              "Peer did not converge to server state");
    }
    for (int i = 0; i < 300; ++i)
        step({1e5f, 1e5f});
    check(server.positions().at(a.id()).x == 4 && server.rejectedPackets() == 0, "Position limits");
    a.disconnect();
    for (int i = 0; i < 60; ++i)
        step();
    check(server.positions().size() == 1 && b.positions().size() == 1 && a.id() == 0, "Disconnect");

    // A client sending an unsupported wire format must not move any existing player.
    auto address = ENetAddress{};
    address.port = server.port();
    enet_address_set_host_ip(&address, "127.0.0.1");
    auto other = std::unique_ptr<ENetHost, decltype(&enet_host_destroy)>(
        enet_host_create(nullptr, 1, 2, 0, 0), enet_host_destroy);
    check(other != nullptr, "Could not create test client");
    auto* peer = enet_host_connect(other.get(), &address, 2, 0);
    check(peer != nullptr, "Could not create local peer");
    ENetEvent ev{};
    for (int i = 0; i < 100 && !server.rejectedPackets(); i++) {
        if (enet_host_service(other.get(), &ev, 0) > 0) {
            if (ev.type == ENET_EVENT_TYPE_CONNECT) {
                unsigned char bytes[] = {1, 2};
                enet_peer_send(peer, 1, enet_packet_create(bytes, sizeof bytes, 0));
                enet_host_flush(other.get());
            } else if (ev.type == ENET_EVENT_TYPE_RECEIVE)
                enet_packet_destroy(ev.packet);
        }
        step();
    }
    check(server.rejectedPackets() == 1, "Malformed packet not rejected");

    // Runtime replication: two clients join an authoritative scene, receive each other's
    // avatars, move through server-validated input, replicate lifecycle events and leave cleanly.
    {
        vaelith::Scene hostScene, aScene, bScene;
        vaelith::net::Network hostNet, aNet, bNet;
        hostNet.bind(&hostScene);
        hostNet.host(0, 60);
        const auto endpoint = hostNet.address();
        auto colon = endpoint.rfind(':');
        check(colon != std::string::npos, "Host did not report its bound address");
        const auto port = std::uint16_t(std::stoi(endpoint.substr(colon + 1)));
        aNet.bind(&aScene);
        bNet.bind(&bScene);
        aNet.connect("127.0.0.1", port, 30);
        bNet.connect("127.0.0.1", port, 30);
        vaelith::Input none, right, left;
        right.keys[GLFW_KEY_D] = true;
        left.keys[GLFW_KEY_A] = true;
        auto pump = [&](int count, const vaelith::Input& hostInput = {}, const vaelith::Input& aInput = {},
                        const vaelith::Input& bInput = {}) {
            for (int i = 0; i < count; ++i) {
                hostNet.update(1.f / 60, hostInput);
                aNet.update(1.f / 60, aInput);
                bNet.update(1.f / 60, bInput);
            }
        };
        pump(90);
        auto hostStats = hostNet.stats();
        auto aStats = aNet.stats();
        auto bStats = bNet.stats();
        check(hostStats.role == vaelith::net::Role::Server && hostStats.status == vaelith::net::Status::Connected &&
                  hostStats.tickRate == 60 && hostStats.peers == 2,
              "Server did not accept two replication clients");
        check(aStats.status == vaelith::net::Status::Connected && bStats.status == vaelith::net::Status::Connected &&
                  aStats.localId && bStats.localId && aStats.localId != bStats.localId &&
                  aStats.tickRate == 60,
              "Client welcome handshake or configured tick rate failed");
        check(hostScene.entities.size() == 3 && aScene.entities.size() == 3 && bScene.entities.size() == 3,
              "Initial avatar spawn replication failed");
        check(aNet.localEntity() && bNet.localEntity() && hostNet.localEntity(), "Missing local player avatar");
        check(bNet.networkIdFor(aNet.localEntity()) == aNet.networkIdFor(aNet.localEntity()),
              "Client local entity is not replicated");
        check(aNet.hasAuthority(aNet.localEntity()) && !aNet.hasAuthority(hostNet.localEntity()) &&
                  !bNet.hasAuthority(hostNet.localEntity()) && hostNet.hasAuthority(hostNet.localEntity()),
              "Ownership/authority queries are incorrect");
        auto serverAvatar = [&](vaelith::NetworkId owner) {
            for (const auto& [id, entity] : hostScene.entities)
                if (entity.network && entity.network->replicated && entity.network->owner == owner)
                    return entity.transform.position;
            return glm::vec3(0);
        };
        const auto aStart = serverAvatar(aStats.localId);
        const auto bStart = serverAvatar(bStats.localId);
        const auto hostStart = serverAvatar(1);
        for (int i = 0; i < 90; ++i)
            pump(1, right, right, left);
        const auto aEnd = serverAvatar(aStats.localId);
        const auto bEnd = serverAvatar(bStats.localId);
        check(aEnd.x > aStart.x + .2f && bEnd.x < bStart.x - .2f &&
                  serverAvatar(1).x > hostStart.x + .2f,
              "Server-validated client movement failed");
        // Let interpolation catch up after stopping input.
        pump(90);
        auto clientAvatar = [&](const vaelith::Scene& scene, vaelith::NetworkId owner) {
            for (const auto& [id, entity] : scene.entities)
                if (entity.network && entity.network->replicated && entity.network->owner == owner)
                    return entity.transform.position;
            return glm::vec3(0);
        };
        const auto serverA = serverAvatar(aStats.localId);
        const auto clientA = clientAvatar(aScene, aStats.localId);
        check(glm::length(serverA - clientA) < .05f, "Client did not converge to authoritative transforms");
        const auto otherOnB = clientAvatar(bScene, aStats.localId);
        check(glm::length(serverA - otherOnB) < .05f, "Clients do not observe each other's movement");
        // Authored entity replication and destruction.
        auto& crate = hostScene.create("Crate");
        crate.transform.position = {2, 0, 0};
        crate.mesh.emplace().shape = vaelith::Shape::Sphere;
        const auto crateId = crate.id;
        check(hostNet.replicate(crateId), "Server could not mark entity for replication");
        pump(30);
        auto findName = [](const vaelith::Scene& scene, const std::string& name) {
            for (const auto& [id, entity] : scene.entities)
                if (entity.name == name)
                    return entity.id;
            return vaelith::Id(0);
        };
        check(findName(aScene, "Crate") && findName(bScene, "Crate"), "Spawned entity not replicated");
        hostScene.destroy(crateId);
        pump(30);
        check(!findName(aScene, "Crate") && !findName(bScene, "Crate"), "Destroyed entity not removed on peers");
        // Disconnect one client and ensure its avatar disappears from the remaining peer.
        aNet.disconnect();
        pump(60);
        check(serverAvatar(aStats.localId) == glm::vec3(0) && clientAvatar(bScene, aStats.localId) == glm::vec3(0),
              "Disconnected client avatar not removed");
        check(hostNet.stats().peers == 1 && bScene.entities.size() == 2, "Peer count after disconnect is wrong");
        check(aNet.localEntity() == 0 && aScene.entities.empty(), "Client entities were not cleaned up");
        // Connection timeout reports a failed status and restores an offline role.
        vaelith::Scene failScene;
        auto& authored = failScene.create("Authored");
        vaelith::net::Network failNet;
        failNet.bind(&failScene);
        failNet.connect("127.0.0.1", 1, 30);
        vaelith::Input idle;
        for (int i = 0; i < 360; ++i)
            failNet.update(1.f / 60, idle);
        check(failNet.status() == vaelith::net::Status::Failed && failNet.role() == vaelith::net::Role::Offline &&
                  failScene.find(authored.id),
              "Connection failure was not reported cleanly");
        hostNet.disconnect();
    }
    std::cout << "ENet clients joined, interpolated, replicated lifecycle, disconnected and failed cleanly\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
