#pragma once

#include <string>

namespace bettertools::core::gamehooks {

bool install();
void uninstall();
void* clientInstance();
std::string gameVersion();
// Enables measuring ClientInstance::update wall time for the pie chart.
// Disabled by default so a pie-off build keeps the pre-pie hook body.
void setUpdateTimingEnabled(bool enabled);

}
