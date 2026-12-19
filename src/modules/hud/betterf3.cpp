#include "betterf3.hpp"
#include "betterf3_data.hpp"
#include "betterf3_telemetry.hpp"

#include "core/GameHooks.hpp"
#include "core/ModLog.hpp"
#include "core/RenderState.hpp"
#include "core/WorldRenderPass.hpp"
#include "config/ConfigManager.hpp"
#include "../misc/overlay_button_style.hpp"
#include <bettertools/Version.hpp>
#include <bettertools/events/EventBus.hpp>
#include <bettertools/events/LocalPlayerTickEvent.hpp>
#include <bettertools/memory/Signatures.hpp>
#include <bettertools/sdk/render/Block.hpp>
#include <bettertools/sdk/SafeRead.hpp>
#include <bettertools/sdk/offsets/Render.hpp>
#include <bettertools/sdk/world/Actor.hpp>
#include <bettertools/sdk/world/BlockSource.hpp>
#include <bettertools/sdk/world/Dimension.hpp>
#include <bettertools/sdk/world/HitResult.hpp>
#include <bettertools/sdk/world/Level.hpp>
#include "sdk/world/NearbyActors.hpp"
#include <bettertools/sdk/world/Weather.hpp>
#include <pl/ModMenu.hpp>
#include <pl/ModMenuConfig.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if defined(__ANDROID__)
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#endif

namespace {

constexpr char HudPositionX[] = "hudPosX";
constexpr char HudPositionY[] = "hudPosY";
constexpr char HudRightPositionX[] = "hudPosRightX";
constexpr char HudRightPositionY[] = "hudPosRightY";
constexpr char HudStyleVersion[] = "m_betterF3StyleVersion";
constexpr char HudElementId[] = "betterf3.panel";
constexpr char HudTargetElementId[] = "betterf3.target";
constexpr char F3ButtonId[] = "betterf3.BetterF3.F3";
constexpr char HudPieElementId[] = "betterf3.pie";
constexpr char HudPiePositionX[] = "hudPiePosX";
constexpr char HudPiePositionY[] = "hudPiePosY";
constexpr float PieLegendGap = 10.0f;
constexpr float PieRingInnerRatio = 0.48f;
constexpr float PieMinSize = 40.0f;
constexpr float PieMaxSize = 220.0f;
constexpr float PieMaxLegendWidth = 260.0f;
constexpr float PieMaxSmoothing = 0.95f;
constexpr int AndroidKeyCodeF3 = 133;
constexpr float SpacerScale = 0.55f;
constexpr float FallbackSurfaceWidth = 1920.0f;

constexpr char F3ButtonSvg[] = R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 54 54">
    <rect x="1" y="1" width="52" height="52" rx="4" fill="#262626" fill-opacity="0.82" stroke="#8A8A8A" stroke-width="2"/>
    <rect x="4" y="4" width="46" height="46" rx="2" fill="none" stroke="#4A4A4A" stroke-width="1.5"/>
</svg>)svg";

constexpr char F3ButtonActiveSvg[] = R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 54 54">
    <rect x="1" y="1" width="52" height="52" rx="4" fill="#1B3B24" fill-opacity="0.88" stroke="#55FF55" stroke-width="2"/>
    <rect x="4" y="4" width="46" height="46" rx="2" fill="none" stroke="#2D7A3E" stroke-width="1.5"/>
</svg>)svg";

enum class ColorRole {
    Label,
    Value,
    Emphasis,
};

struct TextTheme {
    bool classicColors = true;
    bool whiteText = false;
    std::uint32_t accent = 0x55D7FFu;
    std::uint32_t label = 0xAEBECDu;
    std::uint32_t value = 0xF0F4F8u;
};

using DebugLine = betterf3::data::DebugLine;
using SdkPlayer = bettertools::sdk::Player;
using SdkBlockSource = bettertools::sdk::BlockSource;
using SdkBlock = bettertools::sdk::Block;
using SdkBlockPos = bettertools::sdk::BlockPos;
using GetDimensionIdFn = int (*)(SdkBlockSource*);
using GetBlockFn = const SdkBlock* (*)(SdkBlockSource*, const SdkBlockPos&);
using GetBrightnessFn = float (*)(SdkBlockSource*, const SdkBlockPos&);
using IsSolidBlockFn = bool (*)(SdkBlockSource*, const SdkBlockPos&);
using GetWorldTimeFn = std::int32_t (*)(void*);
using HitResultGetEntityFn = void* (*)(const void*);
using TessellatorBeginFn = void (*)(void*, void*, int, int, int);
using TessellatorColorFn = void (*)(void*, float, float, float, float);
using TessellatorVertexFn = void (*)(void*, float, float, float);
using RenderMeshImmediatelyFn = void (*)(void*, void*, void*, char*);
GetDimensionIdFn getDimensionId = nullptr;
GetBlockFn getBlock = nullptr;
GetBrightnessFn getBrightness = nullptr;
IsSolidBlockFn isSolidBlock = nullptr;
GetWorldTimeFn getWorldTime = nullptr;
HitResultGetEntityFn getHitEntity = nullptr;
TessellatorBeginFn tessellatorBegin = nullptr;
TessellatorColorFn tessellatorColor = nullptr;
TessellatorVertexFn tessellatorVertex = nullptr;
RenderMeshImmediatelyFn renderMeshImmediately = nullptr;

bool usablePointer(const void* pointer) {
    constexpr std::uintptr_t AddressMask = 0x00FFFFFFFFFFFFFFULL;
    constexpr std::uintptr_t MinimumAddress = 0x10000ULL;
    constexpr std::uintptr_t MaximumAddress = 0x0001000000000000ULL;
    const auto address = reinterpret_cast<std::uintptr_t>(pointer) & AddressMask;
    return address >= MinimumAddress && address < MaximumAddress;
}

template <class T>
bool safeField(const void* base, std::size_t offset, T& value) {
    std::uintptr_t address{};
    return bettertools::sdk::checkedAddress(base, offset, address) &&
           bettertools::sdk::safeReadValue(reinterpret_cast<const void*>(address), value);
}

void resolveGameFunctions() {
    using bettertools::memory::SignatureId;
    if (!getDimensionId) getDimensionId = reinterpret_cast<GetDimensionIdFn>(
        bettertools::memory::resolve(SignatureId::BlockSourceGetDimensionId));
    if (!getBlock) getBlock = reinterpret_cast<GetBlockFn>(
        bettertools::memory::resolve(SignatureId::BlockSourceGetBlock));
    if (!getBrightness) getBrightness = reinterpret_cast<GetBrightnessFn>(
        bettertools::memory::resolve(SignatureId::BlockSourceGetBrightness));
    if (!isSolidBlock) isSolidBlock = reinterpret_cast<IsSolidBlockFn>(
        bettertools::memory::resolve(SignatureId::BlockSourceIsSolidBlockingBlock));
    if (!getWorldTime) getWorldTime = reinterpret_cast<GetWorldTimeFn>(
        bettertools::memory::resolve(SignatureId::Time));
    if (!getHitEntity) getHitEntity = reinterpret_cast<HitResultGetEntityFn>(
        bettertools::memory::resolve(SignatureId::HitResultGetEntity));
    if (!tessellatorBegin) tessellatorBegin = reinterpret_cast<TessellatorBeginFn>(
        bettertools::memory::resolve(SignatureId::TessellatorBegin));
    if (!tessellatorColor) tessellatorColor = reinterpret_cast<TessellatorColorFn>(
        bettertools::memory::resolve(SignatureId::TessellatorColor));
    if (!tessellatorVertex) tessellatorVertex = reinterpret_cast<TessellatorVertexFn>(
        bettertools::memory::resolve(SignatureId::TessellatorVertex));
    if (!renderMeshImmediately) renderMeshImmediately = reinterpret_cast<RenderMeshImmediatelyFn>(
        bettertools::memory::resolve(SignatureId::MeshHelpersRenderMeshImmediately2));
}

bool finiteVector(const bettertools::sdk::Vec3& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool safePlayerBounds(SdkPlayer* player, bettertools::sdk::AABB& bounds) {
    using namespace bettertools::sdk;
    constexpr std::size_t componentOffset = offsets::Actor::mStateVectorComponent +
                                            offsets::BuiltInActorComponents::mAABBShapeComponent;
    std::uintptr_t componentFieldAddress{};
    if (!checkedAddress(player, componentOffset, componentFieldAddress)) return false;

    void* component{};
    if (!safeReadValue(reinterpret_cast<const void*>(componentFieldAddress), component) ||
        !usablePointer(component)) return false;

    std::uintptr_t boundsAddress{};
    if (!checkedAddress(component, offsets::AABBShapeComponent::mAABB, boundsAddress)) return false;
    return safeReadValue(reinterpret_cast<const void*>(boundsAddress), bounds);
}

bool playerWorldPosition(SdkPlayer* player, bettertools::sdk::Vec3& position) {
    if (!usablePointer(player) || !usablePointer(player->stateVectorComponent())) return false;

    const auto nativePosition = player->position();
    bettertools::sdk::AABB bounds{};
    safePlayerBounds(player, bounds);

    // Bedrock's actor origin may sit above the feet, while the game's Position
    // and Block coordinates are feet-based. Prefer native X/Z, but take Y from
    // the world-space AABB's minimum when valid.
    const auto resolvedPosition = betterf3::data::resolvePlayerWorldPosition(
        {nativePosition.x, nativePosition.y, nativePosition.z},
        {bounds.min.x, bounds.min.y, bounds.min.z},
        {bounds.max.x, bounds.max.y, bounds.max.z});
    if (!resolvedPosition) return false;
    position = {resolvedPosition->x, resolvedPosition->y, resolvedPosition->z};
    return true;
}

std::string compactText(std::string value, std::size_t maxCharacters) {
    if (value.size() > maxCharacters) {
        value.resize(maxCharacters > 3 ? maxCharacters - 3 : maxCharacters);
        if (maxCharacters > 3) value += "...";
    }
    return value;
}

std::string formatMemoryUsage(const betterf3::telemetry::MemorySnapshot& memory) {
    if (memory.totalKb == 0) return "Unavailable";
    const auto usedKb = memory.usedKb();
    const auto percent = static_cast<int>(std::lround(
        100.0 * static_cast<double>(usedKb) / static_cast<double>(memory.totalKb)));
    char text[80];
    std::snprintf(text, sizeof(text), "%d%%  %llu/%llu MB", percent,
                  static_cast<unsigned long long>(usedKb / 1024),
                  static_cast<unsigned long long>(memory.totalKb / 1024));
    return text;
}

std::string formatProcessMemory(std::uint64_t rssKb) {
    if (rssKb == 0) return "Unavailable";
    char text[64];
    std::snprintf(text, sizeof(text), "%llu MB RSS",
                  static_cast<unsigned long long>(rssKb / 1024));
    return text;
}

std::string localClock() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char text[32];
    std::snprintf(text, sizeof(text), "%02d:%02d:%02d",
                  local.tm_hour, local.tm_min, local.tm_sec);
    return text;
}

std::uint32_t parseColor(std::string_view text, std::uint32_t fallback) {
    if (text.starts_with('#')) text.remove_prefix(1);
    if (text.size() != 6 && text.size() != 8) return fallback;
    std::uint32_t value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, 16);
    if (error != std::errc{} || end != text.data() + text.size()) return fallback;
    return text.size() == 6 ? 0xFF000000u | value : value;
}

