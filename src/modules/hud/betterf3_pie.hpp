#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

// Host-testable model for the BetterF3 frame-time pie chart.
//
// Bedrock does not expose its render profiler to mods, so the chart partitions
// the measured frame interval (the time between two HUD frames) into the
// timing windows BetterF3 can observe through its own hooks:
//   - Tick:    time spent inside ClientInstance::update (game/world ticking).
//   - Render:  time spent inside LevelRenderer::renderLevel (world rendering).
//   - HUD:     time spent inside the BetterF3 frame build (telemetry + draw
//              command generation).
//   - Other:   the remainder of the frame interval (UI screens, GPU present,
//              vsync wait, and anything the mod does not hook).
//
// The header intentionally has no dependency on the preloader so it can be
// compiled and exercised with a plain host compiler.
namespace betterf3::pie {

enum class Section : int {
    Tick = 0,
    Render = 1,
    Hud = 2,
    Other = 3,
};

inline constexpr std::size_t SectionCount = 4;
inline constexpr std::size_t MeasuredSectionCount = 3;

inline constexpr std::size_t sectionIndex(Section section) noexcept {
    return static_cast<std::size_t>(section);
}

struct SectionMeta {
    const char* label;
    const char* configKey;
    std::uint32_t defaultColor;
};

inline constexpr std::array<SectionMeta, SectionCount> SectionMetas{{
    {"Tick", "m_pieTickColor", 0x55D7FFu},
    {"Render", "m_pieRenderColor", 0x55FF55u},
    {"HUD", "m_pieHudColor", 0xFFAA00u},
    {"Other / Wait", "m_pieOtherColor", 0x8A8FA3u},
}};

inline constexpr const SectionMeta& sectionMeta(Section section) noexcept {
    const auto index = sectionIndex(section);
    return SectionMetas[index < SectionCount ? index : SectionCount - 1];
}

// Timings collected during one rendered frame interval. `measuredMs` is
// ordered like the measured sections (Tick, Render, Hud).
struct FrameSample {
    double frameMs = 0.0;
    std::array<double, MeasuredSectionCount> measuredMs{};
};

struct Slice {
    Section section = Section::Other;
    double milliseconds = 0.0;
    double share = 0.0;
    int percent = 0;
};

class FrameTimePie {
public:
    static constexpr double DefaultSmoothing = 0.85;
    static constexpr double MinSmoothing = 0.0;
    static constexpr double MaxSmoothing = 0.95;
    static constexpr double MaxFrameMs = 1000.0;

    void setSmoothing(double smoothing) noexcept {
        if (!std::isfinite(smoothing)) smoothing = DefaultSmoothing;
        m_smoothing = std::clamp(smoothing, MinSmoothing, MaxSmoothing);
    }

    double smoothing() const noexcept { return m_smoothing; }

    void reset() noexcept {
        m_frameMs = 0.0;
        m_values = {};
        m_samples = 0;
    }

    bool hasData() const noexcept { return m_samples > 0; }
    std::size_t sampleCount() const noexcept { return m_samples; }
    double frameMs() const noexcept { return m_frameMs; }

    double smoothedMs(Section section) const noexcept {
        const auto index = sectionIndex(section);
        return index < SectionCount ? m_values[index] : 0.0;
    }

    // Adds one frame interval. The first accepted sample is stored verbatim;
    // later samples are blended with the configured smoothing factor.
    bool addFrame(const FrameSample& sample) noexcept {
        if (!std::isfinite(sample.frameMs) || !(sample.frameMs > 0.0) ||
            sample.frameMs > MaxFrameMs) {
            return false;
        }

        std::array<double, SectionCount> values{};
        double measuredTotal = 0.0;
        for (std::size_t index = 0; index < MeasuredSectionCount; ++index) {
            double value = sample.measuredMs[index];
            if (!std::isfinite(value) || value < 0.0) value = 0.0;
            values[index] = value;
            measuredTotal += value;
        }
        values[sectionIndex(Section::Other)] = std::max(0.0, sample.frameMs - measuredTotal);

        if (m_samples == 0) {
            m_frameMs = sample.frameMs;
            m_values = values;
        } else {
            const double alpha = 1.0 - m_smoothing;
            m_frameMs += alpha * (sample.frameMs - m_frameMs);
            for (std::size_t index = 0; index < SectionCount; ++index) {
                m_values[index] += alpha * (values[index] - m_values[index]);
            }
        }
        ++m_samples;
        return true;
    }

