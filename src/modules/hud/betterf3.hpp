#pragma once

#include "betterf3_animation.hpp"
#include "betterf3_data.hpp"
#include "betterf3_telemetry.hpp"

#include <betterf3/sdk/Types.hpp>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

class BetterF3Hud {
public:
    BetterF3Hud(std::string moduleId, std::string modId);
    ~BetterF3Hud();

    BetterF3Hud(const BetterF3Hud&) = delete;
    BetterF3Hud& operator=(const BetterF3Hud&) = delete;

    void initialize();
    void setEnabled(bool enabled);
    void setRuntimeActive(bool active);
    bool isEnabled() const noexcept;

    void onPlayerTick(void* player);
    void onFrame();
    bool onKeyEvent(int keyCode, bool isDown);
    void toggleOverlay() noexcept;
    void setOverlayOpen(bool open) noexcept;

    void registerMenu();
    void updateConfigValue(std::string_view key, std::string_view value);
    void loadConfig(const nlohmann::json& json);
    void saveConfig(nlohmann::json& json) const;
    void setPersistCallback(std::function<void()> callback);
    void setModId(std::string modId);

private:
    struct Settings {
        float x = 8.0f;
        float y = 8.0f;
        float rightX = -1.0f;
        float rightY = -1.0f;
        float textSize = 14.0f;
        float backgroundOpacity = betterf3::data::DefaultBackgroundOpacity;
        float gridSize = 16.0f;
        float gridGap = 4.0f;
        float snapDistance = 12.0f;
        bool showVersion = true;
        bool showFps = true;
        bool showGameTick = true;
        bool showCoordinates = true;
        bool showBlockCoordinates = true;
        bool showChunkCoordinates = true;
        bool showFacing = true;
        bool showRotation = true;
        bool showDimension = true;
        bool showSpeed = true;
        bool showWorldTime = true;
        bool showWeather = true;
        bool showLighting = true;
        bool showHighestBlock = true;
        bool showNearbyEntities = true;
        bool showSystem = true;
        bool showTarget = true;
        bool showF3Bottom = true;
        bool background = true;
        bool shadowText = true;
        bool whiteText = false;
        bool spaceModules = true;
        bool classicColors = true;
        bool snapGrid = true;
        bool snapElements = true;
        bool snapCenter = true;
        std::string backgroundColor = "#505050";
        std::string accentColor = "#55D7FF";
        std::string textColor = "#F0F4F8";
        std::string labelColor = "#AEBECD";
    };

    struct WorldTelemetry {
        bool hasPlayer = false;
        betterf3::sdk::Vec3 position{};
        bool hasRotation = false;
        betterf3::sdk::Vec2 rotation{};
        float speed = 0.0f;
        int dimensionId = -1;
        bool hasBlock = false;
        betterf3::data::BlockPosition block{};
        bool hasChunk = false;
        betterf3::data::ChunkCoordinates chunk{};
        bool hasBrightness = false;
        int lightLevel = 0;
        bool hasWorldTime = false;
        std::int32_t worldTicks = 0;
        bool hasWeather = false;
        float rainLevel = 0.0f;
        float lightningLevel = 0.0f;
        bool hasHighestBlockQuery = false;
        bool hasHighestBlock = false;
        bool highestBlockScanning = false;
        int highestBlockY = 0;
        bool hasEntities = false;
        int entityTotal = 0;
        int entityPlayers = 0;
        int entityMobs = 0;
        int targetType = -1;
        betterf3::sdk::BlockPos targetBlock{};
        int targetBlockFace = -1;
        std::string targetBlockId;
        int targetLightEmission = -1;
        std::string targetEntityType;
        bool hasTargetDistance = false;
        float targetDistance = 0.0f;
    };

    Settings settings() const;
    void onEnable();
    void onDisable();
    void onF3ButtonClick();
    void registerOverlayButton();
    void clearOverlay();
    void updateFps(std::chrono::steady_clock::time_point now);
    void updateSpeed(const void* level, const betterf3::sdk::Vec3& position,
                     std::chrono::steady_clock::time_point now);
    void updateWorldTelemetry(void* player, std::chrono::steady_clock::time_point now);
    void updateSystemTelemetry(std::chrono::steady_clock::time_point now);
    void updateRendererTelemetry(std::chrono::steady_clock::time_point now);
    void submitEditor(float leftWidth, float leftHeight,
                      float rightX, float rightY, float rightWidth, float rightHeight,
                      bool showRight, const Settings& config) const;
    void persist() const;

    mutable std::mutex m_mutex;
    Settings m_settings;
    std::function<void()> m_persistCallback;
    std::string m_moduleId;
    std::string m_modId;
    std::atomic<bool> m_enabled{true};
    std::atomic<bool> m_runtimeActive{true};
    std::atomic<bool> m_overlayOpen{true};
    std::atomic<bool> m_resetAnimator{true};
    std::atomic<bool> m_overlaySubmitted{false};
    std::atomic<bool> m_menuRegistered{false};
    betterf3::animation::SlideAnimator m_overlayAnimator;
    std::chrono::steady_clock::time_point m_lastFrameTime{};

    std::chrono::steady_clock::time_point m_fpsWindowStart{};
    std::uint32_t m_fpsFrameCount = 0;
    int m_fps = 0;
    const void* m_lastLevel = nullptr;
    std::chrono::steady_clock::time_point m_lastSpeedSample{};
    betterf3::sdk::Vec3 m_lastPosition{};
    bool m_hasSpeedSample = false;
    float m_speed = 0.0f;

    mutable std::mutex m_telemetryMutex;
    std::mutex m_worldUpdateMutex;
    std::chrono::steady_clock::time_point m_previousPlayerTick{};
    std::chrono::steady_clock::time_point m_lastWorldUpdate{};
    float m_playerTickMs = 0.0f;
    WorldTelemetry m_worldTelemetry;
    betterf3::telemetry::SystemSnapshot m_systemTelemetry;
    betterf3::telemetry::RendererSnapshot m_rendererTelemetry;
    std::chrono::steady_clock::time_point m_lastSystemSample{};
    std::chrono::steady_clock::time_point m_lastRendererSample{};

    betterf3::data::HighestBlockScanner m_highestBlockScanner;
    std::chrono::steady_clock::time_point m_lastEntityScan{};
    int m_entityTotal = 0;
    int m_entityPlayers = 0;
    int m_entityMobs = 0;
};
