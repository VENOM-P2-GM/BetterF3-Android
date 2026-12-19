#pragma once

#include <bettertools/sdk/Memory.hpp>
#include <bettertools/sdk/Offsets.hpp>
#include <bettertools/sdk/SafeRead.hpp>
#include <bettertools/sdk/Types.hpp>

namespace bettertools::sdk {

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