std::uint32_t withOpacity(std::uint32_t color, float opacity) {
    const auto alpha = static_cast<std::uint32_t>(std::lround(std::clamp(opacity, 0.0f, 1.0f) * 255.0f));
    return (alpha << 24) | (color & 0x00FFFFFFu);
}

std::uint32_t multiplyAlpha(std::uint32_t color, float multiplier) {
    const float factor = std::isfinite(multiplier) ? std::clamp(multiplier, 0.0f, 1.0f) : 0.0f;
    const auto alpha = static_cast<std::uint32_t>(std::lround(
        static_cast<float>((color >> 24) & 0xFFu) * factor));
    return (alpha << 24) | (color & 0x00FFFFFFu);
}

std::uint32_t styledColor(const TextTheme& theme, std::uint32_t reference, ColorRole role) {
    if (theme.whiteText) return betterf3::data::ColorWhite;
    if (theme.classicColors) return reference;
    switch (role) {
        case ColorRole::Label: return theme.label;
        case ColorRole::Emphasis: return theme.accent;
        case ColorRole::Value: return theme.value;
    }
    return theme.value;
}

std::string dimensionLabel(int dimensionId) {
    switch (dimensionId) {
        case -1: return "Unknown";
        case 0: return "minecraft:overworld";
        case 1: return "minecraft:the_nether";
        case 2: return "minecraft:the_end";
        default: return "minecraft:custom_" + std::to_string(dimensionId);
    }
}

std::string formatSpeed(float speed) {
    char text[64];
    std::snprintf(text, sizeof(text), "%.2f blocks/s", static_cast<double>(speed));
    return text;
}

void appendGroupSpacer(std::vector<DebugLine>& lines, bool hasPreviousGroup, bool enabled) {
    if (enabled && hasPreviousGroup && !lines.empty() && !lines.back().empty()) lines.emplace_back();
}

void addKeyValue(std::vector<DebugLine>& lines, std::string_view label, std::string value,
                 std::uint32_t labelColor, std::uint32_t valueColor) {
    DebugLine line;
    line.add(std::string(label) + ": ", labelColor);
    line.add(std::move(value), valueColor);
    lines.push_back(std::move(line));
}

void addTriangle(std::vector<pl::modmenu::DrawCommand>& commands,
                 float x1, float y1, float x2, float y2, float x3, float y3,
                 std::uint32_t color) {
    pl::modmenu::DrawCommand command{};
    command.type = pl::modmenu::DrawCommandType::TriangleFilled;
    command.x = x1;
    command.y = y1;
    command.w = x2;
    command.h = y2;
    command.x3 = x3;
    command.y3 = y3;
    command.color = color;
    commands.push_back(std::move(command));
}

void addRectangle(std::vector<pl::modmenu::DrawCommand>& commands,
                  float x, float y, float width, float height, std::uint32_t color) {
    pl::modmenu::DrawCommand command{};
    command.type = pl::modmenu::DrawCommandType::RectFilled;
    command.x = x;
    command.y = y;
    command.w = width;
    command.h = height;
    command.color = color;
    commands.push_back(std::move(command));
}

void addText(std::vector<pl::modmenu::DrawCommand>& commands,
             float x, float y, float size, float width, float height,
             std::uint32_t color, std::string text) {
    pl::modmenu::DrawCommand command{};
    command.type = pl::modmenu::DrawCommandType::Text;
    command.x = x;
    command.y = y;
    command.w = width + size * 2.0f;
    command.h = height;
    command.size = size;
    command.color = color;
    command.text = std::move(text);
    commands.push_back(std::move(command));
}

void drawColumn(std::vector<pl::modmenu::DrawCommand>& commands,
                const std::vector<DebugLine>& lines,
                float x, float y, float width, bool rightAligned,
                float fontSize, float lineHeight, float paddingX,
                bool drawBackground, std::uint32_t backgroundColor,
                bool shadowText, bool whiteText) {
    const float shadowOffset = std::max(1.0f, fontSize * 0.09f);
    for (const auto& line : lines) {
        if (line.empty()) {
            y += lineHeight * SpacerScale;
            continue;
        }

        const float textWidth = line.measureWidth(fontSize);
        const float rowWidth = textWidth + paddingX * 2.0f;
        const float rowX = rightAligned ? x + width - rowWidth : x;
        if (drawBackground) addRectangle(commands, rowX, y, rowWidth, lineHeight, backgroundColor);

        float cursorX = rowX + paddingX;
        for (const auto& span : line.spans) {
            const float spanWidth = betterf3::data::approximateTextWidth(span.text, fontSize);
            const std::uint32_t rgb = whiteText ? betterf3::data::ColorWhite : span.color;
            const std::uint32_t foreground = withOpacity(rgb, 1.0f);
            if (shadowText) {
                addText(commands, cursorX + shadowOffset, y + shadowOffset,
                        fontSize, spanWidth, lineHeight,
                        betterf3::data::shadowColor(foreground), span.text);
            }
            addText(commands, cursorX, y, fontSize, spanWidth, lineHeight, foreground, span.text);
            cursorX += spanWidth;
        }
        y += lineHeight;
    }
}

} // namespace

std::atomic<BetterF3Module*> BetterF3Module::s_instance{nullptr};

BetterF3Module::BetterF3Module()
    : Module("BetterF3", "A color-coded F3-style Bedrock HUD with live world, target, graphics, and system telemetry.") {
    s_instance.store(this, std::memory_order_release);
}

BetterF3Module::~BetterF3Module() {
    auto* expected = this;
    s_instance.compare_exchange_strong(expected, nullptr, std::memory_order_acq_rel);
    pl::modmenu::unregisterButton(F3ButtonId);
}

void BetterF3Module::onInit() {
    resolveGameFunctions();
    bettertools::sdk::NearbyActors::initialize();
    bettertools::events::bus().subscribe<bettertools::events::LocalPlayerTickEvent>(
        [this](const bettertools::events::LocalPlayerTickEvent& event) {
            if (!m_worldReady.load(std::memory_order_relaxed)) return;
            if (m_safeMode.load(std::memory_order_relaxed)) return;
            const auto now = std::chrono::steady_clock::now();
            if (m_lastWorldUpdate.time_since_epoch().count() != 0 &&
                now >= m_lastWorldUpdate && now - m_lastWorldUpdate < std::chrono::milliseconds(50)) {
                return;
            }
            m_lastWorldUpdate = now;
            if (!m_loggedFirstTick.exchange(true, std::memory_order_relaxed)) {
                bettertools::log::write("betterf3: first player tick after world ready (player=%p)",
                                        event.player);
            }
            updateWorldTelemetry(event.player, now);
        });
    (void)bettertools::core::worldrender::subscribe(
        bettertools::core::worldrender::Phase::After, &BetterF3Module::onWorldRender);
    // Pie timing hooks are attached only while the chart is enabled, so a
    // build with the chart off has the same hook workload as 0.3.0.
    syncPieTiming();
    const Settings initial = settings();
    bettertools::log::write("betterf3: init complete (safeMode=%d pie=%d)",
                            initial.safeMode ? 1 : 0, initial.pieChart ? 1 : 0);
}

void BetterF3Module::syncPieTiming() {
    const Settings config = settings();
    const bool pie = config.pieChart && !config.safeMode;
    m_pieEnabled.store(pie, std::memory_order_relaxed);
    m_safeMode.store(config.safeMode, std::memory_order_relaxed);
    bettertools::core::worldrender::setTimingEnabled(pie);
    bettertools::core::gamehooks::setUpdateTimingEnabled(pie);
    if (pie && m_updateSubscription == 0) {
        m_updateSubscription = bettertools::events::bus()
            .subscribe<bettertools::events::ClientInstanceUpdateEvent>(
                [this](const bettertools::events::ClientInstanceUpdateEvent& event) {
                    const double durationMs =
                        std::isfinite(event.durationMs) && event.durationMs >= 0.0
                            ? event.durationMs : 0.0;
                    if (durationMs > 0.0) {
                        double expected = m_pendingUpdateMs.load(std::memory_order_relaxed);
                        while (!m_pendingUpdateMs.compare_exchange_weak(
                            expected, expected + durationMs, std::memory_order_relaxed)) {}
                    }
                });
    } else if (!pie && m_updateSubscription != 0) {
        bettertools::events::bus().unsubscribe(m_updateSubscription);
        m_updateSubscription = 0;
        m_pendingUpdateMs.store(0.0, std::memory_order_relaxed);
    }
}

void BetterF3Module::onEnable() {
    bettertools::log::write("betterf3: onEnable");
    setOverlayOpen(true);
    m_resetAnimator.store(true, std::memory_order_relaxed);
}

bool BetterF3Module::onKeyEvent(int keyCode, bool isDown) {
    if (!isDown || keyCode != AndroidKeyCodeF3 || !enabled) return false;
    toggleOverlay();
    return true;
}

void BetterF3Module::toggleOverlay() noexcept {
    const bool open = m_overlayOpen.load(std::memory_order_relaxed);
    m_overlayOpen.store(!open, std::memory_order_relaxed);
}

void BetterF3Module::setOverlayOpen(bool open) noexcept {
    m_overlayOpen.store(open, std::memory_order_relaxed);
}

void BetterF3Module::onWorldRender(void* levelRenderer, void* screenContext) {
    auto* instance = s_instance.load(std::memory_order_acquire);
    if (!instance) return;
    if (!instance->m_worldReady.load(std::memory_order_relaxed) &&
        usablePointer(levelRenderer) && usablePointer(screenContext)) {
        instance->m_worldReady.store(true, std::memory_order_relaxed);
        bettertools::log::write("betterf3: world ready (first LevelRenderer render pass, lr=%p sc=%p)",
                                levelRenderer, screenContext);
    }
    instance->renderChunkBorder(levelRenderer, screenContext);
}

