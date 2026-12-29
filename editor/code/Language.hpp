#pragma once
#include "engine/core/Core.hpp"
#include <memory>
#include <nlohmann/json.hpp>

namespace vaelith::editor::code {
using Json = nlohmann::json;
std::string uri(const fs::path& file);
fs::path path(std::string_view uri);
class Language {
  public:
    explicit Language(const fs::path& assets);
    ~Language();
    void notify(std::string_view method, Json params);
    int request(std::string_view method, Json params);
    std::vector<Json> receive();
    std::string status() const;

  private:
    struct Worker;
    std::unique_ptr<Worker> worker;
    int serial = 0;
};
} // namespace vaelith::editor::code
