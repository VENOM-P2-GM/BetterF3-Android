#include "GameHooks.hpp"
#include "memory/Hooks.hpp"

#include <betterf3/Version.hpp>
#include <betterf3/memory/Signatures.hpp>
#include <betterf3/sdk/Types.hpp>
#include <EGL/egl.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>

namespace betterf3::hooks {
namespace {

using VersionStringFn = std::string (*)(void*);
using NormalTickFn = void (*)(void*);
using ClientInstanceUpdateFn = void* (*)(void*, bool);
using EglSwapBuffersFn = EGLBoolean (*)(EGLDisplay, EGLSurface);

VersionStringFn versionOriginal = nullptr;
NormalTickFn tickOriginal = nullptr;
ClientInstanceUpdateFn clientUpdateOriginal = nullptr;
EglSwapBuffersFn swapBuffersOriginal = nullptr;

std::atomic<PlayerTickCallback> playerTickCallback{nullptr};
std::atomic<FrameCallback> frameCallback{nullptr};
std::atomic<void*> currentClientInstance{nullptr};
std::array<Handle, 4> handles{};
std::size_t handleCount = 0;
std::mutex installMutex;
std::mutex gameVersionMutex;
bool installed = false;
std::string gameVersionString;

bool hookSignature(memory::SignatureId id, void* detour, void** original) {
    const auto address = memory::resolve(id);
    if (!address) return false;
    const auto handle = hooks::install(reinterpret_cast<void*>(address), detour, original);
    if (!handle) return false;
    if (handleCount < handles.size()) handles[handleCount++] = handle;
    return true;
}

std::string versionDetour(void* self) {
    const std::string version = versionOriginal ? versionOriginal(self) : std::string{};
    if (!version.empty()) {
        std::lock_guard lock(gameVersionMutex);
        if (gameVersionString.empty()) gameVersionString = version;
    }
    return version;
}

void tickDetour(void* actor) {
    if (tickOriginal) tickOriginal(actor);
    const auto callback = playerTickCallback.load(std::memory_order_acquire);
    if (callback) callback(actor);
}

void* clientUpdateDetour(void* client, bool value) {
    if (client) currentClientInstance.store(client, std::memory_order_release);
    void* result = clientUpdateOriginal ? clientUpdateOriginal(client, value) : nullptr;
    return result;
}

EGLBoolean swapBuffersDetour(EGLDisplay display, EGLSurface surface) {
    if (eglGetCurrentContext() != EGL_NO_CONTEXT) {
        const auto callback = frameCallback.load(std::memory_order_acquire);
        if (callback) callback();
    }
    return swapBuffersOriginal ? swapBuffersOriginal(display, surface) : EGL_FALSE;
}

bool hookEgl() {
    auto egl = openLibrary("libEGL.so");
    if (!egl) return false;
    const auto address = symbol(egl, "eglSwapBuffers");
    if (!address) {
        closeLibrary(egl);
        return false;
    }
    const auto handle = hooks::install(reinterpret_cast<void*>(address),
        reinterpret_cast<void*>(swapBuffersDetour), reinterpret_cast<void**>(&swapBuffersOriginal));
    closeLibrary(egl);
    if (!handle || handleCount >= handles.size()) {
        if (handle) hooks::remove(handle);
        return false;
    }
    handles[handleCount++] = handle;
    return true;
}

} // namespace

void setPlayerTickCallback(PlayerTickCallback callback) {
    playerTickCallback.store(callback, std::memory_order_release);
}

void setFrameCallback(FrameCallback callback) {
    frameCallback.store(callback, std::memory_order_release);
}

bool install() {
    std::lock_guard lock(installMutex);
    if (installed) return true;
    if (handleCount != 0) {
        for (std::size_t index = 0; index < handleCount; ++index) {
            hooks::remove(handles[index]);
            handles[index] = nullptr;
        }
        handleCount = 0;
        versionOriginal = nullptr;
        tickOriginal = nullptr;
        clientUpdateOriginal = nullptr;
        swapBuffersOriginal = nullptr;
    }

    hookSignature(memory::SignatureId::VersionString,
                  reinterpret_cast<void*>(versionDetour),
                  reinterpret_cast<void**>(&versionOriginal));
    const bool ticked = hookSignature(memory::SignatureId::NormalTick,
                                      reinterpret_cast<void*>(tickDetour),
                                      reinterpret_cast<void**>(&tickOriginal));
    hookSignature(memory::SignatureId::ClientInstanceUpdate,
                  reinterpret_cast<void*>(clientUpdateDetour),
                  reinterpret_cast<void**>(&clientUpdateOriginal));
    const bool rendered = hookEgl();
    installed = ticked && rendered;
    return installed;
}

void uninstall() {
    std::lock_guard lock(installMutex);
    for (std::size_t index = 0; index < handleCount; ++index) {
        hooks::remove(handles[index]);
        handles[index] = nullptr;
    }
    handleCount = 0;
    installed = false;
    versionOriginal = nullptr;
    tickOriginal = nullptr;
    clientUpdateOriginal = nullptr;
    swapBuffersOriginal = nullptr;
    playerTickCallback.store(nullptr, std::memory_order_release);
    frameCallback.store(nullptr, std::memory_order_release);
    currentClientInstance.store(nullptr, std::memory_order_release);
    {
        std::lock_guard versionLock(gameVersionMutex);
        gameVersionString.clear();
    }
    memory::clear();
}

void* clientInstance() {
    return currentClientInstance.load(std::memory_order_acquire);
}

std::string gameVersion() {
    std::lock_guard lock(gameVersionMutex);
    return gameVersionString;
}

} // namespace betterf3::hooks