void BetterF3Module::renderChunkBorder(void* levelRenderer, void* screenContext) {
    if (m_safeMode.load(std::memory_order_relaxed)) return;
    if (!m_overlayOpen.load(std::memory_order_relaxed) ||
        !usablePointer(levelRenderer) || !usablePointer(screenContext) ||
        !tessellatorBegin || !tessellatorColor || !tessellatorVertex || !renderMeshImmediately) {
        return;
    }

    bool showChunkBorder = false;
    {
        std::lock_guard lock(m_mutex);
        showChunkBorder = m_settings.showChunkBorder;
    }
    if (!showChunkBorder) return;

    WorldTelemetry world;
    {
        std::lock_guard lock(m_telemetryMutex);
        world = m_worldTelemetry;
    }
    if (!world.hasPlayer || !finiteVector(world.position)) return;

    void* tessellator = nullptr;
    void* playerRenderer = nullptr;
    if (!safeField(screenContext, bettertools::sdk::offsets::ScreenContext::mTessellator, tessellator) ||
        !usablePointer(tessellator) ||
        !safeField(levelRenderer, bettertools::sdk::offsets::LevelRenderer::mLevelRendererPlayer,
                   playerRenderer) ||
        !usablePointer(playerRenderer)) {
        return;
    }

    bettertools::sdk::Vec3 camera{};
    if (!safeField(playerRenderer, bettertools::sdk::offsets::LevelRendererPlayer::mCamPos, camera) ||
        !finiteVector(camera)) {
        return;
    }

    void* materialValue = nullptr;
    if (!safeField(playerRenderer, bettertools::sdk::offsets::LevelRendererPlayer::mSelectionBoxMaterial,
                   materialValue) || !usablePointer(materialValue)) {
        return;
    }
    void* material = bettertools::core::selectionBoxMaterial(playerRenderer);
    if (!usablePointer(material)) return;

    bettertools::core::ScopedShaderColor shaderColor(screenContext);
    if (!shaderColor) return;

    constexpr float bottom = -64.0f;
    constexpr float top = 320.0f;
    constexpr int chunkSize = 16;
    constexpr float verticalSpacing = 2.0f;
    constexpr int horizontalSpacing = 2;
    constexpr std::uint32_t cornerColor = 0xFF0000FFu;
    constexpr std::uint32_t middleColor = 0xFF00FFFFu;
    constexpr std::uint32_t adjacentColor = 0xFFFF0000u;

    const float chunkX = std::floor(world.position.x / static_cast<float>(chunkSize)) * chunkSize - camera.x;
    const float chunkZ = std::floor(world.position.z / static_cast<float>(chunkSize)) * chunkSize - camera.z;
    const int verticalRows = static_cast<int>(std::floor((top - bottom) / verticalSpacing)) + 1;
    const int verticalColumns = chunkSize / horizontalSpacing + 1;
    constexpr int adjacentColumns = 12;
    const int lineCount = (verticalRows + verticalColumns) * 4 + adjacentColumns;
    tessellatorBegin(tessellator, nullptr, 4, lineCount * 2, 0);

    const auto setColor = [&](std::uint32_t color) {
        tessellatorColor(tessellator,
            static_cast<float>((color >> 16) & 0xFFu) / 255.0f,
            static_cast<float>((color >> 8) & 0xFFu) / 255.0f,
            static_cast<float>(color & 0xFFu) / 255.0f,
            static_cast<float>((color >> 24) & 0xFFu) / 255.0f);
    };
    const auto verticalLine = [&](float x, float z) {
        tessellatorVertex(tessellator, x, bottom - camera.y, z);
        tessellatorVertex(tessellator, x, top - camera.y, z);
    };
    const auto verticalRing = [&](float offset) {
        verticalLine(chunkX + offset, chunkZ);
        verticalLine(chunkX + offset, chunkZ + chunkSize);
        verticalLine(chunkX, chunkZ + offset);
        verticalLine(chunkX + chunkSize, chunkZ + offset);
    };

    setColor(cornerColor);
    verticalRing(0.0f);
    verticalRing(static_cast<float>(chunkSize));

    setColor(middleColor);
    for (int column = 1; column * horizontalSpacing < chunkSize; ++column) {
        verticalRing(static_cast<float>(column * horizontalSpacing));
    }
    for (int row = 0; row < verticalRows; ++row) {
        const float y = bottom + static_cast<float>(row) * verticalSpacing - camera.y;
        tessellatorVertex(tessellator, chunkX, y, chunkZ);
        tessellatorVertex(tessellator, chunkX + chunkSize, y, chunkZ);
        tessellatorVertex(tessellator, chunkX, y, chunkZ);
        tessellatorVertex(tessellator, chunkX, y, chunkZ + chunkSize);
        tessellatorVertex(tessellator, chunkX + chunkSize, y, chunkZ);
        tessellatorVertex(tessellator, chunkX + chunkSize, y, chunkZ + chunkSize);
        tessellatorVertex(tessellator, chunkX, y, chunkZ + chunkSize);
        tessellatorVertex(tessellator, chunkX + chunkSize, y, chunkZ + chunkSize);
    }

    setColor(adjacentColor);
    for (int column = -1; column <= 2; ++column) {
        for (int row = -1; row <= 2; ++row) {
            if (column >= 0 && column <= 1 && row >= 0 && row <= 1) continue;
            verticalLine(chunkX + static_cast<float>(column * chunkSize),
                         chunkZ + static_cast<float>(row * chunkSize));
        }
    }

    alignas(8) char renderData[bettertools::sdk::offsets::OverlayMesh::RenderMeshDataSize]{};
    renderMeshImmediately(screenContext, tessellator, material, renderData);
}

void BetterF3Module::onF3ButtonClick() {
    if (!enabled) {
        setMasterEnabled(true);
        if (!keybindActive) setKeybindActive(true);
        updateEnabledState();
        if (!enabled) return;
        setOverlayOpen(true);
        bettertools::config::ConfigManager::get().save();
        return;
    }
    toggleOverlay();
}

void BetterF3Module::registerOverlayButton() {
    pl::modmenu::unregisterButton(F3ButtonId);
    if (moduleId.empty() || !settings().showF3Bottom) return;

    const std::string inactiveSvg = overlaystyle::opacitySvg(F3ButtonSvg, 0.90f);
    const std::string activeSvg = overlaystyle::opacitySvg(F3ButtonActiveSvg, 0.92f);
    pl::modmenu::ButtonBuilder builder(F3ButtonId, "F3");
    builder.moduleId(moduleId)
        .label("F3")
        .behavior(pl::modmenu::ButtonBehavior::Click)
        .defaultVisible(true)
        .stylePreset(pl::modmenu::ButtonStylePreset::Accent)
        .styleColors(0x00000001u, 0x00000001u, 0x00000001u)
        .svgIcon(inactiveSvg, false)
        .activeSvgIcon(activeSvg)
        .textColor(0xFFFFFFFFu)
        .activeTextColor(0xFF55FF55u)
        .sizeScale(0.95f, 0.95f)
        .onEvent([this](std::string_view, pl::modmenu::ButtonEvent event, float) {
            if (event == pl::modmenu::ButtonEvent::Click) onF3ButtonClick();
        });
    (void)builder.registerButton();
}

void BetterF3Module::clearOverlay() {
    if (!m_overlaySubmitted.exchange(false, std::memory_order_relaxed)) return;
    pl::modmenu::submitDrawCommands(moduleId, std::span<const pl::modmenu::DrawCommand>{});
    pl::modmenu::submitHudEditorElements(moduleId,
        std::span<const pl::modmenu::HudEditorElement>{});
}

BetterF3Module::Settings BetterF3Module::settings() const {
    std::lock_guard lock(m_mutex);
    return m_settings;
}

void BetterF3Module::updateFps(std::chrono::steady_clock::time_point now) {
    if (m_fpsWindowStart.time_since_epoch().count() == 0) {
        m_fpsWindowStart = now;
        m_fpsFrameCount = 1;
        return;
    }

    ++m_fpsFrameCount;
    const float elapsed = std::chrono::duration<float>(now - m_fpsWindowStart).count();
    if (elapsed < 0.5f) return;

    m_fps = elapsed > 0.0f
        ? static_cast<int>(std::lround(static_cast<float>(m_fpsFrameCount) / elapsed))
        : 0;
    m_fpsFrameCount = 0;
    m_fpsWindowStart = now;
}

void BetterF3Module::updateSpeed(const void* level, const bettertools::sdk::Vec3& position,
                                 std::chrono::steady_clock::time_point now) {
    if (!level || level != m_lastLevel || !m_hasSpeedSample) {
        m_lastLevel = level;
        m_lastPosition = position;
        m_lastSpeedSample = now;
        m_hasSpeedSample = level != nullptr;
        m_speed = 0.0f;
        return;
    }

    const float elapsed = std::chrono::duration<float>(now - m_lastSpeedSample).count();
    if (elapsed < 0.25f) return;

    if (elapsed > 2.0f) {
        m_speed = 0.0f;
    } else {
        const float dx = position.x - m_lastPosition.x;
        const float dy = position.y - m_lastPosition.y;
        const float dz = position.z - m_lastPosition.z;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        m_speed = std::isfinite(distance) ? distance / elapsed : 0.0f;
    }
    m_lastPosition = position;
    m_lastSpeedSample = now;
}

