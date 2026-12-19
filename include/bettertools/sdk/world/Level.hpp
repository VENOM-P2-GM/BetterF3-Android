#pragma once

#include <bettertools/sdk/Memory.hpp>
#include <bettertools/sdk/Offsets.hpp>
#include <bettertools/sdk/SafeRead.hpp>
#include <bettertools/sdk/world/HitResult.hpp>

namespace bettertools::sdk {

class Level {
public:
    void* actorManager() const {
        void* value{};
        return safeReadField(this, offsets::Level::mActorManager, value) ? value : nullptr;
    }

    HitResult* storedHitResult() {
        void* wrapper{};
        if (!safeReadField(this, offsets::Level::mHitResultWrapper, wrapper) || !wrapper) return nullptr;
        std::uintptr_t address{};
        if (!checkedAddress(wrapper, offsets::HitResultWrapper::mHitResult, address)) return nullptr;
        return reinterpret_cast<HitResult*>(address);
    }

    const HitResult* storedHitResult() const {
        const void* wrapper{};
        if (!safeReadField(this, offsets::Level::mHitResultWrapper, wrapper) || !wrapper) return nullptr;
        std::uintptr_t address{};
        if (!checkedAddress(wrapper, offsets::HitResultWrapper::mHitResult, address)) return nullptr;
        return reinterpret_cast<const HitResult*>(address);
    }
};

}
