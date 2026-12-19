#pragma once

#include <bettertools/sdk/Memory.hpp>
#include <bettertools/sdk/Offsets.hpp>
#include <bettertools/sdk/SafeRead.hpp>

namespace bettertools::sdk {

class Weather {
public:
    float oldRainLevel() const { return read(offsets::Weather::mOldRainLevel); }
    float rainLevel() const { return read(offsets::Weather::mRainLevel); }
    float targetRainLevel() const { return read(offsets::Weather::mTargetRainLevel); }
    float oldLightningLevel() const { return read(offsets::Weather::mOldLightningLevel); }
    float lightningLevel() const { return read(offsets::Weather::mLightningLevel); }
    float targetLightningLevel() const { return read(offsets::Weather::mTargetLightningLevel); }

    void setRainLevel(float value) {
        field<float>(this, offsets::Weather::mOldRainLevel) = value;
        field<float>(this, offsets::Weather::mRainLevel) = value;
        field<float>(this, offsets::Weather::mTargetRainLevel) = value;
    }

    void setLightningLevel(float value) {
        field<float>(this, offsets::Weather::mOldLightningLevel) = value;
        field<float>(this, offsets::Weather::mLightningLevel) = value;
        field<float>(this, offsets::Weather::mTargetLightningLevel) = value;
    }

private:
    float read(std::size_t offset) const {
        float value{};
        return safeReadField(this, offset, value) ? value : 0.0f;
    }
};

}
