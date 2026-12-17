#pragma once

#include <betterf3/memory/Signatures.hpp>
#include <betterf3/sdk/Memory.hpp>
#include <betterf3/sdk/Offsets.hpp>
#include <betterf3/sdk/SafeRead.hpp>
#include <betterf3/sdk/Types.hpp>

namespace betterf3::sdk {

class LevelChunk;

class BlockSource {
public:
    int dimensionId() {
        using Function = int (*)(BlockSource*);
        const auto address = memory::resolve(memory::SignatureId::BlockSourceGetDimensionId);
        const auto function = reinterpret_cast<Function>(address);
        return function ? function(this) : -1;
    }

    int minHeight() const {
        std::int16_t value{};
        return safeReadField(this, offsets::BlockSource::mMinHeight, value) ? value : 0;
    }

    int maxHeight() const {
        std::int16_t value{};
        return safeReadField(this, offsets::BlockSource::mMaxHeight, value) ? value : 0;
    }

    const class Block* block(const BlockPos& position) const {
        using Function = const class Block* (*)(const BlockSource*, const BlockPos&);
        const auto address = memory::resolve(memory::SignatureId::BlockSourceGetBlock);
        const auto function = reinterpret_cast<Function>(address);
        return function ? function(this, position) : nullptr;
    }
};

} // namespace betterf3::sdk
