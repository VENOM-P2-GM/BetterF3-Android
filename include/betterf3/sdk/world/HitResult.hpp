#pragma once

#include <betterf3/sdk/Memory.hpp>
#include <betterf3/sdk/Offsets.hpp>
#include <betterf3/sdk/SafeRead.hpp>
#include <betterf3/sdk/Types.hpp>

namespace betterf3::sdk {

class HitResult {
public:
    int type() const { return read(offsets::HitResult::mType, 0); }

    Vec3 startPosition() const {
        Vec3 value{};
        return safeReadField(this, offsets::HitResult::mStartPos, value) ? value : Vec3{};
    }

    Vec3 position() const {
        Vec3 value{};
        return safeReadField(this, offsets::HitResult::mPos, value) ? value : Vec3{};
    }

    BlockPos blockPosition() const {
        BlockPos value{};
        return safeReadField(this, offsets::HitResult::mBlockPos, value) ? value : BlockPos{};
    }

    int facing() const { return read(offsets::HitResult::mFacing, -1); }

private:
    int read(std::size_t offset, int fallback) const {
        int value{};
        return safeReadField(this, offset, value) ? value : fallback;
    }
};

}
