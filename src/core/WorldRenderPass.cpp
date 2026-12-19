#include "WorldRenderPass.hpp"

#include "memory/Hooks.hpp"
#include "ModLog.hpp"
#include <bettertools/memory/Signatures.hpp>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>

namespace bettertools::core::worldrender {
namespace {

using RenderFn = void (*)(void*, void*, void*);
using Callbacks = std::array<std::atomic<Callback>, 4>;

RenderFn renderOriginal = nullptr;
hooks::Handle renderHook = nullptr;
Callbacks beforeRender{};
Callbacks afterRender{};
std::mutex registrationMutex;
std::atomic<std::uint64_t> renderNanoseconds{0};
std::atomic<bool> timingEnabled{false};

void draw(const Callbacks& callbacks, void* levelRenderer, void* screenContext) {
    for (const auto& entry : callbacks) {
        const auto callback = entry.load(std::memory_order_acquire);
        if (!callback) break;
        callback(levelRenderer, screenContext);
    }
}

void render(void* levelRenderer, void* screenContext, void* view) {
    draw(beforeRender, levelRenderer, screenContext);
    if (!timingEnabled.load(std::memory_order_relaxed)) {
        renderOriginal(levelRenderer, screenContext, view);
        draw(afterRender, levelRenderer, screenContext);
        return;
    }
    const auto renderStart = std::chrono::steady_clock::now();
    renderOriginal(levelRenderer, screenContext, view);
    const auto renderEnd = std::chrono::steady_clock::now();
    if (renderEnd >= renderStart) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
            renderEnd - renderStart).count();
        if (elapsed > 0) renderNanoseconds.fetch_add(
            static_cast<std::uint64_t>(elapsed), std::memory_order_relaxed);
    }
    draw(afterRender, levelRenderer, screenContext);
}

bool install() {
    if (renderHook) return true;
    const auto address = memory::resolve(memory::SignatureId::RenderLevel);
    if (!address) {
        bettertools::log::write("worldrender: RenderLevel signature unresolved");
        return false;
    }
    renderHook = hooks::install(reinterpret_cast<void*>(address), reinterpret_cast<void*>(render),
                                reinterpret_cast<void**>(&renderOriginal));
    bettertools::log::write("worldrender: RenderLevel hook installed=%d", renderHook ? 1 : 0);
    return renderHook != nullptr;
}

}

double consumeRenderDurationMs() {
    const auto nanoseconds = renderNanoseconds.exchange(0, std::memory_order_acq_rel);
    return static_cast<double>(nanoseconds) / 1000000.0;
}

void setTimingEnabled(bool enabled) {
    timingEnabled.store(enabled, std::memory_order_relaxed);
}

bool subscribe(Phase phase, Callback callback) {
    if (!callback) return false;
    const std::lock_guard lock(registrationMutex);
    auto& callbacks = phase == Phase::Before ? beforeRender : afterRender;
    for (auto& entry : callbacks) {
        const auto current = entry.load(std::memory_order_relaxed);
        if (current == callback) return true;
        if (current) continue;
        if (!install()) return false;
        entry.store(callback, std::memory_order_release);
        return true;
    }
    return false;
}

}