void BetterF3Module::updateWorldTelemetry(void* rawPlayer, std::chrono::steady_clock::time_point now) {
    std::lock_guard worldUpdateLock(m_worldUpdateMutex);
    WorldTelemetry sample{};
    if (!enabled || !usablePointer(rawPlayer)) {
        m_lastLevel = nullptr;
        m_hasSpeedSample = false;
        m_speed = 0.0f;
        m_highestBlockScanner.reset();
        m_lastEntityScan = {};
        m_entityTotal = 0;
        m_entityPlayers = 0;
        m_entityMobs = 0;
        std::lock_guard lock(m_telemetryMutex);
        m_previousPlayerTick = {};
        m_playerTickMs = 0.0f;
        m_worldTelemetry = std::move(sample);
        return;
    }

    auto* player = static_cast<SdkPlayer*>(rawPlayer);
    // NormalTick can be reached while Bedrock is constructing or tearing down
    // a player. Do not interpret an actor that has no live world objects as a
    // ready player; doing so can call world functions during the loading screen.
    auto* level = player->level();
    auto* dimension = player->dimension();
    if (!usablePointer(level) || !usablePointer(dimension) ||
        !playerWorldPosition(player, sample.position)) {
        m_lastLevel = nullptr;
        m_hasSpeedSample = false;
        m_speed = 0.0f;
        m_highestBlockScanner.reset();
        m_lastEntityScan = {};
        m_entityTotal = 0;
        m_entityPlayers = 0;
        m_entityMobs = 0;
        std::lock_guard lock(m_telemetryMutex);
        m_previousPlayerTick = now;
        m_playerTickMs = 0.0f;
        m_worldTelemetry = std::move(sample);
        return;
    }

    {
        std::lock_guard lock(m_telemetryMutex);
        if (m_previousPlayerTick.time_since_epoch().count() != 0 && now >= m_previousPlayerTick) {
            const float elapsed = std::chrono::duration<float, std::milli>(now - m_previousPlayerTick).count();
            m_playerTickMs = std::isfinite(elapsed) && elapsed >= 1.0f && elapsed < 1000.0f
                ? elapsed : 0.0f;
        } else {
            m_playerTickMs = 0.0f;
        }
        m_previousPlayerTick = now;
    }

    sample.hasPlayer = true;
    updateSpeed(level, sample.position, now);
    sample.speed = m_speed;

    if (usablePointer(player->rotationComponent())) {
        sample.rotation = player->rotation();
        sample.hasRotation = std::isfinite(sample.rotation.x) && std::isfinite(sample.rotation.y);
    }

    // A dimension can exist for a short time before its block source is ready.
    // Do not call ClientInstance::region() as a fallback during that window:
    // the native accessor is not safe while Bedrock is still loading a world.
    auto* blockSource = dimension->blockSource();
    const bool hasBlockSource = usablePointer(blockSource);

    if (const auto block = betterf3::data::blockPosition(
            sample.position.x, sample.position.y, sample.position.z)) {
        sample.hasBlock = true;
        sample.block = *block;
        if (const auto chunk = betterf3::data::chunkCoordinates(*block)) {
            sample.hasChunk = true;
            sample.chunk = *chunk;
        }
    }

    if (hasBlockSource && getDimensionId) {
        const int id = getDimensionId(blockSource);
        if (id >= -1 && id <= 16) sample.dimensionId = id;
    }

    const Settings config = settings();
    if (config.showLighting && hasBlockSource && sample.hasBlock && getBrightness) {
        const float brightness = getBrightness(blockSource,
            SdkBlockPos{sample.block.x, sample.block.y, sample.block.z});
        if (std::isfinite(brightness) && brightness >= 0.0f && brightness <= 1.25f) {
            sample.hasBrightness = true;
            sample.lightLevel = betterf3::data::brightnessToLightLevel(brightness, sample.dimensionId);
        }
    }

    if (config.showWorldTime && usablePointer(level) && getWorldTime) {
        sample.worldTicks = getWorldTime(level);
        sample.hasWorldTime = sample.worldTicks >= 0;
    }

    if (config.showWeather && usablePointer(dimension)) {
        auto* weather = dimension->weather();
        if (usablePointer(weather)) {
            sample.rainLevel = weather->rainLevel();
            sample.lightningLevel = weather->lightningLevel();
            sample.hasWeather = std::isfinite(sample.rainLevel) && std::isfinite(sample.lightningLevel) &&
                                sample.rainLevel >= 0.0f && sample.rainLevel <= 1.0f &&
                                sample.lightningLevel >= 0.0f && sample.lightningLevel <= 1.0f;
        }
    }

    if (config.showHighestBlock && hasBlockSource && sample.hasBlock && isSolidBlock) {
        const int minY = blockSource->minHeight();
        const int maxY = blockSource->maxHeight() + 1;
        if (maxY > minY && maxY - minY <= 4096) {
            const betterf3::data::HighestBlockScanner::Column column{
                player, blockSource, sample.dimensionId, sample.block.x, sample.block.z, minY, maxY};
            const auto highest = m_highestBlockScanner.update(column, now,
                [blockSource](int x, int y, int z) {
                    return isSolidBlock(blockSource, SdkBlockPos{x, y, z});
                });
            sample.hasHighestBlockQuery = true;
            sample.hasHighestBlock = highest.hasHighest;
            sample.highestBlockScanning = highest.scanning;
            sample.highestBlockY = highest.y;
        } else {
            m_highestBlockScanner.reset();
        }
    } else {
        m_highestBlockScanner.reset();
    }

    if (config.showNearbyEntities) {
        const bool firstScan = m_lastEntityScan.time_since_epoch().count() == 0;
        if (firstScan || now < m_lastEntityScan || now - m_lastEntityScan >= std::chrono::milliseconds(500)) {
            m_lastEntityScan = now;
            m_entityTotal = 0;
            m_entityPlayers = 0;
            m_entityMobs = 0;
            const bettertools::sdk::NearbyActors nearby{player, {64.0f, 64.0f, 64.0f}, 1};
            for (const auto& entry : nearby.entries()) {
                if (!usablePointer(entry.actor)) continue;
                ++m_entityTotal;
                const auto categories = entry.actor->categories();
                if ((categories & bettertools::sdk::offsets::ActorCategories::IsPlayer) != 0) {
                    ++m_entityPlayers;
                } else if ((categories & bettertools::sdk::offsets::ActorCategories::IsMob) != 0) {
                    ++m_entityMobs;
                }
            }
        }
        sample.hasEntities = true;
        sample.entityTotal = m_entityTotal;
        sample.entityPlayers = m_entityPlayers;
        sample.entityMobs = m_entityMobs;
    }

    if (config.showTarget && usablePointer(level)) {
        const auto* hit = level->storedHitResult();
        if (usablePointer(hit)) {
            const auto hitPosition = hit->position();
            if (finiteVector(hitPosition)) {
                const float dx = hitPosition.x - sample.position.x;
                const float dy = hitPosition.y - sample.position.y;
                const float dz = hitPosition.z - sample.position.z;
                const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (std::isfinite(distance)) {
                    sample.hasTargetDistance = true;
                    sample.targetDistance = distance;
                }
            }

            if (hit->type() == 0) {
                sample.targetType = 0;
                sample.targetBlock = hit->blockPosition();
                sample.targetBlockFace = hit->facing();
                if (hasBlockSource && getBlock) {
                    const auto* blockInfo = getBlock(blockSource, sample.targetBlock);
                    if (usablePointer(blockInfo)) {
                        const auto name = blockInfo->fullNameView();
                        if (!name.empty()) sample.targetBlockId = compactText(std::string(name), 72);
                        sample.targetLightEmission = blockInfo->lightEmission();
                    }
                }
            } else if (hit->type() == 1) {
                sample.targetType = 1;
                sample.targetEntityType = "Entity";
                void* target = getHitEntity ? getHitEntity(hit) : nullptr;
                if (usablePointer(target)) {
                    const auto categories = reinterpret_cast<bettertools::sdk::Actor*>(target)->categories();
                    if ((categories & bettertools::sdk::offsets::ActorCategories::IsPlayer) != 0) {
                        sample.targetEntityType = "Player";
                    } else if ((categories & bettertools::sdk::offsets::ActorCategories::IsMob) != 0) {
                        sample.targetEntityType = "Mob";
                    }
                }
            }
        }
    }

    std::lock_guard lock(m_telemetryMutex);
    m_worldTelemetry = std::move(sample);
}

void BetterF3Module::updateSystemTelemetry(std::chrono::steady_clock::time_point now) {
    if (m_lastSystemSample.time_since_epoch().count() != 0 &&
        (now < m_lastSystemSample || now - m_lastSystemSample < std::chrono::seconds(1))) return;
    m_lastSystemSample = now;
    auto sample = betterf3::telemetry::collectSystemSnapshot();
    std::lock_guard lock(m_telemetryMutex);
    m_systemTelemetry = std::move(sample);
}

void BetterF3Module::updateRendererTelemetry(std::chrono::steady_clock::time_point now) {
    if (m_lastRendererSample.time_since_epoch().count() != 0 &&
        (now < m_lastRendererSample || now - m_lastRendererSample < std::chrono::milliseconds(500))) return;
    m_lastRendererSample = now;
#if defined(__ANDROID__)
    if (eglGetCurrentContext() == EGL_NO_CONTEXT) return;
    GLint viewport[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_VIEWPORT, viewport);
    const auto* vendor = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    const auto* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    std::lock_guard lock(m_telemetryMutex);
    if (vendor && vendor[0] != '\0') m_rendererTelemetry.vendor = vendor;
    if (renderer && renderer[0] != '\0') m_rendererTelemetry.renderer = renderer;
    if (version && version[0] != '\0') m_rendererTelemetry.version = version;
    if (viewport[2] > 0 && viewport[3] > 0) {
        m_rendererTelemetry.displayWidth = viewport[2];
        m_rendererTelemetry.displayHeight = viewport[3];
    }
#endif
}

void BetterF3Module::updatePieChart(const Settings& config, float frameSeconds,
                                    std::chrono::steady_clock::time_point now,
                                    double renderMs) {
    if (!config.pieChart) {
        std::lock_guard<std::mutex> lock(m_pieMutex);
        m_framePie.reset();
        m_pieTiming = {};
        m_lastPieFrame = {};
        return;
    }

    std::lock_guard<std::mutex> lock(m_pieMutex);
    m_framePie.setSmoothing(config.pieSmoothing);

    double frameMs = 0.0;
    if (m_lastPieFrame.time_since_epoch().count() != 0 && now >= m_lastPieFrame) {
        frameMs = std::chrono::duration<double, std::milli>(now - m_lastPieFrame).count();
    } else if (std::isfinite(frameSeconds) && frameSeconds > 0.0f) {
        frameMs = static_cast<double>(frameSeconds) * 1000.0;
    }
    m_lastPieFrame = now;

    if (frameMs > 0.0) {
        betterf3::pie::FrameSample sample;
        sample.frameMs = frameMs;
        const double updateMs = m_pendingUpdateMs.exchange(0.0, std::memory_order_relaxed);
        sample.measuredMs = {
            std::isfinite(updateMs) && updateMs >= 0.0 ? updateMs : 0.0,
            std::isfinite(renderMs) && renderMs >= 0.0 ? renderMs : 0.0,
            std::isfinite(m_pieTiming.hudMs) && m_pieTiming.hudMs >= 0.0 ? m_pieTiming.hudMs : 0.0,
        };
        m_framePie.addFrame(sample);
    }

    // Update totals accumulate over every ClientInstance::update call inside a
    // frame and are reset once the frame sample has consumed them. The HUD
    // build time is stored at the end of onFrame() for the next sample.
    m_pendingUpdateMs.store(0.0, std::memory_order_relaxed);
    m_pieTiming.hudMs = 0.0;
}

bool BetterF3Module::appendPieChart(std::vector<pl::modmenu::DrawCommand>& commands,
                                    const Settings& config, float fontSize,
                                    float paddingX, float surfaceWidth, float surfaceHeight,
                                    std::uint32_t backgroundColor, PiePlacement& placement) const {
    placement = {};
    if (!config.pieChart) return false;

    betterf3::pie::FrameTimePie snapshot;
    {
        std::lock_guard<std::mutex> lock(m_pieMutex);
        snapshot = m_framePie;
    }
    if (!snapshot.hasData()) return false;

    std::array<betterf3::pie::Slice, betterf3::pie::SectionCount> slices{};
    const std::size_t sliceCount = snapshot.buildSlices(config.pieShowOther, slices);
    if (sliceCount == 0) return false;

    const float radius = std::clamp(config.pieSize, PieMinSize, PieMaxSize) * 0.5f;
    const float diameter = radius * 2.0f;
    const float legendFont = std::max(8.0f, std::min(fontSize, std::max(9.0f, radius * 0.34f)));
    const float legendLineHeight = std::ceil(legendFont * 1.35f);

    const std::array<std::uint32_t, betterf3::pie::SectionCount> sectionColors{{
        withOpacity(parseColor(config.pieTickColor,
            betterf3::pie::sectionMeta(betterf3::pie::Section::Tick).defaultColor), 1.0f),
        withOpacity(parseColor(config.pieRenderColor,
            betterf3::pie::sectionMeta(betterf3::pie::Section::Render).defaultColor), 1.0f),
        withOpacity(parseColor(config.pieHudColor,
            betterf3::pie::sectionMeta(betterf3::pie::Section::Hud).defaultColor), 1.0f),
        withOpacity(parseColor(config.pieOtherColor,
            betterf3::pie::sectionMeta(betterf3::pie::Section::Other).defaultColor), 1.0f),
    }};

    std::vector<DebugLine> legend;
    if (config.pieLegend) {
        legend.reserve(sliceCount);
        for (std::size_t index = 0; index < sliceCount; ++index) {
            const auto& slice = slices[index];
            char text[96];
            std::snprintf(text, sizeof(text), "%s  %d%%  %.2f ms",
                          betterf3::pie::sectionMeta(slice.section).label,
                          slice.percent, slice.milliseconds);
            DebugLine line;
            line.add(text, sectionColors[betterf3::pie::sectionIndex(slice.section)]);
            legend.push_back(std::move(line));
        }
    }

    const float legendWidth = legend.empty()
        ? 0.0f
        : std::min(PieMaxLegendWidth,
                   betterf3::data::columnWidth(legend, legendFont, paddingX));
    const float legendHeight = legend.empty()
        ? 0.0f
        : betterf3::data::columnHeight(legend, legendLineHeight, SpacerScale);
    const float gap = legend.empty() ? 0.0f : PieLegendGap;
    const float contentWidth = radius * 2.0f + gap + legendWidth;
    const float contentHeight = std::max(diameter, legendHeight);
    const float framePadding = config.pieBackground ? 6.0f : 0.0f;
    const float widgetWidth = contentWidth + framePadding * 2.0f;
    const float widgetHeight = contentHeight + framePadding * 2.0f;

    float widgetX = config.pieX;
    float widgetY = config.pieY;
    if (widgetX < 0.0f) {
        widgetX = surfaceWidth > 16.0f
            ? surfaceWidth - widgetWidth - std::max(6.0f, fontSize * 0.5f)
            : 16.0f;
    }
    if (widgetY < 0.0f) {
        widgetY = surfaceHeight > 16.0f
            ? surfaceHeight - widgetHeight - std::max(8.0f, fontSize * 0.7f)
            : std::max(16.0f, config.y + 180.0f);
    }
    if (surfaceWidth > 16.0f) {
        widgetX = std::clamp(widgetX, 0.0f, std::max(0.0f, surfaceWidth - widgetWidth));
    }
    if (surfaceHeight > 16.0f) {
        widgetY = std::clamp(widgetY, 0.0f, std::max(0.0f, surfaceHeight - widgetHeight));
    }

    const float centerX = widgetX + framePadding + radius;
    const float centerY = widgetY + framePadding + contentHeight * 0.5f;
    if (config.pieBackground) {
        addRectangle(commands, widgetX, widgetY, widgetWidth, widgetHeight, backgroundColor);
    }

    // Adjacent triangles overlap slightly so anti-aliased edges never leave
    // background seams between slices.
    std::array<betterf3::pie::Triangle, betterf3::pie::MaxTriangles> triangles{};
    const std::size_t triangleCount = betterf3::pie::buildTriangles(
        centerX, centerY, radius,
        config.pieRing ? PieRingInnerRatio : 0.0f,
        std::span<const betterf3::pie::Slice>(slices.data(), sliceCount),
        betterf3::pie::DefaultStartAngleDegrees, betterf3::pie::DefaultMaxStepDegrees,
        -0.35f, triangles);
    for (std::size_t index = 0; index < triangleCount; ++index) {
        const auto& triangle = triangles[index];
        addTriangle(commands,
                    triangle.x1, triangle.y1, triangle.x2, triangle.y2,
                    triangle.x3, triangle.y3,
                    sectionColors[betterf3::pie::sectionIndex(triangle.section)]);
    }

    if (!legend.empty()) {
        drawColumn(commands, legend, widgetX + framePadding + diameter + gap,
                   widgetY + framePadding + std::max(0.0f, (contentHeight - legendHeight) * 0.5f),
                   legendWidth, false, legendFont, legendLineHeight, paddingX,
                   false, backgroundColor, config.shadowText, config.whiteText);
    }

    placement.visible = true;
    placement.x = widgetX;
    placement.y = widgetY;
    placement.width = widgetWidth;
    placement.height = widgetHeight;
    return true;
}

