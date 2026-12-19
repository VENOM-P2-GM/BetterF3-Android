#pragma once

#include <bettertools/events/Event.hpp>

namespace bettertools::sdk { class ClientInstance; }

namespace bettertools::events {

struct ClientInstanceUpdateEvent {
    static constexpr EventType type = EventType::ClientInstanceUpdate;
    sdk::ClientInstance* clientInstance;
    // Wall-clock time spent inside the original ClientInstance::update call,
    // measured around the detour. Used by the frame-time pie chart.
    double durationMs = 0.0;
};

}
