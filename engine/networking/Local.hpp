#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include <map>
#include <memory>

namespace vaelith::net {
using NetworkId = std::uint32_t;
using Positions = std::map<NetworkId, glm::vec3>;

// Both endpoints are nonblocking. Pump each once per frame on the owning thread.
// This transport deliberately binds only to IPv4 loopback.
class Server {
  public:
    explicit Server(std::uint16_t port = 0); // zero requests an available local port
    ~Server();
    std::uint16_t port() const;
    void update(float seconds);
    const Positions& positions() const;
    unsigned rejectedPackets() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

class Client {
  public:
    explicit Client(std::uint16_t port);
    ~Client();
    void update(float seconds, glm::vec2 movement);
    void disconnect();
    NetworkId id() const;
    const Positions& positions() const; // interpolated for display
    const Positions& snapshot() const;  // last authoritative state
  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace vaelith::net