void BetterF3Module::submitEditor(float leftWidth, float leftHeight,
                                  float rightX, float rightY, float rightWidth, float rightHeight,
                                  bool showRight, const Settings& config,
                                  const PiePlacement& pie) const {
    std::array<pl::modmenu::HudEditorElement, 3> elements{};
    const auto fillElement = [&](pl::modmenu::HudEditorElement& element, const char* id,
                                 const char* label, const char* keyX, const char* keyY,
                                 float x, float y, float width, float height) {
        element.elementId = id;
        element.displayName = label;
        element.positionKeyX = keyX;
        element.positionKeyY = keyY;
        element.x = x;
        element.y = y;
        element.width = std::max(1.0f, width);
        element.height = std::max(1.0f, height);
        element.gridSize = config.gridSize;
        element.gridGap = config.gridGap;
        element.snapThreshold = config.snapDistance;
        element.snapFlags =
            (config.snapGrid ? pl::modmenu::HudSnapGrid : pl::modmenu::HudSnapNone) |
            (config.snapElements ? pl::modmenu::HudSnapElements : pl::modmenu::HudSnapNone) |
            (config.snapCenter ? pl::modmenu::HudSnapScreenCenter : pl::modmenu::HudSnapNone);
    };

    fillElement(elements[0], HudElementId, "BetterF3", HudPositionX, HudPositionY,
                config.x, config.y, leftWidth, leftHeight);
    std::size_t count = 1;
    if (showRight) {
        fillElement(elements[1], HudTargetElementId, "BetterF3 Right Column",
                    HudRightPositionX, HudRightPositionY, rightX, rightY, rightWidth, rightHeight);
        count = 2;
    }
    if (pie.visible && count < elements.size()) {
        fillElement(elements[count], HudPieElementId, "BetterF3 Pie Chart",
                    HudPiePositionX, HudPiePositionY, pie.x, pie.y, pie.width, pie.height);
        ++count;
    }
    pl::modmenu::submitHudEditorElements(moduleId, std::span(elements.data(), count));
}

