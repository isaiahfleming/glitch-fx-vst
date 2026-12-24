#pragma once

#include "GateEngine.h"
#include "GranularPitchEngine.h"
#include "SliceEngine.h"
#include "StutterEngine.h"
#include "TimingClock.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <random>

namespace glitchfx::dsp
{

struct GlitchParams
{
    float glitchMacro = 0.5f;      // 0..1 (0-100%)
    float stutter = 0.25f;         // 0..1 (maps 1/64..1/4 synced or 15..500 ms free)
    float gate = 0.35f;            // 0..1 (0% full on -> 100% full mute)
    int sliceIndex = 2;            // 0=2, 1=4, 2=8, 3=16, 4=32
    float pitchSemitones = 0.0f;   // -12..+12 st
    float density = 0.5f;          // 0..1 (sparse -> dense)
    float dryWet = 0.75f;          // 0..1 (equal-power mix)
    bool tempoSync = true;
};

struct PatternSnapshot
{
    SlicePattern slice = SlicePattern::makeDefault();
    GatePattern gate = GatePattern::makeDefault();
    uint32_t seed = 0x1337C0DEu;
};

/**
 * Lock-free visual telemetry updated by the audio thread and polled by the UI timer.
 */
struct VisualTelemetry
{
    std::atomic<int> currentGateStep{ 0 };
    std::atomic<int> currentSliceIndex{ 0 };
    std::atomic<int> currentSliceSource{ 0 };
    std::atomic<bool> currentSliceFrozen{ false };
    std::atomic<float> currentGateGain{ 1.0f };
    std::atomic<bool> currentStutterActive{ false };
    std::atomic<float> currentBpm{ 128.0f };
};

/**
 * Complete Glitch FX stereo DSP chain:
 *   Input -> SliceEngine -> StutterEngine -> GranularPitchEngine (Formant Preserving)
 *         -> GateEngine -> Equal-Power Dry/Wet Mix -> Soft-Clipper Safety -> Output
 *
 * Uses double-buffered atomic snapshot index for completely lock-free, allocation-free
 * pattern randomization and state restoration.
 */
class GlitchDSPChain
{
public:
    GlitchDSPChain() noexcept
    {
        snapshots[0] = PatternSnapshot{};
        snapshots[1] = PatternSnapshot{};
    }

    void prepare(double newSampleRate)
    {
        sampleRate = (newSampleRate > 1.0) ? newSampleRate : 44100.0;
        clock.prepare(sampleRate);
        sliceEngine.prepare(sampleRate);
        stutterEngine.prepare(sampleRate);
        pitchEngine.prepare(sampleRate);
        gateEngine.prepare(sampleRate);
        mixSmooth = 0.75f;
        initializedMix = false;
    }

    void reset() noexcept
    {
        clock.reset();
        sliceEngine.reset();
        stutterEngine.reset();
        pitchEngine.reset();
        gateEngine.reset();
        initializedMix = false;
    }

    void process(float* leftChannel,
                 float* rightChannel,
                 int numSamples,
                 const GlitchParams& params,
                 const TransportInfo& transport) noexcept
    {
        if (leftChannel == nullptr || rightChannel == nullptr || numSamples <= 0)
            return;

        if (!initializedMix)
        {
            mixSmooth = std::clamp(params.dryWet, 0.0f, 1.0f);
            initializedMix = true;
        }

        const int activeIdx = activeSnapshotIndex.load(std::memory_order_acquire);
        const PatternSnapshot& pat = snapshots[static_cast<size_t>(activeIdx)];

        clock.beginBlock(transport, params.tempoSync);

        const int numSlices = TimingClock::getSliceCountFromIndex(params.sliceIndex);
        const double sliceWindowSamples = params.tempoSync
            ? clock.getSamplesPerBar()
            : std::max(128.0, sampleRate * 1.875); // ~1 bar at 128 BPM fallback window
        const double stutterLenSamples = clock.getStutterLengthSamples(params.stutter);
        const float macro = std::clamp(params.glitchMacro, 0.0f, 1.0f);
        const float targetMix = std::clamp(params.dryWet, 0.0f, 1.0f);
        const float mixCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, static_cast<float>(sampleRate * 0.005)));
        constexpr float kHalfPi = 1.5707963267948966f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float dryL = sanitize(leftChannel[i]);
            const float dryR = sanitize(rightChannel[i]);

            const double barPhase = clock.getBarPhase();
            const int gateStep = clock.getGateStep();

            float sL = dryL;
            float sR = dryR;

            // 1. Slice Engine (reorder & freeze 2/4/8/16/32 equal slices)
            sliceEngine.processSample(sL, sR, sL, sR,
                                      barPhase, sliceWindowSamples,
                                      numSlices, pat.slice, macro);

            // 2. Stutter Engine (tempo-synced buffer repeat 1/64..1/4 or free 15..500 ms)
            stutterEngine.processSample(sL, sR, sL, sR,
                                        stutterLenSamples, barPhase, macro);

            // 3. Granular Pitch Shifter (-12..+12 st, DENSITY, real-time formant preservation)
            pitchEngine.processSample(sL, sR, sL, sR,
                                      params.pitchSemitones, params.density, macro);

            // 4. 16-Step Rhythmic Gate (0% full on -> 100% full mute)
            gateEngine.processSample(sL, sR, sL, sR,
                                     gateStep, pat.gate, params.gate, macro);

            // 5. Equal-power Dry/Wet Mix
            mixSmooth += mixCoeff * (targetMix - mixSmooth);
            const float dryGain = std::cos(mixSmooth * kHalfPi);
            const float wetGain = std::sin(mixSmooth * kHalfPi);

