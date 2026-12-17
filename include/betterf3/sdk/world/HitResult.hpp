#pragma once

#include <betterf3/sdk/Memory.hpp>
#include <betterf3/sdk/Offsets.hpp>
#include <betterf3/sdk/Types.hpp>

namespace betterf3::sdk {

class HitResult {
public:
    int type() const { return field<int>(this, offsets::HitResult::mType); }
    const Vec3& startPosition() const { return field<Vec3>(this, offsets::HitResult::mStartPos); }
    const Vec3& position() const { return field<Vec3>(this, offsets::HitResult::mPos); }
    const BlockPos& blockPosition() const { return field<BlockPos>(this, offsets::HitResult::mBlockPos); }
    int facing() const { return field<int>(this, offsets::HitResult::mFacing); }
};

}
