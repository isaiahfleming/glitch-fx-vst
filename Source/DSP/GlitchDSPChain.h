#pragma once

#include "GateEngine.h"
#include "GranularPitchEngine.h"
#include "SliceEngine.h"
#include "StutterEngine.h"
#include "TextureEngine.h"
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

    // v2.0 Independent Per-Effect Toggles
    bool stutterEnable = true;
    bool gateEnable = false;
    bool sliceEnable = false;
    bool pitchEnable = false;
    bool textureEnable = true;

    // v2.0 Sample-to-Texture Controls
    float textureMode = 0.25f;     // 0..1 (GLITCH -> HYBRID -> PAD)
    float textureLength = 0.45f;   // 0..1 (short burst -> long pad)
    float textureDensity = 0.55f;  // 0..1 (sparse -> 24 overlapping grains)

    // v2.0 Sample Input Controls
    bool useSampleSource = false;  // false = TRACK, true = SAMPLE
    bool sampleHold = false;       // hold/drone loaded sample without MIDI
};

struct SamplePlaybackState
{
    bool midiGateActive = false;
    bool retriggerRequested = false;
    double pitchRatio = 1.0;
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
    static constexpr int kLiveWaveBins = 64;

    std::atomic<int> currentGateStep{ 0 };
    std::atomic<int> currentSliceIndex{ 0 };
    std::atomic<int> currentSliceSource{ 0 };
    std::atomic<bool> currentSliceFrozen{ false };
    std::atomic<float> currentGateGain{ 1.0f };
    std::atomic<bool> currentStutterActive{ false };
    std::atomic<float> currentBpm{ 128.0f };
    std::atomic<int> activeTextureGrains{ 0 };
    std::atomic<float> samplePlayheadNorm{ -1.0f };
    std::array<std::atomic<float>, TextureEngine::kNumTelemetryPlayheads> grainPlayheads{};
    std::array<std::atomic<float>, kLiveWaveBins> liveWavePeaks{};
    std::atomic<int> liveWaveWriteBin{ 0 };

    VisualTelemetry() noexcept
    {
        for (auto& g : grainPlayheads)
            g.store(-1.0f, std::memory_order_relaxed);
        for (auto& b : liveWavePeaks)
            b.store(0.0f, std::memory_order_relaxed);
    }
};

