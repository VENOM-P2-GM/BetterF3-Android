#pragma once

#include <filesystem>
#include <mutex>
#include <nlohmann/json.hpp>

namespace betterf3::config {

class ConfigStore {
public:
    void setPath(std::filesystem::path path);
    std::filesystem::path path() const;
    nlohmann::json load(const nlohmann::json& fallback = {}) const;
    bool save(const nlohmann::json& value) const;

private:
    mutable std::mutex m_mutex;
    std::filesystem::path m_path;
};

} // namespace betterf3::config
