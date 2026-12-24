#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace glitchfx::dsp
{

/**
 * Pattern data for up to 32 slices.
 * For any active slice count N in {2, 4, 8, 16, 32}, index i reads
 * sourceSlice[i] % N, and repeats/freezes the slice micro-loop if frozen[i] is set.
 */
struct SlicePattern
{
    static constexpr int kMaxSlices = 32;
    std::array<uint8_t, kMaxSlices> sourceSlice{};
    std::array<uint8_t, kMaxSlices> frozen{};

    static SlicePattern makeDefault() noexcept
    {
        SlicePattern p;
        // Musical EDM reorder + subtle freeze pattern
        static constexpr uint8_t kOrder[kMaxSlices] = {
            0, 1, 0, 3, 4, 5, 4, 2,
            8, 9, 8, 11, 12, 13, 14, 15,
            16, 17, 16, 19, 20, 18, 22, 23,
            24, 25, 24, 27, 28, 29, 30, 31
        };
        static constexpr uint8_t kFreeze[kMaxSlices] = {
            0, 0, 1, 0, 0, 0, 0, 1,
            0, 0, 1, 0, 0, 0, 1, 0,
            0, 0, 1, 0, 0, 0, 0, 1,
            0, 0, 0, 1, 0, 0, 1, 1
        };
        for (int i = 0; i < kMaxSlices; ++i)
        {
            p.sourceSlice[static_cast<size_t>(i)] = kOrder[i];
            p.frozen[static_cast<size_t>(i)] = kFreeze[i];
        }
        return p;
    }
};

/**
 * Rolling stereo bar-slicing engine supporting 2, 4, 8, 16, or 32 equal slices.
 * Reorders and freezes slices with cosine boundary crossfades to avoid clicks.
 * Zero heap allocations in processSample().
 */
class SliceEngine
{
public:
    static constexpr double kMaxBufferSeconds = 8.0;

    void prepare(double newSampleRate)
    {
        sampleRate = (newSampleRate > 1.0) ? newSampleRate : 44100.0;
        const size_t capacity = static_cast<size_t>(std::ceil(sampleRate * kMaxBufferSeconds)) + 64;
        bufferL.assign(capacity, 0.0f);
        bufferR.assign(capacity, 0.0f);
        bufferSize = capacity;
        reset();
    }

    void reset() noexcept
    {
        std::fill(bufferL.begin(), bufferL.end(), 0.0f);
        std::fill(bufferR.begin(), bufferR.end(), 0.0f);
        writePos = 0;
        totalWritten = 0;
        lastSliceIdx = -1;
        lastTargetDelay = 0.0;
        prevReadPos = 0.0;
        currReadPos = 0.0;
        crossfadePos = 1.0f;
        crossfadeSamples = std::max(16.0f, static_cast<float>(sampleRate * 0.004));
        freezeLoopSamples = std::max(64.0, sampleRate * 0.035);
        macroSmooth = 0.0f;
        currentSliceIndex = 0;
        currentSourceSlice = 0;
        currentFrozen = false;
    }

    void processSample(float inL, float inR,
                       float& outL, float& outR,
                       double barPhase,
                       double windowSamples,
                       int numSlices,
                       const SlicePattern& pattern,
                       float glitchMacro) noexcept
    {
        if (bufferSize < 64)
        {
            outL = inL;
            outR = inR;
            return;
        }

        // Write incoming audio continuously into rolling buffer
        bufferL[writePos] = inL;
        bufferR[writePos] = inR;
        if (totalWritten < bufferSize)
            ++totalWritten;

        // Clamp active window safely to ring buffer capacity
        const double maxWin = static_cast<double>(bufferSize - 16);
        const double winLen = std::clamp(windowSamples, 128.0, maxWin);
        const int slices = std::clamp(numSlices, 2, SlicePattern::kMaxSlices);
        const double sliceLen = winLen / static_cast<double>(slices);

        // Determine current timeline slice and phase within it
        const double clampedPhase = std::clamp(barPhase, 0.0, 0.9999999);
        const double sliceFloat = clampedPhase * static_cast<double>(slices);
        const int activeIdx = std::clamp(static_cast<int>(std::floor(sliceFloat)), 0, slices - 1);
        const double phaseInSlice = sliceFloat - std::floor(sliceFloat);

        const int mappedSource = static_cast<int>(pattern.sourceSlice[static_cast<size_t>(activeIdx)]) % slices;
        const bool isFrozen = (pattern.frozen[static_cast<size_t>(activeIdx)] != 0);

        // Smooth macro engage to avoid abrupt jumps when twisting GLITCH knob
        const float smoothCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, static_cast<float>(sampleRate * 0.005)));
        macroSmooth += smoothCoeff * (std::clamp(glitchMacro, 0.0f, 1.0f) - macroSmooth);

        // Compute desired read position (distance behind writePos)
        double effectivePhaseInSlice = phaseInSlice;
        if (isFrozen)
        {
            const double sliceSampleOffset = phaseInSlice * sliceLen;
            const double freezePeriod = std::clamp(std::min(sliceLen * 0.35, freezeLoopSamples), 64.0, std::max(64.0, sliceLen));
            const double wrapped = std::fmod(sliceSampleOffset, freezePeriod);
            effectivePhaseInSlice = wrapped / sliceLen;
        }

        int sliceBackDistance = activeIdx - mappedSource;
        if (sliceBackDistance < 0)
            sliceBackDistance += slices;

        double targetDelay = static_cast<double>(sliceBackDistance) * sliceLen;
        if (isFrozen)
        {
            const double sliceSampleOffset = phaseInSlice * sliceLen;
            targetDelay += sliceSampleOffset - (effectivePhaseInSlice * sliceLen);
        }

        // Prevent reading unwritten initial zeros before the rolling buffer has filled
        const double availableHistory = (totalWritten > 1) ? static_cast<double>(totalWritten - 1) : 0.0;
        const bool haveFullSlice = (availableHistory >= targetDelay + 32.0);
        targetDelay = std::clamp(targetDelay, 0.0, std::min(maxWin - 2.0, availableHistory));

        double targetRead = static_cast<double>(writePos) - targetDelay;
        if (targetRead < 0.0)
            targetRead += static_cast<double>(bufferSize);

        // Trigger crossfade when switching slice indices or when frozen micro-loop wraps
        const bool sliceChanged = (activeIdx != lastSliceIdx);
        const bool freezeWrapped = isFrozen && (std::fabs(targetDelay - lastTargetDelay) > sliceLen * 0.08);
        if (sliceChanged || freezeWrapped)
        {
            prevReadPos = currReadPos;
            crossfadePos = 0.0f;
            lastSliceIdx = activeIdx;
        }
        lastTargetDelay = targetDelay;
        currReadPos = targetRead;

        // Read interpolated stereo samples from ring buffer
        float slicedL = 0.0f;
        float slicedR = 0.0f;
        readLinear(currReadPos, slicedL, slicedR);

        if (crossfadePos < 1.0f)
        {
            float prevL = 0.0f;
            float prevR = 0.0f;
            readLinear(prevReadPos, prevL, prevR);

            const float x = std::clamp(crossfadePos, 0.0f, 1.0f);
            const float fadeIn = 0.5f * (1.0f - std::cos(3.14159265359f * x));
            const float fadeOut = 1.0f - fadeIn;
            slicedL = prevL * fadeOut + slicedL * fadeIn;
            slicedR = prevR * fadeOut + slicedR * fadeIn;

            crossfadePos += 1.0f / crossfadeSamples;
            if (crossfadePos > 1.0f)
                crossfadePos = 1.0f;

            prevReadPos += 1.0;
            if (prevReadPos >= static_cast<double>(bufferSize))
                prevReadPos -= static_cast<double>(bufferSize);
        }

        const bool isIdentity = (mappedSource == activeIdx) && !isFrozen;
        const float activeMix = (isIdentity || !haveFullSlice) ? 0.0f : macroSmooth;
        outL = inL * (1.0f - activeMix) + slicedL * activeMix;
        outR = inR * (1.0f - activeMix) + slicedR * activeMix;

        currentSliceIndex = activeIdx;
        currentSourceSlice = mappedSource;
        currentFrozen = isFrozen;

        if (++writePos >= bufferSize)
            writePos = 0;
    }

    int getCurrentSliceIndex() const noexcept { return currentSliceIndex; }
    int getCurrentSourceSlice() const noexcept { return currentSourceSlice; }
    bool isCurrentSliceFrozen() const noexcept { return currentFrozen; }

