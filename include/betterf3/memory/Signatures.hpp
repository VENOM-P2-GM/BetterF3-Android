#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace betterf3::memory {

enum class SignatureId : std::uint8_t {
    VersionString,
    NormalTick,
    Time,
    ClientInstanceUpdate,
    ClientInstanceGetRegion,
    BlockSourceGetDimensionId,
    BlockSourceGetBlock,
    BlockSourceGetBrightness,
    BlockSourceIsSolidBlockingBlock,
    HitResultGetEntity,
    ActorFetchNearbyActorsSorted,
    MinecraftUIRenderContextDrawText,
    MinecraftUIRenderContextFinish,
    Count,
};

inline constexpr std::size_t SignatureCount = static_cast<std::size_t>(SignatureId::Count);

struct SignatureDefinition {
    SignatureId id;
    std::string_view pattern;
    std::ptrdiff_t adjustment = 0;
};

bool resolveAll(std::string_view libraryName = "libminecraftpe.so");
std::uintptr_t resolve(SignatureId id);
void clear();

} // namespace betterf3::memory
