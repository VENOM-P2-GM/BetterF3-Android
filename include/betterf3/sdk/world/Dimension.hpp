#pragma once

#include <betterf3/sdk/Memory.hpp>
#include <betterf3/sdk/Offsets.hpp>
#include <betterf3/sdk/SafeRead.hpp>
#include <betterf3/sdk/world/BlockSource.hpp>
#include <betterf3/sdk/world/Weather.hpp>

namespace betterf3::sdk {

class Dimension {
public:
    BlockSource* blockSource() {
        BlockSource* value{};
        return safeReadField(this, offsets::Dimension::mBlockSource, value) ? value : nullptr;
    }

    Weather* weather() {
        Weather* value{};
        return safeReadField(this, offsets::Dimension::mWeather, value) ? value : nullptr;
    }
};

}