/**
 * Complete Glitch FX v2.0 stereo DSP chain:
 *   Input (Track or Dropped Sample)
 *     -> [TextureEngine (if textureEnable)]
 *     -> [SliceEngine (if sliceEnable)]
 *     -> [StutterEngine (if stutterEnable)]
 *     -> [GranularPitchEngine (if pitchEnable)]
 *     -> [GateEngine (if gateEnable)]
 *     -> Equal-Power Dry/Wet Mix
 *     -> Soft-Clipper Safety -> Output
 *
 * Uses double-buffered atomic snapshot index for completely lock-free, allocation-free
 * pattern randomization and state restoration, plus 5 ms smoothed per-stage bypasses.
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
        textureEngine.prepare(sampleRate);
        sliceEngine.prepare(sampleRate);
        stutterEngine.prepare(sampleRate);
        pitchEngine.prepare(sampleRate);
        gateEngine.prepare(sampleRate);
        mixSmooth = 0.75f;
        initializedSmooth = false;
        sampleReadPos = 0.0;
        sampleGateSmooth = 0.0f;
    }

    void reset() noexcept
    {
        clock.reset();
        textureEngine.reset();
        sliceEngine.reset();
        stutterEngine.reset();
        pitchEngine.reset();
        gateEngine.reset();
        initializedSmooth = false;
        sampleReadPos = 0.0;
        sampleGateSmooth = 0.0f;
    }

    void process(float* leftChannel,
                 float* rightChannel,
                 int numSamples,
                 const GlitchParams& params,
                 const TransportInfo& transport,
                 const SampleView& sampleView = SampleView{},
                 const SamplePlaybackState& samplePlay = SamplePlaybackState{}) noexcept
    {
        if (leftChannel == nullptr || rightChannel == nullptr || numSamples <= 0)
            return;

        if (!initializedSmooth)
        {
            mixSmooth = std::clamp(params.dryWet, 0.0f, 1.0f);
            texBypassSmooth = params.textureEnable ? 1.0f : 0.0f;
            sliceBypassSmooth = params.sliceEnable ? 1.0f : 0.0f;
            stutterBypassSmooth = params.stutterEnable ? 1.0f : 0.0f;
            pitchBypassSmooth = params.pitchEnable ? 1.0f : 0.0f;
            gateBypassSmooth = params.gateEnable ? 1.0f : 0.0f;
            initializedSmooth = true;
        }

        if (samplePlay.retriggerRequested)
            sampleReadPos = 0.0;

        const int activeIdx = activeSnapshotIndex.load(std::memory_order_acquire);
        const PatternSnapshot& pat = snapshots[static_cast<size_t>(activeIdx)];

        clock.beginBlock(transport, params.tempoSync);

        const int numSlices = TimingClock::getSliceCountFromIndex(params.sliceIndex);
        const double sliceWindowSamples = params.tempoSync
            ? clock.getSamplesPerBar()
            : std::max(128.0, sampleRate * 1.875);
        const double stutterLenSamples = clock.getStutterLengthSamples(params.stutter);
        const float macro = std::clamp(params.glitchMacro, 0.0f, 1.0f);
        const float targetMix = std::clamp(params.dryWet, 0.0f, 1.0f);
        const float smoothCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, static_cast<float>(sampleRate * 0.005)));
        constexpr float kHalfPi = 1.5707963267948966f;

        const float targetTex     = params.textureEnable ? 1.0f : 0.0f;
        const float targetSlice   = params.sliceEnable   ? 1.0f : 0.0f;
        const float targetStutter = params.stutterEnable ? 1.0f : 0.0f;
        const float targetPitch   = params.pitchEnable   ? 1.0f : 0.0f;
        const float targetGate    = params.gateEnable    ? 1.0f : 0.0f;

        const bool usingSample = params.useSampleSource && sampleView.valid();
        const bool sampleGate = usingSample && (params.sampleHold || samplePlay.midiGateActive || transport.isPlaying);
        const float targetSampleGate = sampleGate ? 1.0f : 0.0f;
        const double sampleInc = usingSample
            ? (sampleView.sampleRate / sampleRate) * std::clamp(samplePlay.pitchRatio, 0.25, 4.0)
            : 1.0;

        float blockPeak = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float trackL = sanitize(leftChannel[i]);
            const float trackR = sanitize(rightChannel[i]);

            // Keep live rolling capture buffer updated with incoming track audio
            textureEngine.pushLiveInput(trackL, trackR);

            float dryL = trackL;
            float dryR = trackR;

            if (usingSample)
            {
                sampleGateSmooth += smoothCoeff * (targetSampleGate - sampleGateSmooth);
                if (sampleGateSmooth > 1.0e-5f)
                {
                    float smpL = 0.0f;
                    float smpR = 0.0f;
                    readSampleLoop(sampleView, sampleReadPos, smpL, smpR);
                    dryL = smpL * sampleGateSmooth;
                    dryR = smpR * sampleGateSmooth;

                    sampleReadPos += sampleInc;
                    const double len = static_cast<double>(sampleView.numSamples);
                    if (sampleReadPos >= len)
                        sampleReadPos = std::fmod(sampleReadPos, len);
                }
                else
                {
                    dryL = 0.0f;
                    dryR = 0.0f;
                }
            }

            blockPeak = std::max(blockPeak, std::max(std::fabs(dryL), std::fabs(dryR)));

            const double barPhase = clock.getBarPhase();
            const int gateStep = clock.getGateStep();

            float sL = dryL;
            float sR = dryR;

            // Smooth per-stage enable gains (5 ms click-free crossfade)
            texBypassSmooth     += smoothCoeff * (targetTex - texBypassSmooth);
            sliceBypassSmooth   += smoothCoeff * (targetSlice - sliceBypassSmooth);
            stutterBypassSmooth += smoothCoeff * (targetStutter - stutterBypassSmooth);
            pitchBypassSmooth   += smoothCoeff * (targetPitch - pitchBypassSmooth);
            gateBypassSmooth    += smoothCoeff * (targetGate - gateBypassSmooth);

            // 1. Sample-to-Texture Engine (GLITCH -> HYBRID -> PAD)
            if (texBypassSmooth > 1.0e-5f || params.textureEnable)
            {
                float wL = sL;
                float wR = sR;
                textureEngine.processSample(sL, sR, wL, wR,
                                            sampleView, usingSample, sampleGate,
                                            samplePlay.pitchRatio,
                                            params.textureMode, params.textureLength, params.textureDensity,
                                            barPhase, clock.getBpm(), macro);
                sL = sL + texBypassSmooth * (wL - sL);
                sR = sR + texBypassSmooth * (wR - sR);
            }

            // 2. Slice Engine (reorder & freeze 2/4/8/16/32 equal slices)
            if (sliceBypassSmooth > 1.0e-5f || params.sliceEnable)
            {
                float wL = sL;
                float wR = sR;
                sliceEngine.processSample(sL, sR, wL, wR,
                                          barPhase, sliceWindowSamples,
                                          numSlices, pat.slice, macro);
                sL = sL + sliceBypassSmooth * (wL - sL);
                sR = sR + sliceBypassSmooth * (wR - sR);
            }

            // 3. Stutter Engine (tempo-synced buffer repeat 1/64..1/4 or free 15..500 ms)
            if (stutterBypassSmooth > 1.0e-5f || params.stutterEnable)
            {
                float wL = sL;
                float wR = sR;
                stutterEngine.processSample(sL, sR, wL, wR,
                                            stutterLenSamples, barPhase, macro);
                sL = sL + stutterBypassSmooth * (wL - sL);
                sR = sR + stutterBypassSmooth * (wR - sR);
            }

            // 4. Granular Pitch Shifter (-12..+12 st, DENSITY, real-time formant preservation)
            if (pitchBypassSmooth > 1.0e-5f || params.pitchEnable)
            {
                float wL = sL;
                float wR = sR;
                pitchEngine.processSample(sL, sR, wL, wR,
                                          params.pitchSemitones, params.density, macro);
                sL = sL + pitchBypassSmooth * (wL - sL);
                sR = sR + pitchBypassSmooth * (wR - sR);
            }

            // 5. 16-Step Rhythmic Gate (0% full on -> 100% full mute)
            if (gateBypassSmooth > 1.0e-5f || params.gateEnable)
            {
                float wL = sL;
                float wR = sR;
                gateEngine.processSample(sL, sR, wL, wR,
                                         gateStep, pat.gate, params.gate, macro);
                sL = sL + gateBypassSmooth * (wL - sL);
                sR = sR + gateBypassSmooth * (wR - sR);
            }

            // 6. Equal-power Dry/Wet Mix
            mixSmooth += smoothCoeff * (targetMix - mixSmooth);
            const float dryGain = std::cos(mixSmooth * kHalfPi);
            const float wetGain = std::sin(mixSmooth * kHalfPi);

            float outL = dryL * dryGain + sL * wetGain;
            float outR = dryR * dryGain + sR * wetGain;

            // 7. Soft-clip safety protection (exact linear below +/-0.92, gentle tanh above)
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
        telemetry.activeTextureGrains.store(textureEngine.getActiveGrainCount(), std::memory_order_relaxed);
        telemetry.samplePlayheadNorm.store(
            (usingSample && sampleGate)
                ? static_cast<float>(sampleReadPos / static_cast<double>(std::max(1, sampleView.numSamples)))
                : -1.0f,
            std::memory_order_relaxed);

        std::array<float, TextureEngine::kNumTelemetryPlayheads> ph{};
        textureEngine.capturePlayheads(ph, sampleView, usingSample);
        for (size_t k = 0; k < ph.size(); ++k)
            telemetry.grainPlayheads[k].store(ph[k], std::memory_order_relaxed);

        const int bin = telemetry.liveWaveWriteBin.load(std::memory_order_relaxed) % VisualTelemetry::kLiveWaveBins;
        telemetry.liveWavePeaks[static_cast<size_t>(bin)].store(std::clamp(blockPeak, 0.0f, 1.0f), std::memory_order_relaxed);
        telemetry.liveWaveWriteBin.store((bin + 1) % VisualTelemetry::kLiveWaveBins, std::memory_order_relaxed);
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
        std::uniform_real_distribution<float> unitDist(0.0f, 1.0f);

        PatternSnapshot next;
        next.seed = seed;

        for (int i = 0; i < SlicePattern::kMaxSlices; ++i)
        {
            const float r = unitDist(rng);
            if (r < 0.25f)
                next.slice.sourceSlice[static_cast<size_t>(i)] = static_cast<uint8_t>(i);
            else
                next.slice.sourceSlice[static_cast<size_t>(i)] = static_cast<uint8_t>(sliceDist(rng));

            next.slice.frozen[static_cast<size_t>(i)] = (unitDist(rng) < 0.22f) ? 1u : 0u;
        }

        for (int i = 0; i < GatePattern::kNumSteps; ++i)
        {
            const bool strongBeat = (i % 4 == 0);
            float t = unitDist(rng);
            if (strongBeat)
                t = 0.55f + 0.44f * t;
            else
                t = 0.04f + 0.90f * t;
            next.gate.stepThreshold[static_cast<size_t>(i)] = std::clamp(t, 0.02f, 0.99f);
        }

        setPatterns(next);
        return next;
    }

    void setPatterns(const PatternSnapshot& snap) noexcept
    {
        const int cur = activeSnapshotIndex.load(std::memory_order_relaxed);
        const int nextIdx = 1 - cur;
        snapshots[static_cast<size_t>(nextIdx)] = snap;
        activeSnapshotIndex.store(nextIdx, std::memory_order_release);
        patternVersion.fetch_add(1, std::memory_order_release);
    }

    PatternSnapshot getActivePatterns() const noexcept
    {
        const int cur = activeSnapshotIndex.load(std::memory_order_acquire);
        return snapshots[static_cast<size_t>(cur)];
    }

    uint32_t getPatternVersion() const noexcept
    {
        return patternVersion.load(std::memory_order_acquire);
    }

    const VisualTelemetry& getTelemetry() const noexcept { return telemetry; }

private:
    static float sanitize(float x) noexcept
    {
        return std::isfinite(x) ? x : 0.0f;
    }

    static float softClipSafety(float x) noexcept
    {
        constexpr float kKnee = 0.92f;
        const float ax = std::fabs(x);
        if (ax <= kKnee)
            return x;
        const float excess = (ax - kKnee) / (1.0f - kKnee);
        const float shaped = kKnee + (1.0f - kKnee) * std::tanh(excess);
        return (x >= 0.0f) ? shaped : -shaped;
    }

    static void readSampleLoop(const SampleView& sv, double pos, float& l, float& r) noexcept
    {
        const int n = sv.numSamples;
        int i0 = static_cast<int>(pos) % n;
        if (i0 < 0)
            i0 += n;
        const int i1 = (i0 + 1) % n;
        const float frac = static_cast<float>(pos - std::floor(pos));
        l = sv.left[i0] + frac * (sv.left[i1] - sv.left[i0]);
        r = sv.right[i0] + frac * (sv.right[i1] - sv.right[i0]);

        // Smooth 3 ms micro-crossfade near sample loop wrap boundary to avoid clicks
        const int fadeLen = std::min(128, n / 8);
        if (fadeLen > 4 && i0 >= n - fadeLen)
        {
            const float alpha = static_cast<float>(n - i0) / static_cast<float>(fadeLen);
            const int wrapIdx = fadeLen - (n - i0);
            l = l * alpha + sv.left[wrapIdx] * (1.0f - alpha);
            r = r * alpha + sv.right[wrapIdx] * (1.0f - alpha);
        }
    }

    double sampleRate = 48000.0;
    TimingClock clock;
    TextureEngine textureEngine;
    SliceEngine sliceEngine;
    StutterEngine stutterEngine;
    GranularPitchEngine pitchEngine;
    GateEngine gateEngine;

    std::array<PatternSnapshot, 2> snapshots;
    std::atomic<int> activeSnapshotIndex{ 0 };
    std::atomic<uint32_t> patternVersion{ 1 };

    float mixSmooth = 0.75f;
    float texBypassSmooth = 1.0f;
    float sliceBypassSmooth = 0.0f;
    float stutterBypassSmooth = 1.0f;
    float pitchBypassSmooth = 0.0f;
    float gateBypassSmooth = 0.0f;
    bool initializedSmooth = false;

    double sampleReadPos = 0.0;
    float sampleGateSmooth = 0.0f;

    VisualTelemetry telemetry;
};

} // namespace glitchfx::dsp