private:
    void readLinear(double pos, float& l, float& r) const noexcept
    {
        double wrapped = pos;
        const double sz = static_cast<double>(bufferSize);
        while (wrapped < 0.0)
            wrapped += sz;
        while (wrapped >= sz)
            wrapped -= sz;

        const size_t i0 = static_cast<size_t>(wrapped) % bufferSize;
        const size_t i1 = (i0 + 1) % bufferSize;
        const float frac = static_cast<float>(wrapped - std::floor(wrapped));

        l = bufferL[i0] + frac * (bufferL[i1] - bufferL[i0]);
        r = bufferR[i0] + frac * (bufferR[i1] - bufferR[i0]);
    }

    double sampleRate = 44100.0;
    std::vector<float> bufferL;
    std::vector<float> bufferR;
    size_t bufferSize = 0;
    size_t writePos = 0;
    size_t totalWritten = 0;

    int lastSliceIdx = -1;
    double lastTargetDelay = 0.0;
    double prevReadPos = 0.0;
    double currReadPos = 0.0;
    float crossfadePos = 1.0f;
    float crossfadeSamples = 176.0f;
    double freezeLoopSamples = 1540.0;
    float macroSmooth = 0.0f;

    int currentSliceIndex = 0;
    int currentSourceSlice = 0;
    bool currentFrozen = false;
};

} // namespace glitchfx::dsp
