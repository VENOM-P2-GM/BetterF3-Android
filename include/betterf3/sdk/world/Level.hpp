#pragma once

#include <betterf3/sdk/Memory.hpp>
#include <betterf3/sdk/Offsets.hpp>
#include <betterf3/sdk/SafeRead.hpp>
#include <betterf3/sdk/world/HitResult.hpp>

namespace betterf3::sdk {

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
