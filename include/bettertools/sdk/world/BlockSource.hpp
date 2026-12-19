#pragma once

#include <bettertools/sdk/Functions.hpp>
#include <bettertools/sdk/Memory.hpp>
#include <bettertools/sdk/Offsets.hpp>
#include <bettertools/sdk/SafeRead.hpp>
#include <bettertools/sdk/Types.hpp>

namespace bettertools::sdk {

class LevelChunk;

class BlockSource {
public:
    int dimensionId() {
        const auto target = function<int (*)(BlockSource*)>(memory::SignatureId::BlockSourceGetDimensionId);
        return target ? target(this) : -1;
    }

    int minHeight() const {
        std::int16_t value{};
        return safeReadField(this, offsets::BlockSource::mMinHeight, value) ? value : 0;
    }

    int maxHeight() const {
        std::int16_t value{};
        return safeReadField(this, offsets::BlockSource::mMaxHeight, value) ? value : 0;
    }

    LevelChunk* chunk(const ChunkPos& position) {
        const auto target = function<LevelChunk* (*)(BlockSource*, const ChunkPos&)>(memory::SignatureId::BlockSourceGetChunk);
        return target ? target(this, position) : nullptr;
    }
};

}
