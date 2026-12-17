#pragma once

#include "GameHooks.hpp"
#include "memory/Hooks.hpp"
#include "config/ConfigStore.hpp"
#include "modules/hud/betterf3.hpp"

#include <pl/Mod.hpp>
#include <filesystem>
#include <mutex>
#include <string>

namespace betterf3::core {

class Runtime {
public:
    static Runtime& get();

    bool load(pl::mod::ModContext& context);
    bool enable(pl::mod::ModContext& context);
    bool disable(pl::mod::ModContext& context);
    bool unload(pl::mod::ModContext& context);
    void minecraftLoaded();

    BetterF3Hud& hud() noexcept { return m_hud; }
    const std::string& modId() const noexcept { return m_modId; }

private:
    Runtime();
    bool resolveSignatures();
    bool installGameHooks();
    bool launcherContext() const;
    void registerWithLauncher();
    void saveConfig() const;

    BetterF3Hud m_hud;
    config::ConfigStore m_config;
    std::string m_modId;
    std::filesystem::path m_configPath;
    std::mutex m_resolveMutex;
    bool m_registeredWithLauncher = false;
    bool m_lifecycleEnabled = false;
    bool m_resolved = false;
    bool m_installed = false;
};

} // namespace betterf3::core