            float outL = dryL * dryGain + sL * wetGain;
            float outR = dryR * dryGain + sR * wetGain;

            // 6. Soft-clip safety protection (exact linear below +/-0.92, gentle tanh above)
            leftChannel[i] = softClipSafety(sanitize(outL));
            rightChannel[i] = softClipSafety(sanitize(outR));

            clock.advanceSample();
        }

        // Publish telemetry once per block (relaxed atomics)
        telemetry.currentGateStep.store(gateEngine.getCurrentStep(), std::memory_order_relaxed);
        telemetry.currentSliceIndex.store(sliceEngine.getCurrentSliceIndex(), std::memory_order_relaxed);
        telemetry.currentSliceSource.store(sliceEngine.getCurrentSourceSlice(), std::memory_order_relaxed);
        telemetry.currentSliceFrozen.store(sliceEngine.isCurrentSliceFrozen(), std::memory_order_relaxed);
        telemetry.currentGateGain.store(gateEngine.getCurrentGain(), std::memory_order_relaxed);
        telemetry.currentStutterActive.store(stutterEngine.isActive(), std::memory_order_relaxed);
        telemetry.currentBpm.store(static_cast<float>(clock.getBpm()), std::memory_order_relaxed);
    }

    /**
     * Thread-safe randomization called from UI/message thread.
     * Writes into the inactive snapshot slot and flips activeSnapshotIndex atomically.
     */
    PatternSnapshot randomizePatterns(uint32_t seed = 0) noexcept
    {
        if (seed == 0)
        {
            std::random_device rd;
            seed = (rd() ^ (patternVersion.load(std::memory_order_relaxed) * 2654435761u));
            if (seed == 0)
                seed = 0x9E3779B9u;
        }

        std::mt19937 rng(seed);
        std::uniform_int_distribution<int> sliceDist(0, SlicePattern::kMaxSlices - 1);
        std::uniform_real_distribution<float> probDist(0.0f, 1.0f);

        PatternSnapshot next;
        next.seed = seed;

        // Build slice reorder + freeze pattern with musical bias
        // Keep step 0 occasionally anchored for groove, shuffle others freely
        for (int i = 0; i < SlicePattern::kMaxSlices; ++i)
        {
            if (i % 8 == 0 && probDist(rng) < 0.45f)
                next.slice.sourceSlice[static_cast<size_t>(i)] = static_cast<uint8_t>(i);
            else if (probDist(rng) < 0.35f && i > 0)
                next.slice.sourceSlice[static_cast<size_t>(i)] = static_cast<uint8_t>((i - 1) % SlicePattern::kMaxSlices);
            else
                next.slice.sourceSlice[static_cast<size_t>(i)] = static_cast<uint8_t>(sliceDist(rng));

            next.slice.frozen[static_cast<size_t>(i)] = (probDist(rng) < 0.28f) ? 1u : 0u;
        }

        // Build 16-step gate pattern with unique evenly-spaced thresholds shuffled
        std::array<int, GatePattern::kNumSteps> perm{};
        for (int i = 0; i < GatePattern::kNumSteps; ++i)
            perm[static_cast<size_t>(i)] = i;
        std::shuffle(perm.begin(), perm.end(), rng);
        for (int i = 0; i < GatePattern::kNumSteps; ++i)
        {
            next.gate.stepThreshold[static_cast<size_t>(i)] =
                (static_cast<float>(perm[static_cast<size_t>(i)]) + 0.5f) / static_cast<float>(GatePattern::kNumSteps);
        }

        setPatterns(next);
        return next;
    }

    void setPatterns(const PatternSnapshot& next) noexcept
    {
        const int currIdx = activeSnapshotIndex.load(std::memory_order_relaxed);
        const int writeIdx = 1 - currIdx;
        snapshots[static_cast<size_t>(writeIdx)] = next;
        activeSnapshotIndex.store(writeIdx, std::memory_order_release);
        patternVersion.fetch_add(1, std::memory_order_release);
    }

    PatternSnapshot getActivePatterns() const noexcept
    {
        const int idx = activeSnapshotIndex.load(std::memory_order_acquire);
        return snapshots[static_cast<size_t>(idx)];
    }

    uint32_t getPatternVersion() const noexcept
    {
        return patternVersion.load(std::memory_order_acquire);
    }

    const VisualTelemetry& getTelemetry() const noexcept { return telemetry; }
    const GranularPitchEngine& getPitchEngine() const noexcept { return pitchEngine; }

private:
    static inline float sanitize(float x) noexcept
    {
        return std::isfinite(x) ? x : 0.0f;
    }

    static inline float softClipSafety(float x) noexcept
    {
        constexpr float threshold = 0.92f;
        const float ax = std::fabs(x);
        if (ax <= threshold)
            return x;
        const float sign = (x >= 0.0f) ? 1.0f : -1.0f;
        const float excess = (ax - threshold) / (1.0f - threshold);
        return sign * (threshold + (1.0f - threshold) * std::tanh(excess));
    }

    double sampleRate = 44100.0;
    TimingClock clock;
    SliceEngine sliceEngine;
    StutterEngine stutterEngine;
    GranularPitchEngine pitchEngine;
    GateEngine gateEngine;

    std::array<PatternSnapshot, 2> snapshots{};
    std::atomic<int> activeSnapshotIndex{ 0 };
    std::atomic<uint32_t> patternVersion{ 1 };
    VisualTelemetry telemetry;

    float mixSmooth = 0.75f;
    bool initializedMix = false;
};

} // namespace glitchfx::dsp
