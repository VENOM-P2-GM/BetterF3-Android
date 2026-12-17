#include "ConfigStore.hpp"

#include <fstream>
#include <utility>

namespace betterf3::config {

void ConfigStore::setPath(std::filesystem::path path) {
    std::lock_guard lock(m_mutex);
    m_path = std::move(path);
}

std::filesystem::path ConfigStore::path() const {
    std::lock_guard lock(m_mutex);
    return m_path;
}

nlohmann::json ConfigStore::load(const nlohmann::json& fallback) const {
    const auto configPath = path();
    if (configPath.empty() || !std::filesystem::is_regular_file(configPath)) return fallback;
    try {
        std::ifstream input(configPath, std::ios::binary);
        if (!input) return fallback;
        nlohmann::json value;
        input >> value;
        return value.is_object() ? value : fallback;
    } catch (...) {
        return fallback;
    }
}

bool ConfigStore::save(const nlohmann::json& value) const {
    const auto configPath = path();
    if (configPath.empty()) return false;

    std::error_code error;
    std::filesystem::create_directories(configPath.parent_path(), error);
    if (error) return false;

    const auto temporaryPath = configPath.string() + ".tmp";
    try {
        {
            std::ofstream output(temporaryPath, std::ios::binary | std::ios::trunc);
            if (!output) return false;
            output << value.dump(4) << '\n';
            output.flush();
            if (!output) return false;
        }
        std::filesystem::rename(temporaryPath, configPath, error);
        if (!error) return true;
        std::filesystem::remove(configPath, error);
        error.clear();
        std::filesystem::rename(temporaryPath, configPath, error);
        if (error) std::filesystem::remove(temporaryPath, error);
        return !error;
    } catch (...) {
        std::filesystem::remove(temporaryPath, error);
        return false;
    }
}

} // namespace betterf3::config