    // Writes the non-zero slices in canonical section order (Tick, Render,
    // Hud, Other). Percentages are boundary-rounded so they sum to 100. When
    // `showOther` is false the unmeasured remainder is excluded and the
    // measured sections are renormalised to fill the chart.
    std::size_t buildSlices(bool showOther, std::span<Slice> out) const noexcept {
        if (m_samples == 0 || out.empty()) return 0;

        auto values = m_values;
        if (!showOther) values[sectionIndex(Section::Other)] = 0.0;

        double total = 0.0;
        for (const double value : values) {
            if (value > 0.0 && std::isfinite(value)) total += value;
        }
        if (!(total > 0.0)) return 0;

        std::size_t written = 0;
        double cumulative = 0.0;
        int previousPercent = 0;
        for (std::size_t index = 0; index < SectionCount && written < out.size(); ++index) {
            const double value = values[index];
            if (!(value > 0.0) || !std::isfinite(value)) continue;
            const double share = value / total;
            cumulative += share;
            const int boundary = static_cast<int>(
                std::lround(std::clamp(cumulative, 0.0, 1.0) * 100.0));
            const int percent = std::max(0, boundary - previousPercent);
            previousPercent = boundary;
            Slice slice;
            slice.section = static_cast<Section>(index);
            slice.milliseconds = value;
            slice.share = share;
            slice.percent = percent;
            out[written++] = slice;
        }
        return written;
    }

private:
    double m_frameMs = 0.0;
    std::array<double, SectionCount> m_values{};
    std::size_t m_samples = 0;
    double m_smoothing = DefaultSmoothing;
};

// One filled triangle of the chart. The preloader's TriangleFilled command
// takes three absolute vertices, so the renderer copies these vertices
// directly into the draw command.
struct Triangle {
    Section section = Section::Other;
    float x1 = 0.0f;
    float y1 = 0.0f;
    float x2 = 0.0f;
    float y2 = 0.0f;
    float x3 = 0.0f;
    float y3 = 0.0f;
};

inline constexpr float DefaultStartAngleDegrees = -90.0f;  // 12 o'clock, clockwise
inline constexpr float DefaultMaxStepDegrees = 10.0f;
inline constexpr float DefaultGapDegrees = 0.0f;
inline constexpr std::size_t MaxTriangles = 128;

// Tessellates the slices into triangles covering 360 degrees clockwise from
// `startAngleDegrees`. Slice shares are normalised, so the fan always closes
// the circle. `innerRadiusRatio` of 0 produces a solid pie (one triangle per
// angular step from the centre), a positive ratio produces a ring chart (two
// triangles per step, leaving the centre empty). A positive `gapDegrees`
// trims a gap between slices; a negative value overlaps adjacent slices,
// which hides anti-aliasing seams. The output never exceeds `out.size()`
// triangles; the step size widens instead of truncating slices whenever a
// slice can still be represented.
inline std::size_t buildTriangles(float centerX, float centerY, float radius,
                                  float innerRadiusRatio,
                                  std::span<const Slice> slices,
                                  float startAngleDegrees = DefaultStartAngleDegrees,
                                  float maxStepDegrees = DefaultMaxStepDegrees,
                                  float gapDegrees = DefaultGapDegrees,
                                  std::span<Triangle> out = {}) noexcept {
    if (!std::isfinite(centerX) || !std::isfinite(centerY) || !std::isfinite(radius) ||
        !(radius > 0.0f) || out.empty()) {
        return 0;
    }

    double totalShare = 0.0;
    std::size_t drawable = 0;
    for (const auto& slice : slices) {
        if (!(slice.share > 0.0) || !std::isfinite(slice.share)) continue;
        totalShare += slice.share;
        ++drawable;
    }
    if (drawable == 0 || !(totalShare > 0.0)) return 0;

    float ratio = std::isfinite(innerRadiusRatio) ? innerRadiusRatio : 0.0f;
    ratio = std::clamp(ratio, 0.0f, 0.95f);
    const bool ring = ratio > 0.0f;
    const float innerRadius = radius * ratio;
    const std::size_t trianglesPerStep = ring ? 2 : 1;

    float step = maxStepDegrees;
    if (!std::isfinite(step) || step <= 0.0f) step = DefaultMaxStepDegrees;

    float gap = std::isfinite(gapDegrees) ? gapDegrees : 0.0f;
    if (drawable <= 1) gap = 0.0f;

    constexpr float degreesToRadians = 3.14159265358979323846f / 180.0f;
    const auto pointX = [&](float angle, float r) {
        return centerX + r * std::cos(angle * degreesToRadians);
    };
    const auto pointY = [&](float angle, float r) {
        return centerY + r * std::sin(angle * degreesToRadians);
    };

    float angle = std::isfinite(startAngleDegrees) ? startAngleDegrees : DefaultStartAngleDegrees;
    std::size_t written = 0;
    for (const auto& slice : slices) {
        if (!(slice.share > 0.0) || !std::isfinite(slice.share)) continue;
        const float span = static_cast<float>(360.0 * slice.share / totalShare);
        const float begin = angle + gap * 0.5f;
        const float sweep = span - gap;
        angle += span;
        if (!(sweep > 0.0f)) continue;

        const std::size_t remainingSteps = (out.size() - written) / trianglesPerStep;
        if (remainingSteps == 0) break;
        int steps = static_cast<int>(std::ceil(sweep / step - 0.0001f));
        if (steps < 1) steps = 1;
        if (static_cast<std::size_t>(steps) > remainingSteps) {
            steps = static_cast<int>(remainingSteps);
        }

        for (int index = 0; index < steps; ++index) {
            const float from = begin + sweep * (static_cast<float>(index) / static_cast<float>(steps));
            const float to = begin + sweep * (static_cast<float>(index + 1) / static_cast<float>(steps));
            const float outerX0 = pointX(from, radius);
            const float outerY0 = pointY(from, radius);
            const float outerX1 = pointX(to, radius);
            const float outerY1 = pointY(to, radius);
            if (!ring) {
                Triangle triangle;
                triangle.section = slice.section;
                triangle.x1 = centerX;
                triangle.y1 = centerY;
                triangle.x2 = outerX0;
                triangle.y2 = outerY0;
                triangle.x3 = outerX1;
                triangle.y3 = outerY1;
                out[written++] = triangle;
                continue;
            }

            const float innerX0 = pointX(from, innerRadius);
            const float innerY0 = pointY(from, innerRadius);
            const float innerX1 = pointX(to, innerRadius);
            const float innerY1 = pointY(to, innerRadius);

            Triangle first;
            first.section = slice.section;
            first.x1 = innerX0;
            first.y1 = innerY0;
            first.x2 = outerX0;
            first.y2 = outerY0;
            first.x3 = outerX1;
            first.y3 = outerY1;
            out[written++] = first;

            Triangle second;
            second.section = slice.section;
            second.x1 = innerX0;
            second.y1 = innerY0;
            second.x2 = outerX1;
            second.y2 = outerY1;
            second.x3 = innerX1;
            second.y3 = innerY1;
            out[written++] = second;
        }
    }
    return written;
}

} // namespace betterf3::pie