void BetterF3Module::onFrame() {
    const Settings config = settings();
    const auto frameStart = std::chrono::steady_clock::now();
    const auto now = frameStart;
    const bool resetAnimation = m_resetAnimator.exchange(false, std::memory_order_relaxed);
    if (resetAnimation) {
        m_overlayAnimator.reset();
        m_lastFrameTime = now;
    }
    float frameSeconds = 0.0166f;
    if (!resetAnimation && m_lastFrameTime.time_since_epoch().count() != 0 && now >= m_lastFrameTime) {
        frameSeconds = std::chrono::duration<float>(now - m_lastFrameTime).count();
    }
    m_lastFrameTime = now;
    const float animationProgress = m_overlayAnimator.update(
        m_overlayOpen.load(std::memory_order_relaxed), frameSeconds);
    if (m_safeMode.load(std::memory_order_relaxed)) {
        clearOverlay();
        return;
    }
    // The world-render pass records how long recent frames spent inside
    // LevelRenderer::renderLevel. Always consume it so the counter never
    // carries a stale backlog into the next visible frame.
    const double renderMs = bettertools::core::worldrender::consumeRenderDurationMs();
    if (!m_overlayAnimator.visible()) {
        {
            std::lock_guard<std::mutex> lock(m_pieMutex);
            m_pieTiming = {};
            m_lastPieFrame = {};
        }
        clearOverlay();
        return;
    }

    updatePieChart(config, frameSeconds, now, renderMs);

    updateFps(now);
    updateSystemTelemetry(now);
    updateRendererTelemetry(now);

    WorldTelemetry world;
    betterf3::telemetry::SystemSnapshot system;
    betterf3::telemetry::RendererSnapshot renderer;
    float playerTickMs = 0.0f;
    {
        std::lock_guard lock(m_telemetryMutex);
        world = m_worldTelemetry;
        system = m_systemTelemetry;
        renderer = m_rendererTelemetry;
        if (m_previousPlayerTick.time_since_epoch().count() != 0 &&
            now >= m_previousPlayerTick && now - m_previousPlayerTick < std::chrono::seconds(2)) {
            playerTickMs = m_playerTickMs;
        }
    }

    const auto surface = pl::modmenu::getHudSurfaceSize();
    const float surfaceWidth = surface.width > 16.0f && std::isfinite(surface.width)
        ? surface.width : FallbackSurfaceWidth;
    const float fontSize = std::clamp(config.textSize, 8.0f, 24.0f);
    const float lineHeight = std::ceil(fontSize * 1.38f);
    const float paddingX = std::max(3.0f, fontSize * 0.28f);
    const float marginX = std::max(6.0f, fontSize * 0.5f);
    const float sectionGap = std::max(8.0f, lineHeight * 0.55f);

    const std::string gameVersion = bettertools::core::gamehooks::gameVersion();
    const TextTheme theme{
        config.classicColors,
        config.whiteText,
        parseColor(config.accentColor, 0xFF55D7FFu) & 0x00FFFFFFu,
        parseColor(config.labelColor, 0xFFAEBECDu) & 0x00FFFFFFu,
        parseColor(config.textColor, 0xFFF0F4F8u) & 0x00FFFFFFu,
    };
    const auto color = [&](std::uint32_t reference, ColorRole role) {
        return styledColor(theme, reference, role);
    };

    std::vector<DebugLine> leftLines;
    std::vector<DebugLine> rightLines;
    bool hasLeftGroup = false;

    if (config.showVersion) {
        DebugLine line;
        line.add("Minecraft ", color(betterf3::data::ColorMinecraftName, ColorRole::Label));
        line.add(gameVersion.empty() ? "Bedrock" : compactText(gameVersion, 44) + " (Bedrock)",
                 color(betterf3::data::ColorMinecraftValue, ColorRole::Emphasis));
        leftLines.push_back(std::move(line));
        hasLeftGroup = true;
    }

    if (config.showFps) {
        appendGroupSpacer(leftLines, hasLeftGroup, config.spaceModules);
        DebugLine line;
        line.add(std::to_string(m_fps) + " fps",
                 color(betterf3::data::fpsColor(m_fps), ColorRole::Emphasis));
        if (m_fps > 0) {
            char frameTime[32];
            std::snprintf(frameTime, sizeof(frameTime), "  /  %.1f ms",
                          1000.0 / static_cast<double>(m_fps));
            line.add(frameTime, color(betterf3::data::ColorLocationValue, ColorRole::Value));
        }
        leftLines.push_back(std::move(line));
        hasLeftGroup = true;
    }

    if (config.showGameTick && world.hasPlayer && playerTickMs > 0.0f) {
        appendGroupSpacer(leftLines, hasLeftGroup, config.spaceModules);
        const float tps = std::clamp(1000.0f / playerTickMs, 0.0f, 20.0f);
        char tickText[80];
        std::snprintf(tickText, sizeof(tickText), "%.1f ms  (%.1f TPS)",
                      static_cast<double>(playerTickMs), static_cast<double>(tps));
        addKeyValue(leftLines, "Game Tick", tickText,
                    color(betterf3::data::ColorServerName, ColorRole::Label),
                    color(betterf3::data::ColorServerValue, ColorRole::Value));
        hasLeftGroup = true;
    }

    const bool showBlock = config.showBlockCoordinates && world.hasBlock;
    const bool showChunk = config.showChunkCoordinates && world.hasChunk;
    const bool showCoordinateGroup = world.hasPlayer &&
        (config.showCoordinates || showBlock || showChunk);
    if (showCoordinateGroup) {
        appendGroupSpacer(leftLines, hasLeftGroup, config.spaceModules);
        if (config.showCoordinates) {
            DebugLine line;
            line.add("XYZ: ", color(betterf3::data::ColorCoordsName, ColorRole::Label));
            line.add(betterf3::data::formatCoordinate(world.position.x) + "  ",
                     color(betterf3::data::ColorCoordX, ColorRole::Emphasis));
            line.add(betterf3::data::formatCoordinate(world.position.y) + "  ",
                     color(betterf3::data::ColorCoordY, ColorRole::Emphasis));
            line.add(betterf3::data::formatCoordinate(world.position.z),
                     color(betterf3::data::ColorCoordZ, ColorRole::Emphasis));
            leftLines.push_back(std::move(line));
        }
        if (showBlock) {
            DebugLine line;
            line.add("Block: ", color(betterf3::data::ColorCoordsName, ColorRole::Label));
            line.add(std::to_string(world.block.x) + "  ", color(betterf3::data::ColorCoordX, ColorRole::Emphasis));
            line.add(std::to_string(world.block.y) + "  ", color(betterf3::data::ColorCoordY, ColorRole::Emphasis));
            line.add(std::to_string(world.block.z), color(betterf3::data::ColorCoordZ, ColorRole::Emphasis));
            leftLines.push_back(std::move(line));
        }
        if (showChunk) {
            DebugLine relative;
            relative.add("Chunk Relative: ", color(betterf3::data::ColorChunksName, ColorRole::Label));
            relative.add(std::to_string(world.chunk.relativeX) + "  " +
                         std::to_string(world.chunk.relativeY) + "  " +
                         std::to_string(world.chunk.relativeZ),
                         color(betterf3::data::ColorChunksValue, ColorRole::Emphasis));
            leftLines.push_back(std::move(relative));

            DebugLine coordinates;
            coordinates.add("Chunk Coordinates: ", color(betterf3::data::ColorChunksName, ColorRole::Label));
            coordinates.add(std::to_string(world.chunk.chunkX) + "  " +
                            std::to_string(world.chunk.chunkY) + "  " +
                            std::to_string(world.chunk.chunkZ),
                            color(betterf3::data::ColorChunksValue, ColorRole::Emphasis));
            leftLines.push_back(std::move(coordinates));
        }
        hasLeftGroup = true;
    }

    const bool hasLocationGroup = world.hasPlayer && (
        (config.showFacing && world.hasRotation) || (config.showRotation && world.hasRotation) ||
        config.showDimension || config.showSpeed);
    if (hasLocationGroup) {
        appendGroupSpacer(leftLines, hasLeftGroup, config.spaceModules);
        if (config.showFacing && world.hasRotation) {
            addKeyValue(leftLines, "Facing", betterf3::data::facing(world.rotation.y),
                        color(betterf3::data::ColorLocationName, ColorRole::Label),
                        color(betterf3::data::ColorLocationValue, ColorRole::Value));
        }
        if (config.showRotation && world.hasRotation) {
            addKeyValue(leftLines, "Rotation",
                        betterf3::data::formatRotation(world.rotation.y, world.rotation.x),
                        color(betterf3::data::ColorLocationName, ColorRole::Label),
                        color(betterf3::data::ColorLocationValue, ColorRole::Value));
        }
        if (config.showDimension) {
            addKeyValue(leftLines, "Dimension", dimensionLabel(world.dimensionId),
                        color(betterf3::data::ColorLocationName, ColorRole::Label),
                        color(betterf3::data::ColorLocationValue, ColorRole::Value));
        }
        if (config.showSpeed) {
            addKeyValue(leftLines, "Speed", formatSpeed(world.speed),
                        color(betterf3::data::ColorLocationName, ColorRole::Label),
                        color(betterf3::data::ColorLocationValue, ColorRole::Value));
        }
        hasLeftGroup = true;
    }

    const bool hasEnvironmentGroup = world.hasPlayer && (
        (config.showWorldTime && world.hasWorldTime) || (config.showWeather && world.hasWeather) ||
        (config.showLighting && world.hasBrightness) ||
        (config.showHighestBlock && world.hasHighestBlockQuery));
    if (hasEnvironmentGroup) {
        appendGroupSpacer(leftLines, hasLeftGroup, config.spaceModules);
        if (config.showWorldTime && world.hasWorldTime) {
            addKeyValue(leftLines, "World Time", betterf3::data::formatWorldClock(world.worldTicks),
                        color(betterf3::data::ColorLocationName, ColorRole::Label),
                        color(betterf3::data::ColorLocationValue, ColorRole::Value));
        }
        if (config.showWeather && world.hasWeather) {
            char weather[64];
            std::snprintf(weather, sizeof(weather), "%s  Rain %d%%  Thunder %d%%",
                          betterf3::data::weatherName(world.rainLevel, world.lightningLevel),
                          static_cast<int>(std::lround(std::clamp(world.rainLevel, 0.0f, 1.0f) * 100.0f)),
                          static_cast<int>(std::lround(std::clamp(world.lightningLevel, 0.0f, 1.0f) * 100.0f)));
            addKeyValue(leftLines, "Weather", weather,
                        color(betterf3::data::ColorLocationName, ColorRole::Label),
                        color(betterf3::data::ColorLocationValue, ColorRole::Value));
        }
        if (config.showLighting && world.hasBrightness) {
            addKeyValue(leftLines, "Light", std::to_string(world.lightLevel) + "/15 (combined brightness)",
                        color(betterf3::data::ColorLocationName, ColorRole::Label),
                        color(betterf3::data::ColorLocationValue, ColorRole::Value));
        }
        if (config.showHighestBlock && world.hasHighestBlockQuery) {
            const std::string highest = world.hasHighestBlock
                ? std::to_string(world.highestBlockY)
                : (world.highestBlockScanning ? "Scanning..." : "None in height range");
            addKeyValue(leftLines, "Highest Solid Block", highest,
                        color(betterf3::data::ColorLocationName, ColorRole::Label),
                        color(betterf3::data::ColorLocationValue, ColorRole::Value));
        }
        hasLeftGroup = true;
    }

    if (world.hasPlayer && config.showNearbyEntities && world.hasEntities) {
        appendGroupSpacer(leftLines, hasLeftGroup, config.spaceModules);
        addKeyValue(leftLines, "Nearby Entities", std::to_string(world.entityTotal),
                    color(betterf3::data::ColorEntitiesName, ColorRole::Label),
                    color(betterf3::data::ColorEntitiesValue, ColorRole::Value));
        char entityCounts[80];
        std::snprintf(entityCounts, sizeof(entityCounts), "Players: %d  Mobs: %d  Other: %d",
                      world.entityPlayers, world.entityMobs,
                      std::max(0, world.entityTotal - world.entityPlayers - world.entityMobs));
        addKeyValue(leftLines, "Breakdown", entityCounts,
                    color(betterf3::data::ColorEntitiesName, ColorRole::Label),
                    color(betterf3::data::ColorEntitiesValue, ColorRole::Value));
    }

    if (config.showSystem) {
        addKeyValue(rightLines, "Local Time", localClock(),
                    color(betterf3::data::ColorSystemName, ColorRole::Label),
                    color(betterf3::data::ColorSystemValue, ColorRole::Value));
        addKeyValue(rightLines, "OS", system.os.empty() ? "Unknown" : compactText(system.os, 44),
                    color(betterf3::data::ColorSystemName, ColorRole::Label),
                    color(betterf3::data::ColorSystemValue, ColorRole::Value));
        addKeyValue(rightLines, "Runtime", "Bedrock Native",
                    color(betterf3::data::ColorSystemName, ColorRole::Label),
                    color(betterf3::data::ColorSystemValue, ColorRole::Value));
        addKeyValue(rightLines, "Memory Usage", formatMemoryUsage(system.memory),
                    color(betterf3::data::ColorSystemName, ColorRole::Label),
                    color(betterf3::data::ColorSystemValue, ColorRole::Value));
        addKeyValue(rightLines, "Process RSS", formatProcessMemory(system.memory.processRssKb),
                    color(betterf3::data::ColorSystemName, ColorRole::Label),
                    color(betterf3::data::ColorSystemValue, ColorRole::Value));
        std::string cpuText = system.cpuModel.empty() ? "Unavailable" : compactText(system.cpuModel, 56);
        if (system.cpuCores > 0) cpuText = std::to_string(system.cpuCores) + "x " + cpuText;
        addKeyValue(rightLines, "CPU", std::move(cpuText),
                    color(betterf3::data::ColorSystemName, ColorRole::Label),
                    color(betterf3::data::ColorSystemValue, ColorRole::Value));
        if (renderer.displayWidth > 0 && renderer.displayHeight > 0) {
            addKeyValue(rightLines, "Display", std::to_string(renderer.displayWidth) + " x " +
                        std::to_string(renderer.displayHeight),
                        color(betterf3::data::ColorSystemName, ColorRole::Label),
                        color(betterf3::data::ColorSystemValue, ColorRole::Value));
        }
        if (!renderer.vendor.empty()) {
            addKeyValue(rightLines, "GPU Vendor", compactText(renderer.vendor, 36),
                        color(betterf3::data::ColorSystemName, ColorRole::Label),
                        color(betterf3::data::ColorSystemValue, ColorRole::Value));
        }
        if (!renderer.renderer.empty()) {
            addKeyValue(rightLines, "GPU", compactText(renderer.renderer, 52),
                        color(betterf3::data::ColorSystemName, ColorRole::Label),
                        color(betterf3::data::ColorSystemValue, ColorRole::Value));
        }
        if (!renderer.version.empty()) {
            addKeyValue(rightLines, "Graphics API / Driver", compactText(renderer.version, 54),
                        color(betterf3::data::ColorSystemName, ColorRole::Label),
                        color(betterf3::data::ColorSystemValue, ColorRole::Value));
        }
        addKeyValue(rightLines, "Mod", std::string(bettertools::Name) + " v" +
                    std::string(bettertools::Version),
                    color(betterf3::data::ColorSystemName, ColorRole::Label),
                    color(betterf3::data::ColorSystemValue, ColorRole::Value));
    }

    if (config.showTarget) {
        appendGroupSpacer(rightLines, !rightLines.empty(), config.spaceModules);
        if (world.targetType == 0) {
            const auto& target = world.targetBlock;
            addKeyValue(rightLines, "Targeted Block",
                        std::to_string(target.x) + ", " + std::to_string(target.y) + ", " + std::to_string(target.z),
                        color(betterf3::data::ColorTargetName, ColorRole::Label),
                        color(betterf3::data::ColorTargetValue, ColorRole::Value));
            if (!world.targetBlockId.empty()) {
                addKeyValue(rightLines, "Block ID", world.targetBlockId,
                            color(betterf3::data::ColorTargetName, ColorRole::Label),
                            color(betterf3::data::ColorTargetValue, ColorRole::Value));
            }
            if (world.targetBlockFace >= 0) {
                addKeyValue(rightLines, "Block Face", betterf3::data::blockFace(world.targetBlockFace),
                            color(betterf3::data::ColorTargetName, ColorRole::Label),
                            color(betterf3::data::ColorTargetValue, ColorRole::Value));
            }
            if (world.targetLightEmission >= 0) {
                addKeyValue(rightLines, "Light Emission", std::to_string(world.targetLightEmission),
                            color(betterf3::data::ColorTargetName, ColorRole::Label),
                            color(betterf3::data::ColorTargetValue, ColorRole::Value));
            }
            if (world.hasTargetDistance) {
                char distance[48];
                std::snprintf(distance, sizeof(distance), "%.2f blocks", static_cast<double>(world.targetDistance));
                addKeyValue(rightLines, "Distance", distance,
                            color(betterf3::data::ColorTargetName, ColorRole::Label),
                            color(betterf3::data::ColorTargetValue, ColorRole::Value));
            }
            addKeyValue(rightLines, "Targeted Fluid", "Not exposed by Bedrock hit data",
                        color(betterf3::data::ColorTargetName, ColorRole::Label),
                        color(betterf3::data::ColorTargetValue, ColorRole::Value));
        } else if (world.targetType == 1) {
            addKeyValue(rightLines, "Targeted Entity",
                        world.targetEntityType.empty() ? "Entity" : world.targetEntityType,
                        color(betterf3::data::ColorTargetName, ColorRole::Label),
                        color(betterf3::data::ColorTargetValue, ColorRole::Value));
            if (world.hasTargetDistance) {
                char distance[48];
                std::snprintf(distance, sizeof(distance), "%.2f blocks", static_cast<double>(world.targetDistance));
                addKeyValue(rightLines, "Distance", distance,
                            color(betterf3::data::ColorTargetName, ColorRole::Label),
                            color(betterf3::data::ColorTargetValue, ColorRole::Value));
            }
        } else {
            addKeyValue(rightLines, "Target", "None",
                        color(betterf3::data::ColorTargetName, ColorRole::Label),
                        color(betterf3::data::ColorTargetValue, ColorRole::Value));
        }
    }

    const float leftWidth = betterf3::data::columnWidth(leftLines, fontSize, paddingX);
    const float leftHeight = betterf3::data::columnHeight(leftLines, lineHeight, SpacerScale);
    const float rightWidth = betterf3::data::columnWidth(rightLines, fontSize, paddingX);
    const float rightHeight = betterf3::data::columnHeight(rightLines, lineHeight, SpacerScale);
    float rightX = config.rightX >= 0.0f
        ? config.rightX : surfaceWidth - marginX - rightWidth;
    float rightY = config.rightY >= 0.0f ? config.rightY : config.y;
    if (!rightLines.empty() && config.rightX < 0.0f && !leftLines.empty() &&
        rightX < config.x + leftWidth + sectionGap) {
        rightX = config.x;
        rightY = std::max(rightY, config.y + leftHeight + sectionGap);
    }

    const std::uint32_t backgroundRgb = parseColor(
        config.backgroundColor, 0xFF000000u | betterf3::data::ColorDefaultBackground);
    const bool drawBackground = config.background && config.backgroundOpacity > 0.01f;
    const std::uint32_t backgroundColor = withOpacity(backgroundRgb, config.backgroundOpacity);
    const float surfaceHeight = surface.height > 16.0f && std::isfinite(surface.height)
        ? surface.height : 1080.0f;
    std::vector<pl::modmenu::DrawCommand> commands;
    commands.reserve((leftLines.size() + rightLines.size()) * 8 + 80);
    const float slideDistance = std::min(surfaceWidth * 0.35f, 360.0f) *
                                (1.0f - animationProgress);
    const auto animateCommands = [&](std::size_t first, float offsetX) {
        for (std::size_t i = first; i < commands.size(); ++i) {
            commands[i].x += offsetX;
            commands[i].color = multiplyAlpha(commands[i].color, animationProgress);
        }
    };
    if (!leftLines.empty()) {
        const std::size_t first = commands.size();
        drawColumn(commands, leftLines, config.x, config.y, leftWidth, false,
                   fontSize, lineHeight, paddingX, drawBackground, backgroundColor,
                   config.shadowText, config.whiteText);
        animateCommands(first, -slideDistance);
    }
    if (!rightLines.empty()) {
        const std::size_t first = commands.size();
        drawColumn(commands, rightLines, rightX, rightY, rightWidth, true,
                   fontSize, lineHeight, paddingX, drawBackground, backgroundColor,
                   config.shadowText, config.whiteText);
        animateCommands(first, slideDistance);
    }
    PiePlacement pie{};
    const std::size_t pieStart = commands.size();
    appendPieChart(commands, config, fontSize, paddingX, surfaceWidth, surfaceHeight,
                   backgroundColor, pie);
    if (pie.visible) {
        for (std::size_t index = pieStart; index < commands.size(); ++index) {
            commands[index].color = multiplyAlpha(commands[index].color, animationProgress);
        }
    }

    pl::modmenu::submitDrawCommands(moduleId, commands);
    submitEditor(leftWidth, leftHeight, rightX, rightY, rightWidth, rightHeight,
                 !rightLines.empty(), config, pie);
    // Record how long this HUD frame took (telemetry + command building +
    // submission); the next frame's pie sample reports it as the HUD slice.
    {
        const double hudMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - frameStart).count();
        std::lock_guard<std::mutex> lock(m_pieMutex);
        m_pieTiming.hudMs = std::isfinite(hudMs) && hudMs >= 0.0 ? hudMs : 0.0;
    }
    if (!m_loggedFirstFrame.exchange(true, std::memory_order_relaxed)) {
        bettertools::log::write("betterf3: first HUD frame submitted (%zu commands)",
                                commands.size());
    }
    m_overlaySubmitted.store(true, std::memory_order_relaxed);
}

