#pragma once

#include <string>

namespace betterf3::hooks {

using PlayerTickCallback = void (*)(void* actor);
using FrameCallback = void (*)();

bool install();
void uninstall();
void setPlayerTickCallback(PlayerTickCallback callback);
void setFrameCallback(FrameCallback callback);
void* clientInstance();
std::string gameVersion();

} // namespace betterf3::hooks
