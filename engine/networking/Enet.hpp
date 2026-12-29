#pragma once
#include <enet/enet.h>
#include <stdexcept>

namespace vaelith::net {
// One process-wide ENet lifetime, shared by the legacy local demo and runtime replication.
struct EnetLibrary {
    EnetLibrary() {
        if (enet_initialize() != 0)
            throw std::runtime_error("ENet initialization failed");
    }
    ~EnetLibrary() { enet_deinitialize(); }
    EnetLibrary(const EnetLibrary&) = delete;
    EnetLibrary& operator=(const EnetLibrary&) = delete;
};
inline void ensureEnet() {
    static EnetLibrary library;
}
} // namespace vaelith::net
