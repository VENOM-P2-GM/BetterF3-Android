#pragma once

#include <bettertools/sdk/Memory.hpp>
#include <bettertools/sdk/Offsets.hpp>
#include <bettertools/sdk/SafeRead.hpp>
#include <bettertools/sdk/Types.hpp>
#include <bettertools/sdk/world/Dimension.hpp>
#include <bettertools/sdk/world/Level.hpp>
#include <cstdint>
#include <string>

namespace bettertools::sdk {

class Actor {
public:
    void* entityContext() {
        return reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(this) + offsets::Actor::mEntityContext);
    }

    void* stateVectorComponent() const {
        void* value{};
        return safeReadField(this, offsets::Actor::mStateVectorComponent, value) ? value : nullptr;
    }

    void* rotationComponent() const {
        void* value{};
        return safeReadField(this, offsets::Actor::mActorRotationComponent, value) ? value : nullptr;
    }

    Level* level() const {
        Level* value{};
        return safeReadField(this, offsets::Actor::mLevel, value) ? value : nullptr;
    }

    Dimension* dimension() const {
        Dimension* value{};
        return safeReadField(this, offsets::Actor::mDimension, value) ? value : nullptr;
    }

    int hurtTime() const {
        int value{};
        return safeReadField(this, offsets::Actor::mHurtTime, value) ? value : 0;
    }

    std::uint32_t categories() const {
        std::uint32_t value{};
        return safeReadField(this, offsets::Actor::mCategories, value) ? value : 0;
    }

    Vec3 position() const {
        const auto* component = stateVectorComponent();
        Vec3 value{};
        return component && safeReadValue(component, value) ? value : Vec3{};
    }

    Vec2 rotation() const {
        const auto* component = rotationComponent();
        Vec2 value{};
        return component && safeReadValue(component, value) ? value : Vec2{};
    }

    AABB bounds() const {
        void* component{};
        if (!safeReadField(this,
                offsets::Actor::mStateVectorComponent + offsets::BuiltInActorComponents::mAABBShapeComponent,
                component) || !component) {
            return {};
        }
        AABB value{};
        return safeReadField(component, offsets::AABBShapeComponent::mAABB, value) ? value : AABB{};
    }

    bool hasCategory(std::uint32_t category) const { return (categories() & category) != 0; }
};

class Player : public Actor {
public:
    std::string& name() { return field<std::string>(this, offsets::Player::mName); }
    const std::string& name() const { return field<std::string>(this, offsets::Player::mName); }
    void* skin() const {
        void* value{};
        return safeReadField(this, offsets::Player::mSkin, value) ? value : nullptr;
    }
};

}
