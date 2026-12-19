#include "Runtime.hpp"
#include "GameHooks.hpp"
#include "config/ConfigManager.hpp"
#include "launcher/ModuleMenu.hpp"
#include "launcher/ExternalButtonRefresh.hpp"
#include "modules/ModuleRegistry.hpp"
#include "core/memory/Hooks.hpp"
#include "core/ModLog.hpp"
#include <bettertools/events/EventBus.hpp>
#include <bettertools/Version.hpp>
#include <bettertools/memory/Signatures.hpp>
#include <pl/Input.hpp>
#include <atomic>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <mutex>
#include <unistd.h>

namespace bettertools::core {
namespace {
std::atomic_bool enabled = false;
std::atomic_bool resolved = false;
std::atomic_bool installed = false;
std::mutex resolveMutex;
std::mutex installMutex;
thread_local bool resolvingFromDlopen = false;
void* (*dlopenOriginal)(const char*, int) = nullptr;
bettertools::hooks::Handle dlopenHook = nullptr;
bool eventsWired = false;
int containerDepth = 0;
int chatDepth = 0;

class ResolveGuard {
public:
    ResolveGuard() : mPrevious(resolvingFromDlopen) { resolvingFromDlopen = true; }
    ~ResolveGuard() { resolvingFromDlopen = mPrevious; }
private:
    bool mPrevious;
};

void* dlopenDetour(const char* filename, int flags) {
    void* handle = dlopenOriginal ? dlopenOriginal(filename, flags) : nullptr;
    if (handle && filename && !(flags & RTLD_NOLOAD) && !resolvingFromDlopen
        && std::strstr(filename, "libminecraftpe.so")) {
        Runtime::get().minecraftLoaded();
    }
    return handle;
}
}

Runtime& Runtime::get() {
    static Runtime runtime;
    return runtime;
}

const std::filesystem::path& Runtime::resourceDirectory() const noexcept {
    return mResourceDirectory;
}

const std::string& Runtime::modId() const noexcept {
    return mModId;
}

bool Runtime::launcherContext() const {
    int fd = open("/proc/self/cmdline", O_RDONLY);
    if (fd < 0) return false;
    char command[256]{};
    const auto size = read(fd, command, sizeof(command) - 1);
    close(fd);
    if (size <= 0) return false;
    return std::strcmp(command, "org.levimc.launcher") == 0
        || std::strcmp(command, "org.levimc.launcher:minecraft") == 0
        || std::strcmp(command, "com.mojang.minecraftpe") == 0;
}

bool Runtime::resolveSignatures() {
    std::lock_guard lock(resolveMutex);
    if (resolved.load(std::memory_order_acquire)) return true;
    ResolveGuard guard;
    const bool ok = bettertools::memory::resolveAll("libminecraftpe.so");
    std::size_t resolvedCount = 0;
    for (std::size_t id = 0; id < bettertools::memory::SignatureCount; ++id) {
        if (bettertools::memory::resolve(static_cast<bettertools::memory::SignatureId>(id))) ++resolvedCount;
    }
    bettertools::log::write("resolveSignatures: %zu/%zu signatures resolved (ok=%d)",
                            resolvedCount, bettertools::memory::SignatureCount, ok ? 1 : 0);
    resolved.store(ok, std::memory_order_release);
    return ok;
}

void Runtime::wireEvents() {
    if (eventsWired) return;
    eventsWired = true;
    using namespace bettertools::events;
    bus().subscribe<FrameEvent>([](auto&) {
        ModuleRegistry::get().onFrame();
    });
    bus().subscribe<MouseInputEvent>([](auto& event) {
        if (ModuleRegistry::get().onMouseEvent(event.button, event.down)) event.cancel();
    });
    bus().subscribe<ScreenStateEvent>([](auto& event) {
        int& depth = event.screen == ScreenKind::Container ? containerDepth : chatDepth;
        if (event.phase == ScreenPhase::Opened) ++depth;
        else if (depth > 0) --depth;
        ModuleRegistry::get().setKeybindBlocked(containerDepth > 0 || chatDepth > 0);
    });
    pl::input::registerMouseCallback([](const pl::input::MouseEvent& input) {
        MouseInputEvent event{input.button, input.isDown};
        bus().publish(event);
        return event.cancelled();
    });
    pl::input::registerKeyCallback([](const pl::input::KeyEvent& input) {
        return ModuleRegistry::get().onKeyEvent(input.keyCode, input.isKeyDown);
    });
}

bool Runtime::install() {
    std::lock_guard lock(installMutex);
    if (installed.load(std::memory_order_acquire)) return true;
    if (!resolved.load(std::memory_order_acquire) && !resolveSignatures()) {
        bettertools::log::write("install: signature resolution failed");
        return false;
    }
    if (!gamehooks::install()) {
        bettertools::log::write("install: gamehooks::install failed");
        return false;
    }
    bettertools::log::write("install: gamehooks installed");
    registerAllModules();
    // Load the saved settings before modules initialise their hooks so a
    // persisted Safe Mode takes effect for the very first hook subscription.
    bettertools::config::ConfigManager::get().load();
    wireEvents();
    ModuleRegistry::get().initialize();
    registerModulesWithLauncher();
    installed.store(true, std::memory_order_release);
    bettertools::log::write("install: complete");
    return true;
}

void Runtime::minecraftLoaded() {
    bettertools::log::write("minecraftLoaded: resolving signatures");
    if (!resolveSignatures()) {
        bettertools::log::write("minecraftLoaded: resolveSignatures returned false");
        return;
    }
    if (enabled.load(std::memory_order_acquire)) install();
}

bool Runtime::load(pl::mod::ModContext& context) {
    mModId = context.id();
    launcher::setJavaVm(context.javaVm());
    mResourceDirectory = context.resourceDir();
    const auto configDir = context.configDir();
    bettertools::config::ConfigManager::get().setConfigPath((configDir / "config.json").string());
    std::error_code logError;
    std::filesystem::create_directories(configDir, logError);
    bettertools::log::setLogFile((configDir / "betterf3.log").string());
    bettertools::log::write("load: version=%s modId=%s configDir=%s launcher=%d",
                            std::string(bettertools::Version).c_str(), mModId.c_str(),
                            configDir.string().c_str(), launcherContext() ? 1 : 0);
    if (!launcherContext()) return true;
    void* minecraft = dlopen("libminecraftpe.so", RTLD_NOW | RTLD_NOLOAD);
    if (minecraft) {
        resolveSignatures();
        dlclose(minecraft);
        return true;
    }
    bettertools::hooks::LibraryHandle libdl = bettertools::hooks::openLibrary("libdl.so");
    if (!libdl) return true;
    void* symbol = reinterpret_cast<void*>(bettertools::hooks::symbol(libdl, "dlopen"));
    if (symbol) dlopenHook = bettertools::hooks::install(symbol, reinterpret_cast<void*>(dlopenDetour), reinterpret_cast<void**>(&dlopenOriginal));
    bettertools::hooks::closeLibrary(libdl);
    return true;
}

bool Runtime::enable(pl::mod::ModContext&) {
    enabled.store(true, std::memory_order_release);
    if (!launcherContext()) return true;
    if (!resolved.load(std::memory_order_acquire)) {
        void* minecraft = dlopen("libminecraftpe.so", RTLD_NOW | RTLD_NOLOAD);
        if (!minecraft) return true;
        resolveSignatures();
        dlclose(minecraft);
    }
    install();
    return true;
}

bool Runtime::disable(pl::mod::ModContext&) {
    enabled.store(false, std::memory_order_release);
    bettertools::config::ConfigManager::get().flush();
    return true;
}

bool Runtime::unload(pl::mod::ModContext&) {
    enabled.store(false, std::memory_order_release);
    bettertools::config::ConfigManager::get().flush();
    return true;
}

}
