#pragma once

#include <bettertools/sdk/Memory.hpp>
#include <bettertools/sdk/Offsets.hpp>
#include <bettertools/sdk/SafeRead.hpp>
#include <bettertools/sdk/world/BlockSource.hpp>
#include <bettertools/sdk/world/Weather.hpp>

namespace bettertools::sdk {

class Dimension {
public:
    BlockSource* blockSource() const {
        BlockSource* value{};
        return safeReadField(this, offsets::Dimension::mBlockSource, value) ? value : nullptr;
    }

    Weather* weather() const {
        Weather* value{};
        return safeReadField(this, offsets::Dimension::mWeather, value) ? value : nullptr;
    }
};

}