void BetterF3Module::onDisable() {
    m_overlayOpen.store(false, std::memory_order_relaxed);
    m_resetAnimator.store(true, std::memory_order_relaxed);
    {
        std::lock_guard worldUpdateLock(m_worldUpdateMutex);
        {
            std::lock_guard lock(m_telemetryMutex);
            m_worldTelemetry = {};
            m_previousPlayerTick = {};
            m_playerTickMs = 0.0f;
        }
        {
            std::lock_guard<std::mutex> lock(m_pieMutex);
            m_framePie.reset();
            m_pieTiming = {};
            m_lastPieFrame = {};
        }
        m_lastWorldUpdate = {};
        m_worldReady.store(false, std::memory_order_relaxed);
        m_lastLevel = nullptr;
        m_hasSpeedSample = false;
        m_speed = 0.0f;
        m_lastEntityScan = {};
        m_entityTotal = 0;
        m_entityPlayers = 0;
        m_entityMobs = 0;
        m_highestBlockScanner.reset();
    }
    pl::modmenu::submitDrawCommands(moduleId, std::span<const pl::modmenu::DrawCommand>{});
    pl::modmenu::submitHudEditorElements(moduleId, std::span<const pl::modmenu::HudEditorElement>{});
    m_overlaySubmitted.store(false, std::memory_order_relaxed);
}

void BetterF3Module::onMenuRegistered() {
    using namespace pl::modmenu;
    ConfigSchemaBuilder schema;
    schema.defaultCategory("information")
        .category("information", "Version & Performance", "Client version, FPS, and tick timing")
        .category("world", "Player & World", "Coordinates, dimension, movement, and nearby actors")
        .category("environment", "Environment", "World time, weather, lighting, and terrain")
        .category("target", "Crosshair Target", "Block and entity hit details")
        .category("system", "System & Graphics", "OS memory, CPU, display, and GPU telemetry")
        .category("appearance", "Appearance", "Match the compact BetterF3 overlay style")
        .category("palette", "Custom Colors", "Used when Classic BetterF3 Colors is off")
        .category("pie", "Pie Chart", "Frame-time breakdown of the sections BetterF3 can measure")
        .category("editor", "HUD Editor", "Placement and snapping");

    const auto node = [](const char* key, const char* title, const char* category, ConfigControlTypeV2 type) {
        ConfigNodeV2 value{};
        value.id = key;
        value.key = key;
        value.title = title;
        value.category = category;
        value.type = type;
        return value;
    };
    const auto toggle = [&](const char* key, const char* title, const char* category, const char* defaultValue) {
        auto value = node(key, title, category, ConfigControlTypeV2::Toggle);
        value.defaultValue = defaultValue;
        schema.node(std::move(value));
    };
    const auto toggleNode = [](ConfigNodeV2 value, const char* defaultValue) {
        value.defaultValue = defaultValue;
        return value;
    };
    toggle("m_showVersion", "Bedrock Version", "information", "true");
    toggle("m_showFps", "FPS and Frame Time", "information", "true");
    toggle("m_showGameTick", "Game Tick / TPS", "information", "true");
    toggle("m_showCoordinates", "Precise Coordinates", "world", "true");
    toggle("m_showBlockCoordinates", "Block Coordinates", "world", "true");
    toggle("m_showChunkCoordinates", "Chunk Coordinates", "world", "true");
    toggle("m_showChunkBorder", "Chunk Border", "world", "true");
    toggle("m_showFacing", "Cardinal Direction", "world", "true");
    toggle("m_showRotation", "Yaw and Pitch", "world", "true");
    toggle("m_showDimension", "Dimension", "world", "true");
    toggle("m_showSpeed", "Movement Speed", "world", "true");
    toggle("m_showWorldTime", "World Time / Day", "environment", "true");
    toggle("m_showWeather", "Weather", "environment", "true");
    toggle("m_showLighting", "Block Brightness", "environment", "true");
    toggle("m_showHighestBlock", "Highest Solid Block", "environment", "true");
    toggle("m_showNearbyEntities", "Nearby Entity Counts", "world", "true");
    toggle("m_showSystem", "System and Graphics Telemetry", "system", "true");
    toggle("m_showTarget", "Crosshair Target Details", "target", "true");

    toggle("m_background", "Line Backgrounds", "appearance", "true");
    toggle("m_showF3Bottom", "Show F3 bottom", "appearance", "true");
    toggle("m_safeMode", "Safe Mode (disable telemetry hooks)", "information", "false");

    toggle("m_pieChart", "Pie Chart", "pie", "false");
    auto pieLegend = toggleNode(node("m_pieLegend", "Show Legend", "pie", ConfigControlTypeV2::Toggle), "true");
    pieLegend.visibleWhen = {{"m_pieChart", ConfigConditionOpV2::Truthy, {}}};
    schema.node(std::move(pieLegend));
    auto pieOther = toggleNode(node("m_pieShowOther", "Include Unmeasured Remainder", "pie", ConfigControlTypeV2::Toggle), "true");
    pieOther.visibleWhen = {{"m_pieChart", ConfigConditionOpV2::Truthy, {}}};
    schema.node(std::move(pieOther));
    auto pieBackground = toggleNode(node("m_pieBackground", "Chart Background", "pie", ConfigControlTypeV2::Toggle), "true");
    pieBackground.visibleWhen = {{"m_pieChart", ConfigConditionOpV2::Truthy, {}}};
    schema.node(std::move(pieBackground));
    auto pieRing = toggleNode(node("m_pieRing", "Ring Chart", "pie", ConfigControlTypeV2::Toggle), "false");
    pieRing.visibleWhen = {{"m_pieChart", ConfigConditionOpV2::Truthy, {}}};
    schema.node(std::move(pieRing));
    auto pieSize = node("m_pieSize", "Chart Diameter", "pie", ConfigControlTypeV2::SliderFloat);
    pieSize.minValue = "40";
    pieSize.maxValue = "220";
    pieSize.step = "2";
    pieSize.unit = " px";
    pieSize.defaultValue = "72";
    pieSize.visibleWhen = {{"m_pieChart", ConfigConditionOpV2::Truthy, {}}};
    schema.node(std::move(pieSize));
    auto pieSmoothing = node("m_pieSmoothing", "Smoothing", "pie", ConfigControlTypeV2::SliderFloat);
    pieSmoothing.minValue = "0";
    pieSmoothing.maxValue = "0.95";
    pieSmoothing.step = "0.05";
    pieSmoothing.defaultValue = "0.85";
    pieSmoothing.visibleWhen = {{"m_pieChart", ConfigConditionOpV2::Truthy, {}}};
    schema.node(std::move(pieSmoothing));
    const auto pieColor = [&](const char* key, const char* title, const char* defaultValue) {
        auto value = node(key, title, "pie", ConfigControlTypeV2::Color);
        value.defaultValue = defaultValue;
        value.colorAlpha = false;
        value.visibleWhen = {{"m_pieChart", ConfigConditionOpV2::Truthy, {}}};
        schema.node(std::move(value));
    };
    pieColor("m_pieTickColor", "Tick Slice Color", "#55D7FF");
    pieColor("m_pieRenderColor", "Render Slice Color", "#55FF55");
    pieColor("m_pieHudColor", "HUD Slice Color", "#FFAA00");
    pieColor("m_pieOtherColor", "Remainder Slice Color", "#8A8FA3");
    auto opacity = node("m_backgroundOpacity", "Background Opacity", "appearance", ConfigControlTypeV2::SliderFloat);
    opacity.minValue = "0.05";
    opacity.maxValue = "1";
    opacity.step = "0.05";
    opacity.unit = "";
    opacity.defaultValue = "0.44";
    opacity.visibleWhen = {{"m_background", ConfigConditionOpV2::Truthy, {}}};
    schema.node(std::move(opacity));
    auto backgroundColor = node("m_backgroundColor", "Background Color", "appearance", ConfigControlTypeV2::Color);
    backgroundColor.defaultValue = "#505050";
    backgroundColor.colorAlpha = false;
    schema.node(std::move(backgroundColor));
    auto textSize = node("m_textSize", "Text Size", "appearance", ConfigControlTypeV2::SliderFloat);
    textSize.minValue = "8";
    textSize.maxValue = "24";
    textSize.step = "1";
    textSize.unit = " px";
    textSize.defaultValue = "14";
    schema.node(std::move(textSize));
    toggle("m_shadowText", "Text Shadow", "appearance", "true");
    toggle("m_whiteText", "White Text", "appearance", "false");
    toggle("m_spaceModules", "Space Between Sections", "appearance", "true");
    toggle("m_classicColors", "Classic BetterF3 Colors", "appearance", "true");

    auto accent = node("m_accentColor", "Accent / Emphasis Color", "palette", ConfigControlTypeV2::Color);
    accent.defaultValue = "#55D7FF";
    accent.colorAlpha = false;
    schema.node(std::move(accent));
    auto labels = node("m_labelColor", "Label Color", "palette", ConfigControlTypeV2::Color);
    labels.defaultValue = "#AEBECD";
    labels.colorAlpha = false;
    schema.node(std::move(labels));
    auto values = node("m_textColor", "Value Color", "palette", ConfigControlTypeV2::Color);
    values.defaultValue = "#F0F4F8";
    values.colorAlpha = false;
    schema.node(std::move(values));

    const auto slider = [&](const char* key, const char* title, const char* min, const char* max,
                            const char* step, const char* unit = "") {
        auto value = node(key, title, "editor", ConfigControlTypeV2::SliderFloat);
        value.minValue = min;
        value.maxValue = max;
        value.step = step;
        value.unit = unit;
        schema.node(std::move(value));
    };
    slider("m_gridSize", "Snap Grid Size", "1", "100", "1");
    slider("m_gridGap", "Snap Grid Gap", "0", "100", "1");
    slider("m_snapDistance", "Snap Distance", "1", "100", "1", " px");
    toggle("m_snapGrid", "Snap to Grid", "editor", "true");
    toggle("m_snapElements", "Snap to HUD Elements", "editor", "true");
    toggle("m_snapCenter", "Snap to Screen Center", "editor", "true");
    schema.node(node("keybind", "Toggle Keybind", "information", ConfigControlTypeV2::Keybind));

    setConfigSchemaJson(moduleId, schema.toJson());
    m_menuRegistered.store(true, std::memory_order_relaxed);
    registerOverlayButton();
}

