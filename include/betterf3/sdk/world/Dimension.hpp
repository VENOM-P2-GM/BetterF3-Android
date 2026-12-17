#pragma once

#include <betterf3/sdk/Memory.hpp>
#include <betterf3/sdk/Offsets.hpp>
#include <betterf3/sdk/world/BlockSource.hpp>
#include <betterf3/sdk/world/Weather.hpp>

namespace betterf3::sdk {

class Dimension {
public:
    BlockSource* blockSource() { return field<BlockSource*>(this, offsets::Dimension::mBlockSource); }
    Weather* weather() { return field<Weather*>(this, offsets::Dimension::mWeather); }
};

}
