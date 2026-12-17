#include "Runtime.hpp"
#include "memory/Hooks.hpp"

#include <betterf3/Version.hpp>
#include <betterf3/memory/Signatures.hpp>
#include <pl/Input.hpp>
#include <pl/ModMenu.hpp>

#include <atomic>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <string_view>
#include <unistd.h>

namespace betterf3::core {
namespace {

constexpr char ModuleId[] = "betterf3.BetterF3";

std::atomic<Runtime*> activeRuntime{nullptr};
thread_local bool resolvingFromDlopen = false;
using DlopenFn = void* (*)(const char*, int);
DlopenFn dlopenOriginal = nullptr;
betterf3::hooks::Handle dlopenHook = nullptr;

void onPlayerTick(void* player) {
    if (auto* runtime = activeRuntime.load(std::memory_order_acquire)) {
        runtime->hud().onPlayerTick(player);
    }
}

void onFrame() {
    if (auto* runtime = activeRuntime.load(std::memory_order_acquire)) {
        runtime->hud().onFrame();
    }
}

void* dlopenDetour(const char* filename, int flags) {
    void* handle = dlopenOriginal ? dlopenOriginal(filename, flags) : nullptr;
    if (handle && filename && !(flags & RTLD_NOLOAD) && !resolvingFromDlopen &&
        std::string_view(filename).find("libminecraftpe.so") != std::string_view::npos) {
        if (auto* runtime = activeRuntime.load(std::memory_order_acquire)) {
            runtime->minecraftLoaded();
        }
    }
    return handle;
}

} // namespace

Runtime& Runtime::get() {
    static Runtime runtime;
    return runtime;
}

Runtime::Runtime()
    : m_hud(ModuleId, {}) {}

bool Runtime::launcherContext() const {
    const int fd = open("/proc/self/cmdline", O_RDONLY);
    if (fd < 0) return false;
    char command[256]{};
    const auto size = read(fd, command, sizeof(command) - 1);
    close(fd);
    if (size <= 0) return false;
    return std::strcmp(command, "org.levimc.launcher") == 0 ||
           std::strcmp(command, "org.levimc.launcher:minecraft") == 0 ||
           std::strcmp(command, "com.mojang.minecraftpe") == 0;
}

bool Runtime::resolveSignatures() {
    std::lock_guard lock(m_resolveMutex);
    if (m_resolved) return true;
    resolvingFromDlopen = true;
    const bool found = betterf3::memory::resolveAll("libminecraftpe.so");
    resolvingFromDlopen = false;
    m_resolved = found;
    if (found) m_hud.initialize();
    return found;
}

bool Runtime::installGameHooks() {
    if (m_installed) return true;
    if (!m_resolved && !resolveSignatures()) return false;

    betterf3::hooks::setPlayerTickCallback(&onPlayerTick);
    betterf3::hooks::setFrameCallback(&onFrame);
    if (!betterf3::hooks::install()) return false;
    m_installed = true;
    return true;
}

void Runtime::saveConfig() const {
    nlohmann::json json;
    m_hud.saveConfig(json);
    (void)m_config.save(json);
}

void Runtime::registerWithLauncher() {
    if (m_registeredWithLauncher) return;

    pl::modmenu::ModuleBuilder builder(ModuleId, std::string(betterf3::Name));
    builder.description(std::string(betterf3::Description))
        .modId(m_modId)
        .defaultEnabled(m_hud.isEnabled())
        .onToggle([this](std::string_view, bool enabled) {
            m_hud.setEnabled(enabled);
            saveConfig();
        })
        .onConfigChanged([this](std::string_view, std::string_view key, std::string_view value) {
            m_hud.updateConfigValue(key, value);
        })
        .onKeybind([this](std::string_view, std::string_view key, bool isDown) {
            if (isDown && key == "keybind") m_hud.toggleOverlay();
        });

    if (!builder.registerModule()) return;
    m_hud.registerMenu();
    m_registeredWithLauncher = true;

    pl::input::registerKeyCallback([](const pl::input::KeyEvent& event) {
        auto* runtime = activeRuntime.load(std::memory_order_acquire);
        return runtime && runtime->hud().onKeyEvent(event.keyCode, event.isKeyDown);
    });
}

void Runtime::minecraftLoaded() {
    if (!m_lifecycleEnabled || !launcherContext()) return;
    if (resolveSignatures()) (void)installGameHooks();
}

bool Runtime::load(pl::mod::ModContext& context) {
    m_modId = context.id();
    m_hud.setModId(m_modId);
    m_configPath = context.configDir() / "config.json";
    m_config.setPath(m_configPath);
    m_hud.setPersistCallback([this] { saveConfig(); });
    m_hud.loadConfig(m_config.load());
    saveConfig();
    registerWithLauncher();

    if (!launcherContext()) return true;
    void* minecraft = dlopen("libminecraftpe.so", RTLD_NOW | RTLD_NOLOAD);
    if (minecraft) {
        resolveSignatures();
        dlclose(minecraft);
        return true;
    }

    auto libdl = betterf3::hooks::openLibrary("libdl.so");
    if (!libdl) return true;
    const auto symbol = reinterpret_cast<void*>(betterf3::hooks::symbol(libdl, "dlopen"));
    if (symbol) {
        dlopenHook = betterf3::hooks::install(symbol, reinterpret_cast<void*>(dlopenDetour),
                                               reinterpret_cast<void**>(&dlopenOriginal));
    }
    betterf3::hooks::closeLibrary(libdl);
    return true;
}

bool Runtime::enable(pl::mod::ModContext&) {
    m_lifecycleEnabled = true;
    activeRuntime.store(this, std::memory_order_release);
    m_hud.setRuntimeActive(true);
    if (!launcherContext()) return true;

    void* minecraft = dlopen("libminecraftpe.so", RTLD_NOW | RTLD_NOLOAD);
    if (!minecraft) return true;
    resolveSignatures();
    dlclose(minecraft);
    (void)installGameHooks();
    return true;
}

bool Runtime::disable(pl::mod::ModContext&) {
    m_lifecycleEnabled = false;
    m_hud.setRuntimeActive(false);
    saveConfig();
    return true;
}

bool Runtime::unload(pl::mod::ModContext&) {
    m_lifecycleEnabled = false;
    m_hud.setRuntimeActive(false);
    activeRuntime.store(nullptr, std::memory_order_release);
    if (m_installed) {
        betterf3::hooks::uninstall();
        m_installed = false;
    }
    m_resolved = false;
    if (dlopenHook) {
        betterf3::hooks::remove(dlopenHook);
        dlopenHook = nullptr;
        dlopenOriginal = nullptr;
    }
    if (m_registeredWithLauncher) {
        pl::modmenu::unregisterModule(ModuleId);
        m_registeredWithLauncher = false;
    }
    saveConfig();
    return true;
}

} // namespace betterf3::core
