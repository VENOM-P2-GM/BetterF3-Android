#pragma once

#include <betterf3/memory/Signatures.hpp>
#include <betterf3/sdk/Memory.hpp>
#include <betterf3/sdk/Types.hpp>
#include <betterf3/sdk/world/BlockSource.hpp>

namespace betterf3::sdk {

class ClientInstance {
public:
    BlockSource* region() {
        using Function = BlockSource* (*)(ClientInstance*);
        const auto address = memory::resolve(memory::SignatureId::ClientInstanceGetRegion);
        const auto function = reinterpret_cast<Function>(address);
        return function ? function(this) : nullptr;
    }
};

} // namespace betterf3::sdk
