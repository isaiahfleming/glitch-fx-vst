#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace glitchfx::dsp
{

struct SampleView
{
    const float* left = nullptr;
    const float* right = nullptr;
    int numSamples = 0;
    double sampleRate = 48000.0;

    bool valid() const noexcept
    {
        return left != nullptr && right != nullptr && numSamples > 32 && sampleRate > 1.0;
    }
};

/**
 * Zero-allocation Sample-to-Texture granular & atmospheric diffusion engine.
 *
 * Continuously morphs via textureMode (0..1) from:
 *   - GLITCH (0.00..0.35): tight short grains (18..90 ms), sharp Tukey windows,
 *                          tempo-synced rhythmic position jumps, minimal diffusion.
 *   - HYBRID (0.35..0.70): overlapping rhythmic-atmospheric clouds with stereo spray
 *                          and moderate allpass/FDN diffusion.
 *   - PAD    (0.70..1.00): long overlapping Hann grains (220..950 ms), smooth LFO scan,
 *                          subtle stereo micro-detune shimmer, and a lush 4-tap
 *                          Hadamard FDN + allpass atmospheric diffuser so even a short
 *                          50 ms impulse blooms into a sustained evolving pad.
 *
 * Operates identically on either a loaded drag-and-drop sample buffer OR a rolling
 * 4-second stereo capture buffer fed by live track audio.
 */
class TextureEngine
{
public:
    static constexpr int kMaxGrains = 24;
    static constexpr int kNumTelemetryPlayheads = 8;

    void prepare(double newSampleRate)
    {
        sampleRate = (newSampleRate > 1.0) ? newSampleRate : 44100.0;

        // 4.0-second rolling stereo capture buffer for live track mode
        liveBufferSize = std::max(4096, static_cast<int>(sampleRate * 4.0));
        liveL.assign(static_cast<size_t>(liveBufferSize), 0.0f);
        liveR.assign(static_cast<size_t>(liveBufferSize), 0.0f);

        // Pre-allocate 2 series stereo Schroeder allpass diffusers
        const std::array<double, 2> apMsL = { 13.1, 23.7 };
        const std::array<double, 2> apMsR = { 14.3, 25.1 };
        for (size_t i = 0; i < 2; ++i)
        {
            apLenL[i] = std::max(32, static_cast<int>(sampleRate * apMsL[i] * 0.001));
            apLenR[i] = std::max(32, static_cast<int>(sampleRate * apMsR[i] * 0.001));
            apBufL[i].assign(static_cast<size_t>(apLenL[i]), 0.0f);
            apBufR[i].assign(static_cast<size_t>(apLenR[i]), 0.0f);
        }

        // Pre-allocate 4-tap stereo Hadamard Feedback Delay Network (mutually prime ms)
        const std::array<double, 4> fdnMsL = { 37.3, 53.9, 71.1, 97.7 };
        const std::array<double, 4> fdnMsR = { 39.1, 56.3, 74.3, 101.3 };
        for (size_t i = 0; i < 4; ++i)
        {
            fdnLenL[i] = std::max(64, static_cast<int>(sampleRate * fdnMsL[i] * 0.001));
            fdnLenR[i] = std::max(64, static_cast<int>(sampleRate * fdnMsR[i] * 0.001));
            fdnBufL[i].assign(static_cast<size_t>(fdnLenL[i]), 0.0f);
            fdnBufR[i].assign(static_cast<size_t>(fdnLenR[i]), 0.0f);
        }

        // Damping 1-pole LPF coefficient (~6.5 kHz)
        const double dampFreq = std::min(6500.0, sampleRate * 0.25);
        dampCoeff = static_cast<float>(1.0 - std::exp(-6.28318530717958647692 * dampFreq / sampleRate));

        reset();
    }

    void reset() noexcept
    {
        std::fill(liveL.begin(), liveL.end(), 0.0f);
        std::fill(liveR.begin(), liveR.end(), 0.0f);
        liveWritePos = 0;
        liveFilledSamples = 0;

        for (auto& g : grains)
            g.active = false;

        for (size_t i = 0; i < 2; ++i)
        {
            std::fill(apBufL[i].begin(), apBufL[i].end(), 0.0f);
            std::fill(apBufR[i].begin(), apBufR[i].end(), 0.0f);
            apIdxL[i] = 0;
            apIdxR[i] = 0;
        }

        for (size_t i = 0; i < 4; ++i)
        {
            std::fill(fdnBufL[i].begin(), fdnBufL[i].end(), 0.0f);
            std::fill(fdnBufR[i].begin(), fdnBufR[i].end(), 0.0f);
            fdnIdxL[i] = 0;
            fdnIdxR[i] = 0;
            fdnLpL[i] = 0.0f;
            fdnLpR[i] = 0.0f;
        }

        spawnCountdown = 0.0;
        scanPhase = 0.0;
        rngState = 0x5A17C0DEu;
        activeGrainCount = 0;
        playheadPositions.fill(-1.0f);
    }

    /**
     * Always call once per sample with the live track input so the rolling capture buffer
     * stays warm even when temporarily bypassed or switched between TRACK and SAMPLE.
     */
    void pushLiveInput(float inL, float inR) noexcept
    {
        if (liveBufferSize <= 0)
            return;

        liveL[static_cast<size_t>(liveWritePos)] = inL;
        liveR[static_cast<size_t>(liveWritePos)] = inR;
        liveWritePos = (liveWritePos + 1) % liveBufferSize;
        if (liveFilledSamples < liveBufferSize)
            ++liveFilledSamples;
    }

    void processSample(float inL,
                       float inR,
                       float& outL,
                       float& outR,
                       const SampleView& sampleView,
                       bool useSampleSource,
                       bool sampleGateActive,
                       double samplePitchRatio,
                       float textureMode,
                       float textureLength,
                       float textureDensity,
                       double barPhase,
                       double bpm,
                       float glitchMacro) noexcept
    {
        const float macro = std::clamp(glitchMacro, 0.0f, 1.0f);
        if (macro <= 1.0e-5f)
        {
            outL = inL;
            outR = inR;
            return;
        }

        const float mode = std::clamp(textureMode, 0.0f, 1.0f);
        const float length = std::clamp(textureLength, 0.0f, 1.0f);
        const float density = std::clamp(textureDensity, 0.0f, 1.0f);

        const bool usingSample = useSampleSource && sampleView.valid();
        const bool canSpawn = usingSample ? sampleGateActive : (liveFilledSamples > 256);

        // Advance slow scan LFO (0.06 Hz .. 0.35 Hz)
        const double scanFreqHz = 0.06 + 0.29 * (1.0 - static_cast<double>(mode) * 0.65);
        scanPhase += scanFreqHz / sampleRate;
        if (scanPhase >= 1.0)
            scanPhase -= 1.0;

        // Compute target grain duration in ms:
        // GLITCH (mode=0): 18..90 ms scaled by length
        // PAD    (mode=1): 160..880 ms scaled by length
        const double modeSq = static_cast<double>(mode) * static_cast<double>(mode);
        const double baseMs = 18.0 + 72.0 * static_cast<double>(length)
                            + modeSq * (180.0 + 620.0 * static_cast<double>(length));
        const int targetGrainLen = std::clamp(static_cast<int>(sampleRate * baseMs * 0.001),
                                              static_cast<int>(sampleRate * 0.012),
                                              static_cast<int>(sampleRate * 1.100));

        // Max concurrent grains: 2 (sparse) .. 24 (dense)
        const int maxActive = std::clamp(2 + static_cast<int>(std::round(density * static_cast<float>(kMaxGrains - 2))),
                                         2, kMaxGrains);

        // Spawn interval: rhythmic subdivisions in GLITCH mode, smooth overlap in PAD mode
        const double secPerBeat = 60.0 / std::clamp(bpm, 40.0, 240.0);
        const double rhythmicIntervalSamples = sampleRate * secPerBeat * (0.25 - 0.1875 * static_cast<double>(density));
        const double cloudIntervalSamples = static_cast<double>(targetGrainLen)
                                          / std::max(1.2, static_cast<double>(maxActive) * (0.35 + 0.45 * static_cast<double>(mode)));
        const double spawnInterval = std::max(64.0,
                                              rhythmicIntervalSamples * (1.0 - static_cast<double>(mode))
                                              + cloudIntervalSamples * static_cast<double>(mode));

        spawnCountdown -= 1.0;
        if (spawnCountdown <= 0.0 && canSpawn)
        {
            spawnGrain(sampleView, usingSample, samplePitchRatio, mode, length, density, barPhase, targetGrainLen, maxActive);
            // Slight organic jitter in HYBRID/PAD modes to avoid metallic comb-filtering
            const double jitter = 1.0 + (nextRandSigned() * 0.18 * static_cast<double>(mode));
            spawnCountdown = std::max(48.0, spawnInterval * jitter);
        }

        // Render active grains
        float grainSumL = 0.0f;
        float grainSumR = 0.0f;
        int currentActive = 0;

        const double srcSize = usingSample
            ? static_cast<double>(sampleView.numSamples)
            : static_cast<double>(liveBufferSize);

        for (auto& g : grains)
        {
            if (!g.active)
                continue;

            const float normAge = static_cast<float>(g.ageSamples) / static_cast<float>(std::max(1, g.lengthSamples));
            if (normAge >= 1.0f)
            {
                g.active = false;
                continue;
            }

            const float env = computeGrainWindow(normAge, g.envSharpness);

            float sL = 0.0f;
            float sR = 0.0f;
            if (usingSample)
            {
                readSampleInterpolated(sampleView, g.readPos, sL, sR);
            }
            else
            {
                readLiveInterpolated(g.readPos, sL, sR);
            }

            const float w = env * g.gain;
            grainSumL += sL * w * g.panL;
            grainSumR += sR * w * g.panR;

            g.readPos += g.readInc;
            if (usingSample)
            {
                if (g.readPos >= srcSize)
                    g.readPos -= srcSize;
                else if (g.readPos < 0.0)
                    g.readPos += srcSize;
            }
            else
            {
                if (g.readPos >= srcSize)
                    g.readPos -= srcSize;
                else if (g.readPos < 0.0)
                    g.readPos += srcSize;
            }

            ++g.ageSamples;
            ++currentActive;
        }

        activeGrainCount = currentActive;

        // Normalize grain cloud gain smoothly by sqrt(active) so density changes stay level-matched
        const float normScale = 1.0f / std::sqrt(std::max(1.0f, static_cast<float>(currentActive) * 0.45f));
        float texL = grainSumL * normScale;
        float texR = grainSumR * normScale;

        // Atmospheric Diffusion Network (2x Allpass + 4-tap Hadamard FDN)
        // Always tick the diffuser so its tail decays naturally even when input stops.
        // Feed it both the granular cloud and a touch of live input in PAD mode so short impulses bloom immediately.
        const float diffSend = mode * (0.25f + 0.75f * length);
        const float diffInL = texL * (0.65f + 0.35f * mode) + inL * (0.35f * mode * mode);
        const float diffInR = texR * (0.65f + 0.35f * mode) + inR * (0.35f * mode * mode);

        float diffL = 0.0f;
        float diffR = 0.0f;
        processDiffuser(diffInL, diffInR, diffL, diffR, mode, length);

        // Blend granular texture + atmospheric diffusion tail
        const float wetTexL = texL * (1.0f - 0.35f * diffSend) + diffL * (0.85f * diffSend);
        const float wetTexR = texR * (1.0f - 0.35f * diffSend) + diffR * (0.85f * diffSend);

        // Blend with dry signal scaled by GLITCH macro
        const float effBlend = std::clamp(macro * (0.55f + 0.45f * std::max(mode, density)), 0.0f, 1.0f);
        outL = inL * (1.0f - effBlend) + wetTexL * effBlend;
        outR = inR * (1.0f - effBlend) + wetTexR * effBlend;
    }

    /**
     * Call once per audio block to publish normalized grain playheads (0..1) for UI display.
     */
    void capturePlayheads(std::array<float, kNumTelemetryPlayheads>& dest,
                          const SampleView& sampleView,
                          bool useSampleSource) const noexcept
    {
        dest.fill(-1.0f);
        const bool usingSample = useSampleSource && sampleView.valid();
        const double denom = usingSample
            ? static_cast<double>(std::max(1, sampleView.numSamples))
            : static_cast<double>(std::max(1, liveBufferSize));

        int slot = 0;
        for (const auto& g : grains)
        {
            if (!g.active)
                continue;
            const double norm = std::fmod(g.readPos / denom, 1.0);
            dest[static_cast<size_t>(slot)] = static_cast<float>(norm < 0.0 ? norm + 1.0 : norm);
            ++slot;
            if (slot >= kNumTelemetryPlayheads)
                break;
        }
    }

    int getActiveGrainCount() const noexcept { return activeGrainCount; }

private:
    struct TextureGrain
    {
        bool active = false;
        double readPos = 0.0;
        double readInc = 1.0;
        int ageSamples = 0;
        int lengthSamples = 1024;
        float panL = 1.0f;
        float panR = 1.0f;
        float envSharpness = 0.5f; // 0 = pure Hann, 1 = sharp Tukey
        float gain = 1.0f;
    };

    float nextRandUnit() noexcept
    {
        rngState ^= rngState << 13;
        rngState ^= rngState >> 17;
        rngState ^= rngState << 5;
        return static_cast<float>(rngState & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
    }

    double nextRandSigned() noexcept
    {
        return static_cast<double>(nextRandUnit()) * 2.0 - 1.0;
    }

    static float computeGrainWindow(float t, float sharpness) noexcept
    {
        // Tukey window with alpha = 1.0 (pure Hann) at sharpness=0, down to alpha = 0.22 at sharpness=1
        const float alpha = std::clamp(1.0f - 0.78f * sharpness, 0.20f, 1.0f);
        const float halfAlpha = 0.5f * alpha;
        constexpr float kPi = 3.14159265358979323846f;

        if (t < halfAlpha)
            return 0.5f * (1.0f - std::cos(kPi * t / halfAlpha));
        if (t > 1.0f - halfAlpha)
            return 0.5f * (1.0f - std::cos(kPi * (1.0f - t) / halfAlpha));
        return 1.0f;
    }

    void spawnGrain(const SampleView& sampleView,
                    bool usingSample,
                    double samplePitchRatio,
                    float mode,
                    float length,
                    float density,
                    double barPhase,
                    int targetGrainLen,
                    int maxActive) noexcept
    {
        int activeNow = 0;
        int freeIdx = -1;
        for (int i = 0; i < kMaxGrains; ++i)
        {
            if (grains[static_cast<size_t>(i)].active)
                ++activeNow;
            else if (freeIdx < 0)
                freeIdx = i;
        }

        if (activeNow >= maxActive || freeIdx < 0)
            return;

        auto& g = grains[static_cast<size_t>(freeIdx)];
        g.active = true;
        g.ageSamples = 0;
        g.lengthSamples = targetGrainLen;

        // Sharp Tukey in GLITCH mode, pure Hann in PAD mode
        g.envSharpness = std::clamp(1.0f - mode * 1.25f, 0.0f, 1.0f);

        // Micro-detune shimmer in PAD mode (±14 cents), occasional octave/fifth glitch sparkle in GLITCH mode
        const double srRatio = usingSample ? (sampleView.sampleRate / sampleRate) : 1.0;
        const double shimmerCents = nextRandSigned() * (14.0 * static_cast<double>(mode) * static_cast<double>(mode));
        const double shimmerRatio = std::pow(2.0, shimmerCents / 1200.0);
        g.readInc = srRatio * std::clamp(samplePitchRatio, 0.25, 4.0) * shimmerRatio;

        // Position selection:
        // GLITCH mode: quantized rhythmic jumps tied to barPhase + random slice scatter
        // PAD mode: smooth triangle LFO scan across the buffer with gentle spray
        const double lfoTri = 1.0 - std::abs(2.0 * scanPhase - 1.0);
        const double rhythmicStep = std::floor(barPhase * 16.0) / 16.0;
        const double scatter = nextRandSigned() * (0.18 + 0.14 * static_cast<double>(density));

        if (usingSample)
        {
            const double sampleLen = static_cast<double>(sampleView.numSamples);
            const double glitchNorm = std::fmod(rhythmicStep + std::abs(scatter), 1.0);
            const double padNorm = std::clamp(0.08 + 0.80 * lfoTri + scatter * 0.35, 0.0, 0.95);
            const double normPos = glitchNorm * (1.0 - static_cast<double>(mode))
                                 + padNorm * static_cast<double>(mode);
            g.readPos = std::clamp(normPos * sampleLen, 0.0, std::max(0.0, sampleLen - 2.0));
        }
        else
        {
            // Read from recent history inside the rolling 4-second live capture buffer
            const double avail = static_cast<double>(std::max(512, std::min(liveFilledSamples, liveBufferSize - 256)));
            const double maxLookback = std::min(avail - 64.0, sampleRate * (0.12 + 2.4 * static_cast<double>(length)));
            const double glitchLookback = (0.04 + 0.55 * static_cast<double>(nextRandUnit())) * maxLookback;
            const double padLookback = (0.10 + 0.82 * lfoTri) * maxLookback;
            const double lookback = std::max(64.0,
                                             glitchLookback * (1.0 - static_cast<double>(mode))
                                             + padLookback * static_cast<double>(mode));
            double pos = static_cast<double>(liveWritePos) - lookback;
            while (pos < 0.0)
                pos += static_cast<double>(liveBufferSize);
            g.readPos = pos;
        }

        // Stereo spray increases with mode and density
        const float pan = static_cast<float>(nextRandSigned()) * (0.25f + 0.65f * std::max(mode, density * 0.7f));
        const float angle = (pan * 0.5f + 0.5f) * 1.5707963267948966f;
        g.panL = std::cos(angle) * 1.41421356f;
        g.panR = std::sin(angle) * 1.41421356f;
        g.gain = 0.85f + 0.15f * nextRandUnit();
    }

    void readSampleInterpolated(const SampleView& sv, double pos, float& l, float& r) const noexcept
    {
        const int n = sv.numSamples;
        int i0 = static_cast<int>(pos);
        if (i0 < 0)
            i0 = 0;
        else if (i0 >= n)
            i0 %= n;
        const int i1 = (i0 + 1 < n) ? (i0 + 1) : 0;
        const float frac = static_cast<float>(pos - std::floor(pos));
        l = sv.left[i0] + frac * (sv.left[i1] - sv.left[i0]);
        r = sv.right[i0] + frac * (sv.right[i1] - sv.right[i0]);
    }

    void readLiveInterpolated(double pos, float& l, float& r) const noexcept
    {
        int i0 = static_cast<int>(pos) % liveBufferSize;
        if (i0 < 0)
            i0 += liveBufferSize;
        const int i1 = (i0 + 1) % liveBufferSize;
        const float frac = static_cast<float>(pos - std::floor(pos));
        l = liveL[static_cast<size_t>(i0)] + frac * (liveL[static_cast<size_t>(i1)] - liveL[static_cast<size_t>(i0)]);
        r = liveR[static_cast<size_t>(i0)] + frac * (liveR[static_cast<size_t>(i1)] - liveR[static_cast<size_t>(i0)]);
    }

    void processDiffuser(float inL, float inR, float& outL, float& outR, float mode, float length) noexcept
    {
        // 1. Two series Schroeder allpass filters per channel
        const float apGain = 0.52f * mode;
        float xL = inL;
        float xR = inR;

        for (size_t i = 0; i < 2; ++i)
        {
            const float dL = apBufL[i][static_cast<size_t>(apIdxL[i])];
            const float wL = xL + apGain * dL;
            apBufL[i][static_cast<size_t>(apIdxL[i])] = wL;
            xL = dL - apGain * wL;
            if (++apIdxL[i] >= apLenL[i])
                apIdxL[i] = 0;

            const float dR = apBufR[i][static_cast<size_t>(apIdxR[i])];
            const float wR = xR + apGain * dR;
            apBufR[i][static_cast<size_t>(apIdxR[i])] = wR;
            xR = dR - apGain * wR;
            if (++apIdxR[i] >= apLenR[i])
                apIdxR[i] = 0;
        }

        // 2. 4-tap Hadamard FDN with 1-pole LP damping
        // Feedback scales from ~0.05 in GLITCH mode up to 0.945 in long PAD mode
        const float fb = std::clamp(0.05f + mode * (0.50f + 0.415f * length), 0.0f, 0.955f);

        std::array<float, 4> tapL{};
        std::array<float, 4> tapR{};
        for (size_t i = 0; i < 4; ++i)
        {
            const float rawL = fdnBufL[i][static_cast<size_t>(fdnIdxL[i])];
            const float rawR = fdnBufR[i][static_cast<size_t>(fdnIdxR[i])];
            fdnLpL[i] += dampCoeff * (rawL - fdnLpL[i]);
            fdnLpR[i] += dampCoeff * (rawR - fdnLpR[i]);
            tapL[i] = fdnLpL[i];
            tapR[i] = fdnLpR[i];
        }

        // Normalized 4x4 Hadamard matrix (factor 0.5)
        const std::array<float, 4> mixL = {
            0.5f * (tapL[0] + tapL[1] + tapL[2] + tapL[3]),
            0.5f * (tapL[0] - tapL[1] + tapL[2] - tapL[3]),
            0.5f * (tapL[0] + tapL[1] - tapL[2] - tapL[3]),
            0.5f * (tapL[0] - tapL[1] - tapL[2] + tapL[3])
        };
        const std::array<float, 4> mixR = {
            0.5f * (tapR[0] + tapR[1] + tapR[2] + tapR[3]),
            0.5f * (tapR[0] - tapR[1] + tapR[2] - tapR[3]),
            0.5f * (tapR[0] + tapR[1] - tapR[2] - tapR[3]),
            0.5f * (tapR[0] - tapR[1] - tapR[2] + tapR[3])
        };

        for (size_t i = 0; i < 4; ++i)
        {
            // Flush denormals and inject input across taps
            const float injectL = xL * 0.5f;
            const float injectR = xR * 0.5f;
            float nextL = injectL + mixL[i] * fb;
            float nextR = injectR + mixR[i] * fb;
            if (std::fabs(nextL) < 1.0e-20f) nextL = 0.0f;
            if (std::fabs(nextR) < 1.0e-20f) nextR = 0.0f;

            fdnBufL[i][static_cast<size_t>(fdnIdxL[i])] = nextL;
            fdnBufR[i][static_cast<size_t>(fdnIdxR[i])] = nextR;
            if (++fdnIdxL[i] >= fdnLenL[i]) fdnIdxL[i] = 0;
            if (++fdnIdxR[i] >= fdnLenR[i]) fdnIdxR[i] = 0;
        }

        outL = 0.5f * (tapL[0] + tapL[1] + tapL[2] + tapL[3]);
        outR = 0.5f * (tapR[0] + tapR[1] + tapR[2] + tapR[3]);
    }

    double sampleRate = 48000.0;

    int liveBufferSize = 0;
    std::vector<float> liveL;
    std::vector<float> liveR;
    int liveWritePos = 0;
    int liveFilledSamples = 0;

    std::array<TextureGrain, kMaxGrains> grains{};

    std::array<std::vector<float>, 2> apBufL{};
    std::array<std::vector<float>, 2> apBufR{};
    std::array<int, 2> apLenL{ 64, 64 };
    std::array<int, 2> apLenR{ 64, 64 };
    std::array<int, 2> apIdxL{ 0, 0 };
    std::array<int, 2> apIdxR{ 0, 0 };

    std::array<std::vector<float>, 4> fdnBufL{};
    std::array<std::vector<float>, 4> fdnBufR{};
    std::array<int, 4> fdnLenL{ 128, 128, 128, 128 };
    std::array<int, 4> fdnLenR{ 128, 128, 128, 128 };
    std::array<int, 4> fdnIdxL{ 0, 0, 0, 0 };
    std::array<int, 4> fdnIdxR{ 0, 0, 0, 0 };
    std::array<float, 4> fdnLpL{ 0.0f, 0.0f, 0.0f, 0.0f };
    std::array<float, 4> fdnLpR{ 0.0f, 0.0f, 0.0f, 0.0f };
    float dampCoeff = 0.4f;

    double spawnCountdown = 0.0;
    double scanPhase = 0.0;
    uint32_t rngState = 0x5A17C0DEu;
    int activeGrainCount = 0;
    std::array<float, kNumTelemetryPlayheads> playheadPositions{};
};

} // namespace glitchfx::dsp
