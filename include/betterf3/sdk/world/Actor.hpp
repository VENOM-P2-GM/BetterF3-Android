#pragma once

#include <betterf3/sdk/Memory.hpp>
#include <betterf3/sdk/Offsets.hpp>
#include <betterf3/sdk/SafeRead.hpp>
#include <betterf3/sdk/Types.hpp>
#include <betterf3/sdk/world/Dimension.hpp>
#include <betterf3/sdk/world/Level.hpp>
#include <cstdint>
#include <string>

namespace betterf3::sdk {

class Actor {
public:
    void* entityContext() {
        std::uintptr_t address{};
        if (!checkedAddress(this, offsets::Actor::mEntityContext, address)) return nullptr;
        return reinterpret_cast<void*>(address);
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
