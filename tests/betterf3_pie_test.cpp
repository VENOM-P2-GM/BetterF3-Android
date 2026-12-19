#include "modules/hud/betterf3_pie.hpp"

#include <cassert>
#include <cmath>
#include <limits>

namespace {

bool near(double actual, double expected, double tolerance = 0.0001) {
    return std::abs(actual - expected) < tolerance;
}

bool near(float actual, float expected, float tolerance = 0.001f) {
    return std::abs(actual - expected) < tolerance;
}

}

int main() {
    using namespace betterf3::pie;

    // --- FrameTimePie accumulation -----------------------------------------
    FrameTimePie pie;
    pie.setSmoothing(0.5);
    assert(near(pie.smoothing(), 0.5));
    assert(!pie.hasData());
    assert(pie.sampleCount() == 0);

    // Invalid frame intervals are rejected without touching the state.
    assert(!pie.addFrame({0.0, {}}));
    assert(!pie.addFrame({-1.0, {}}));
    assert(!pie.addFrame({std::numeric_limits<double>::quiet_NaN(), {}}));
    assert(!pie.addFrame({std::numeric_limits<double>::infinity(), {}}));
    assert(!pie.addFrame({FrameTimePie::MaxFrameMs + 1.0, {}}));
    assert(!pie.hasData());

    // The first valid sample is stored verbatim.
    FrameSample sample;
    sample.frameMs = 20.0;
    sample.measuredMs = {6.0, 10.0, 1.0};
    assert(pie.addFrame(sample));
    assert(pie.hasData());
    assert(pie.sampleCount() == 1);
    assert(near(pie.frameMs(), 20.0));
    assert(near(pie.smoothedMs(Section::Tick), 6.0));
    assert(near(pie.smoothedMs(Section::Render), 10.0));
    assert(near(pie.smoothedMs(Section::Hud), 1.0));
    assert(near(pie.smoothedMs(Section::Other), 3.0));

    // Later samples are blended with the smoothing factor.
    sample.frameMs = 40.0;
    sample.measuredMs = {14.0, 10.0, 5.0};
    assert(pie.addFrame(sample));
    assert(pie.sampleCount() == 2);
    assert(near(pie.frameMs(), 30.0));                       // 20 + 0.5 * (40 - 20)
    assert(near(pie.smoothedMs(Section::Tick), 10.0));       // 6 + 0.5 * (14 - 6)
    assert(near(pie.smoothedMs(Section::Render), 10.0));     // unchanged
    assert(near(pie.smoothedMs(Section::Hud), 3.0));         // 1 + 0.5 * (5 - 1)
    // The remainder is computed from the raw sample (40 - 14 - 10 - 5 = 11)
    // and then blended: 3 + 0.5 * (11 - 3) = 7.
    assert(near(pie.smoothedMs(Section::Other), 7.0));

    // Measured timings that exceed the frame interval clamp "Other" to zero,
    // and negative/NaN timings are ignored.
    FrameTimePie clamped;
    clamped.setSmoothing(0.0);
    sample.frameMs = 10.0;
    sample.measuredMs = {std::numeric_limits<double>::quiet_NaN(), -4.0, 30.0};
    assert(clamped.addFrame(sample));
    assert(near(clamped.smoothedMs(Section::Tick), 0.0));
    assert(near(clamped.smoothedMs(Section::Render), 0.0));
    assert(near(clamped.smoothedMs(Section::Hud), 30.0));
    assert(near(clamped.smoothedMs(Section::Other), 0.0));

    // Smoothing is clamped, and non-finite values fall back to the default.
    FrameTimePie bounds;
    bounds.setSmoothing(-2.0);
    assert(near(bounds.smoothing(), FrameTimePie::MinSmoothing));
    bounds.setSmoothing(5.0);
    assert(near(bounds.smoothing(), FrameTimePie::MaxSmoothing));
    bounds.setSmoothing(std::numeric_limits<double>::quiet_NaN());
    assert(near(bounds.smoothing(), FrameTimePie::DefaultSmoothing));

    // --- Slice construction -------------------------------------------------
    std::array<Slice, SectionCount> slices{};
    assert(pie.buildSlices(true, slices) == 4);
    assert(slices[0].section == Section::Tick && slices[0].percent == 33);
    assert(slices[1].section == Section::Render && slices[1].percent == 34);
    assert(slices[2].section == Section::Hud && slices[2].percent == 10);
    assert(slices[3].section == Section::Other && slices[3].percent == 23);
    int percentTotal = 0;
    double shareTotal = 0.0;
    double msTotal = 0.0;
    for (std::size_t i = 0; i < 4; ++i) {
        percentTotal += slices[i].percent;
        shareTotal += slices[i].share;
        msTotal += slices[i].milliseconds;
    }
    assert(percentTotal == 100);
    assert(near(shareTotal, 1.0));
    assert(near(msTotal, 30.0));

    // Hiding the unmeasured remainder renormalises the visible slices to fill
    // the chart.
    std::array<Slice, SectionCount> withoutOther{};
    assert(pie.buildSlices(false, withoutOther) == 3);
    assert(withoutOther[0].section == Section::Tick && withoutOther[0].percent == 43);
    assert(withoutOther[1].section == Section::Render && withoutOther[1].percent == 44);
    assert(withoutOther[2].section == Section::Hud && withoutOther[2].percent == 13);
    assert(near(withoutOther[0].share + withoutOther[1].share + withoutOther[2].share, 1.0));

    // Zero-value sections are dropped instead of producing empty slices.
    FrameTimePie sparse;
    sparse.setSmoothing(0.0);
    sample.frameMs = 10.0;
    sample.measuredMs = {0.0, 7.5, 0.0};
    assert(sparse.addFrame(sample));
    std::array<Slice, SectionCount> sparseSlices{};
    assert(sparse.buildSlices(true, sparseSlices) == 2);
    assert(sparseSlices[0].section == Section::Render && sparseSlices[0].percent == 75);
    assert(sparseSlices[1].section == Section::Other && sparseSlices[1].percent == 25);

    // A pie with no samples produces no slices, and the output buffer bounds
    // the number of written slices.
    FrameTimePie empty;
    std::array<Slice, SectionCount> emptySlices{};
    assert(empty.buildSlices(true, emptySlices) == 0);
    std::array<Slice, 2> smallSliceBuffer{};
    assert(pie.buildSlices(true, smallSliceBuffer) == 2);
    assert(smallSliceBuffer[0].section == Section::Tick);
    assert(smallSliceBuffer[1].section == Section::Render);

    // --- Wedge tessellation -------------------------------------------------
    std::array<Triangle, MaxTriangles> triangles{};

    // Invalid geometry or no data never emits triangles.
    assert(buildTriangles(0.0f, 0.0f, 0.0f, 0.0f, slices, -90.0f, 10.0f, 0.0f, triangles) == 0);
    assert(buildTriangles(0.0f, 0.0f, 40.0f, 0.0f, {}, -90.0f, 10.0f, 0.0f, triangles) == 0);
    std::array<Slice, 1> zeroSlices{{{Section::Tick, 1.0, 0.0, 0}}};
    assert(buildTriangles(0.0f, 0.0f, 40.0f, 0.0f, zeroSlices, -90.0f, 10.0f, 0.0f, triangles) == 0);

    // A single solid slice has no gap and fills the full circle from centre.
    std::array<Slice, 1> full{{Slice{Section::Render, 10.0, 1.0, 100}}};
    const std::size_t fullCount = buildTriangles(100.0f, 200.0f, 40.0f, 0.0f, full,
                                                 -90.0f, 10.0f, 4.0f, triangles);
    assert(fullCount == 36);  // 360 / 10 degree steps
    for (std::size_t i = 0; i < fullCount; ++i) {
        const auto& triangle = triangles[i];
        assert(triangle.section == Section::Render);
        assert(near(triangle.x1, 100.0f) && near(triangle.y1, 200.0f));
        assert(near(std::hypot(triangle.x2 - 100.0f, triangle.y2 - 200.0f), 40.0f, 0.01f));
        assert(near(std::hypot(triangle.x3 - 100.0f, triangle.y3 - 200.0f), 40.0f, 0.01f));
    }
    // First vertex of the fan starts at 12 o'clock and proceeds clockwise.
    assert(near(triangles[0].x2, 100.0f, 0.01f));
    assert(near(triangles[0].y2, 160.0f, 0.01f));
    assert(near(triangles[fullCount - 1].x3, 100.0f, 0.01f));
    assert(near(triangles[fullCount - 1].y3, 160.0f, 0.01f));

    // Each returned triangle carries the section of its slice; shares are
    // normalised even when they do not sum to one.
    std::array<Slice, 3> unnormalised{{
        Slice{Section::Tick, 1.0, 1.0, 0},
        Slice{Section::Render, 1.0, 1.0, 0},
        Slice{Section::Hud, 1.0, 2.0, 0},
    }};
    const std::size_t normalizedCount = buildTriangles(0.0f, 0.0f, 50.0f, 0.0f, unnormalised,
                                                     -90.0f, 15.0f, 0.0f, triangles);
    int tickTriangles = 0;
    int renderTriangles = 0;
    int hudTriangles = 0;
    for (std::size_t i = 0; i < normalizedCount; ++i) {
        if (triangles[i].section == Section::Tick) ++tickTriangles;
        if (triangles[i].section == Section::Render) ++renderTriangles;
        if (triangles[i].section == Section::Hud) ++hudTriangles;
    }
    assert(tickTriangles == 6);    // 90 degrees / 15
    assert(renderTriangles == 6);  // 90 degrees / 15
    assert(hudTriangles == 12);    // 180 degrees / 15

    // A ring chart leaves the centre empty and emits two triangles per step.
    std::array<Triangle, MaxTriangles> ringTriangles{};
    const std::size_t ringCount = buildTriangles(0.0f, 0.0f, 40.0f, 0.5f, full,
                                                 0.0f, 30.0f, 0.0f, ringTriangles);
    assert(ringCount == 24);  // 12 steps * 2
    for (std::size_t i = 0; i < ringCount; ++i) {
        const auto& triangle = ringTriangles[i];
        const float firstRadius = std::hypot(triangle.x1, triangle.y1);
        const float secondRadius = std::hypot(triangle.x2, triangle.y2);
        const float thirdRadius = std::hypot(triangle.x3, triangle.y3);
        assert(near(firstRadius, 20.0f, 0.02f) || near(firstRadius, 40.0f, 0.02f));
        assert(near(secondRadius, 20.0f, 0.02f) || near(secondRadius, 40.0f, 0.02f));
        assert(near(thirdRadius, 20.0f, 0.02f) || near(thirdRadius, 40.0f, 0.02f));
    }
    // The inner radius ratio is clamped rather than producing inverted rings.
    std::array<Triangle, 4> tiny{};
    const std::size_t tinyCount = buildTriangles(0.0f, 0.0f, 40.0f, 5.0f, full, 0.0f, 360.0f, 0.0f, tiny);
    assert(tinyCount == 2);
    for (std::size_t i = 0; i < tinyCount; ++i) {
        assert(std::hypot(tiny[i].x1, tiny[i].y1) <= 40.0f + 0.01f);
    }

    // The output buffer is a hard limit; slices are truncated instead of
    // overflowing.
    std::array<Triangle, 5> limited{};
    const std::size_t limitedCount = buildTriangles(0.0f, 0.0f, 40.0f, 0.0f, slices,
                                                    -90.0f, 5.0f, 0.0f, limited);
    assert(limitedCount == 5);

    // A positive gap trims each slice, a negative gap overlaps adjacent ones.
    std::array<Slice, 2> halves{{
        Slice{Section::Tick, 1.0, 0.5, 50},
        Slice{Section::Render, 1.0, 0.5, 50},
    }};
    std::array<Triangle, 64> gapped{};
    const std::size_t gappedCount = buildTriangles(0.0f, 0.0f, 100.0f, 0.0f, halves,
                                                   0.0f, 10.0f, 4.0f, gapped);
    assert(gappedCount == 36);  // two 178 degree halves -> ceil(17.8) = 18 each
    // With gap 4, the first slice starts at 2 degrees, which is above the x axis.
    assert(gapped[0].y2 > 0.0f);
    // A gap larger than a slice removes nothing but never produces NaN.
    std::array<Triangle, 64> wideGap{};
    const std::size_t wideGapCount = buildTriangles(0.0f, 0.0f, 100.0f, 0.0f, halves,
                                                    0.0f, 10.0f, 720.0f, wideGap);
    assert(wideGapCount == 0);

    // Non-finite step or start angle falls back to safe defaults.
    std::array<Triangle, 64> fallback{};
    const std::size_t fallbackCount = buildTriangles(0.0f, 0.0f, 10.0f, 0.0f, full,
                                                     std::numeric_limits<float>::quiet_NaN(),
                                                     -1.0f, std::numeric_limits<float>::quiet_NaN(),
                                                     fallback);
    assert(fallbackCount == 36);
    for (std::size_t i = 0; i < fallbackCount; ++i) {
        assert(std::isfinite(fallback[i].x2) && std::isfinite(fallback[i].y2));
        assert(std::isfinite(fallback[i].x3) && std::isfinite(fallback[i].y3));
    }

    // Section metadata stays aligned with the enum order.
    assert(sectionIndex(Section::Tick) == 0);
    assert(sectionIndex(Section::Render) == 1);
    assert(sectionIndex(Section::Hud) == 2);
    assert(sectionIndex(Section::Other) == 3);
    assert(SectionMetas.size() == SectionCount);
    for (const auto& meta : SectionMetas) {
        assert(meta.label != nullptr && meta.label[0] != '\0');
        assert(meta.configKey != nullptr && meta.configKey[0] != '\0');
    }
}
