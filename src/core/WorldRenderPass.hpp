#pragma once

namespace bettertools::core::worldrender {

enum class Phase { Before, After };
using Callback = void (*)(void* levelRenderer, void* screenContext);

bool subscribe(Phase phase, Callback callback);

// Milliseconds spent inside LevelRenderer::renderLevel since the previous
// call. Returns 0 when the render hook is not installed. Used by the
// BetterF3 frame-time pie chart.
double consumeRenderDurationMs();

}