void BetterF3Module::loadConfig(const nlohmann::json& j) {
    Module::loadConfig(j);
    bool refreshF3Button = false;
    std::unique_lock lock(m_mutex);
    const bool oldShowF3Bottom = m_settings.showF3Bottom;
    const auto readFloat = [&](const char* key, float& target, float minimum, float maximum) {
        const auto it = j.find(key);
        if (it == j.end() || !it->is_number()) return;
        const float value = it->get<float>();
        if (std::isfinite(value)) target = std::clamp(value, minimum, maximum);
    };
    const auto readBool = [&](const char* key, bool& target) {
        const auto it = j.find(key);
        if (it != j.end() && it->is_boolean()) target = it->get<bool>();
    };
    const auto readString = [&](const char* key, std::string& target) {
        const auto it = j.find(key);
        if (it != j.end() && it->is_string()) target = it->get<std::string>();
    };

    readFloat(HudPositionX, m_settings.x, 0.0f, 4000.0f);
    readFloat(HudPositionY, m_settings.y, 0.0f, 4000.0f);
    readFloat(HudRightPositionX, m_settings.rightX, -1.0f, 4000.0f);
    readFloat(HudRightPositionY, m_settings.rightY, -1.0f, 4000.0f);
    readFloat("m_textSize", m_settings.textSize, 8.0f, 24.0f);
    readFloat("m_backgroundOpacity", m_settings.backgroundOpacity, 0.05f, 1.0f);
    readFloat("m_gridSize", m_settings.gridSize, 1.0f, 100.0f);
    readFloat("m_gridGap", m_settings.gridGap, 0.0f, 100.0f);
    readFloat("m_snapDistance", m_settings.snapDistance, 1.0f, 100.0f);
    readBool("m_showVersion", m_settings.showVersion);
    readBool("m_showFps", m_settings.showFps);
    readBool("m_showGameTick", m_settings.showGameTick);
    readBool("m_showCoordinates", m_settings.showCoordinates);
    readBool("m_showBlockCoordinates", m_settings.showBlockCoordinates);
    readBool("m_showChunkCoordinates", m_settings.showChunkCoordinates);
    readBool("m_showFacing", m_settings.showFacing);
    readBool("m_showRotation", m_settings.showRotation);
    readBool("m_showDimension", m_settings.showDimension);
    readBool("m_showSpeed", m_settings.showSpeed);
    readBool("m_showWorldTime", m_settings.showWorldTime);
    readBool("m_showWeather", m_settings.showWeather);
    readBool("m_showLighting", m_settings.showLighting);
    readBool("m_showHighestBlock", m_settings.showHighestBlock);
    readBool("m_showNearbyEntities", m_settings.showNearbyEntities);
    readBool("m_showSystem", m_settings.showSystem);
    readBool("m_showTarget", m_settings.showTarget);
    readBool("m_showChunkBorder", m_settings.showChunkBorder);
    readBool("m_showF3Bottom", m_settings.showF3Bottom);
    readBool("m_safeMode", m_settings.safeMode);
    readFloat(HudPiePositionX, m_settings.pieX, -1.0f, 4000.0f);
    readFloat(HudPiePositionY, m_settings.pieY, -1.0f, 4000.0f);
    readBool("m_pieChart", m_settings.pieChart);
    readBool("m_pieLegend", m_settings.pieLegend);
    readBool("m_pieShowOther", m_settings.pieShowOther);
    readBool("m_pieBackground", m_settings.pieBackground);
    readBool("m_pieRing", m_settings.pieRing);
    readFloat("m_pieSize", m_settings.pieSize, PieMinSize, PieMaxSize);
    readFloat("m_pieSmoothing", m_settings.pieSmoothing, 0.0f, PieMaxSmoothing);
    readString("m_pieTickColor", m_settings.pieTickColor);
    readString("m_pieRenderColor", m_settings.pieRenderColor);
    readString("m_pieHudColor", m_settings.pieHudColor);
    readString("m_pieOtherColor", m_settings.pieOtherColor);
    readBool("m_background", m_settings.background);
    readBool("m_shadowText", m_settings.shadowText);
    readBool("m_whiteText", m_settings.whiteText);
    readBool("m_spaceModules", m_settings.spaceModules);
    readBool("m_classicColors", m_settings.classicColors);
    readBool("m_snapGrid", m_settings.snapGrid);
    readBool("m_snapElements", m_settings.snapElements);
    readBool("m_snapCenter", m_settings.snapCenter);
    readString("m_backgroundColor", m_settings.backgroundColor);
    readString("m_accentColor", m_settings.accentColor);
    readString("m_textColor", m_settings.textColor);
    readString("m_labelColor", m_settings.labelColor);

    // The pre-restyle defaults were 12 px text and 0.62 background opacity.
    // Move those untouched defaults to the BetterF3-like defaults once, while
    // preserving values the user had deliberately changed.
    if (!j.contains(HudStyleVersion)) {
        const auto hadLegacyDefault = [&](const char* key, float value) {
            const auto it = j.find(key);
            return it != j.end() && it->is_number() &&
                   std::abs(it->get<float>() - value) < 0.001f;
        };
        if (hadLegacyDefault("m_textSize", 12.0f)) m_settings.textSize = 14.0f;
        if (hadLegacyDefault("m_backgroundOpacity", 0.62f)) {
            m_settings.backgroundOpacity = betterf3::data::DefaultBackgroundOpacity;
        }
    }
    refreshF3Button = oldShowF3Bottom != m_settings.showF3Bottom;
    lock.unlock();
    syncPieTiming();
    if (refreshF3Button && m_menuRegistered.load(std::memory_order_relaxed)) {
        registerOverlayButton();
    }
}

void BetterF3Module::saveConfig(nlohmann::json& j) {
    Module::saveConfig(j);
    std::lock_guard lock(m_mutex);
    j[HudPositionX] = m_settings.x;
    j[HudPositionY] = m_settings.y;
    j[HudRightPositionX] = m_settings.rightX;
    j[HudRightPositionY] = m_settings.rightY;
    j[HudStyleVersion] = 2;
    j["m_textSize"] = m_settings.textSize;
    j["m_backgroundOpacity"] = m_settings.backgroundOpacity;
    j["m_gridSize"] = m_settings.gridSize;
    j["m_gridGap"] = m_settings.gridGap;
    j["m_snapDistance"] = m_settings.snapDistance;
    j["m_showVersion"] = m_settings.showVersion;
    j["m_showFps"] = m_settings.showFps;
    j["m_showGameTick"] = m_settings.showGameTick;
    j["m_showCoordinates"] = m_settings.showCoordinates;
    j["m_showBlockCoordinates"] = m_settings.showBlockCoordinates;
    j["m_showChunkCoordinates"] = m_settings.showChunkCoordinates;
    j["m_showFacing"] = m_settings.showFacing;
    j["m_showRotation"] = m_settings.showRotation;
    j["m_showDimension"] = m_settings.showDimension;
    j["m_showSpeed"] = m_settings.showSpeed;
    j["m_showWorldTime"] = m_settings.showWorldTime;
    j["m_showWeather"] = m_settings.showWeather;
    j["m_showLighting"] = m_settings.showLighting;
    j["m_showHighestBlock"] = m_settings.showHighestBlock;
    j["m_showNearbyEntities"] = m_settings.showNearbyEntities;
    j["m_showSystem"] = m_settings.showSystem;
    j["m_showTarget"] = m_settings.showTarget;
    j["m_showChunkBorder"] = m_settings.showChunkBorder;
    j["m_showF3Bottom"] = m_settings.showF3Bottom;
    j["m_safeMode"] = m_settings.safeMode;
    j[HudPiePositionX] = m_settings.pieX;
    j[HudPiePositionY] = m_settings.pieY;
    j["m_pieChart"] = m_settings.pieChart;
    j["m_pieLegend"] = m_settings.pieLegend;
    j["m_pieShowOther"] = m_settings.pieShowOther;
    j["m_pieBackground"] = m_settings.pieBackground;
    j["m_pieRing"] = m_settings.pieRing;
    j["m_pieSize"] = m_settings.pieSize;
    j["m_pieSmoothing"] = m_settings.pieSmoothing;
    j["m_pieTickColor"] = m_settings.pieTickColor;
    j["m_pieRenderColor"] = m_settings.pieRenderColor;
    j["m_pieHudColor"] = m_settings.pieHudColor;
    j["m_pieOtherColor"] = m_settings.pieOtherColor;
    j["m_background"] = m_settings.background;
    j["m_shadowText"] = m_settings.shadowText;
    j["m_whiteText"] = m_settings.whiteText;
    j["m_spaceModules"] = m_settings.spaceModules;
    j["m_classicColors"] = m_settings.classicColors;
    j["m_snapGrid"] = m_settings.snapGrid;
    j["m_snapElements"] = m_settings.snapElements;
    j["m_snapCenter"] = m_settings.snapCenter;
    j["m_backgroundColor"] = m_settings.backgroundColor;
    j["m_accentColor"] = m_settings.accentColor;
    j["m_textColor"] = m_settings.textColor;
    j["m_labelColor"] = m_settings.labelColor;
}
