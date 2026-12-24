#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace glitchfx::dsp
{

/**
 * Tempo-synced stereo buffer repeat / stutter engine.
 * Repeats lengths from 1/64 to 1/4 note when synced (or 15..500 ms free),
 * with click-free raised-cosine micro-fade envelopes at repeat loop edges
 * and engage transitions. Periodically recaptures fresh live audio on beat
 * boundaries so it always repeats current musical content instead of stalling
 * on silence. Zero heap allocations in processSample().
 */
class StutterEngine
{
public:
    static constexpr double kMaxCaptureSeconds = 2.0;

    void prepare(double newSampleRate)
    {
        sampleRate = (newSampleRate > 1.0) ? newSampleRate : 44100.0;
        const size_t cap = static_cast<size_t>(std::ceil(sampleRate * kMaxCaptureSeconds)) + 64;
        ringL.assign(cap, 0.0f);
        ringR.assign(cap, 0.0f);
        captureL.assign(cap, 0.0f);
        captureR.assign(cap, 0.0f);
        bufferSize = cap;
        reset();
    }

    void reset() noexcept
    {
        std::fill(ringL.begin(), ringL.end(), 0.0f);
        std::fill(ringR.begin(), ringR.end(), 0.0f);
        std::fill(captureL.begin(), captureL.end(), 0.0f);
        std::fill(captureR.begin(), captureR.end(), 0.0f);
        ringWritePos = 0;
        totalWritten = 0;
        captureLength = 2048;
        playPos = 0.0;
        samplesSinceCapture = 0;
        isStuttering = false;
        engageEnv = 0.0f;
        smoothedLen = 2048.0;
        lastBeatIndex = -1;
    }

    void processSample(float inL, float inR,
                       float& outL, float& outR,
                       double stutterLengthSamples,
                       double barPhase,
                       float glitchMacro) noexcept
    {
        if (bufferSize < 128)
        {
            outL = inL;
            outR = inR;
            return;
        }

        // Always record live stream into continuous history ring
        ringL[ringWritePos] = inL;
        ringR[ringWritePos] = inR;
        if (totalWritten < bufferSize)
            ++totalWritten;

        const double maxLen = static_cast<double>(bufferSize - 32);
        const double targetLen = std::clamp(stutterLengthSamples, 32.0, maxLen);

        // Smooth length slightly for free-mode sweeping without zipper clicks
        const double lenSmoothCoeff = 1.0 - std::exp(-1.0 / std::max(1.0, sampleRate * 0.015));
        smoothedLen += lenSmoothCoeff * (targetLen - smoothedLen);

        const float macro = std::clamp(glitchMacro, 0.0f, 1.0f);
        const size_t desiredLen = static_cast<size_t>(std::clamp(std::llround(smoothedLen), 32LL, static_cast<long long>(bufferSize - 32)));
        const bool bufferPrimed = (totalWritten >= desiredLen + 16);

        // Musical stutter scheduling inside each beat [0..3]:
        // At macro=0: off. As macro increases, stutters occupy a larger tail slice
        // of each beat, and recapture fresh audio at each beat boundary so chords
        // and drums stay alive even at GLITCH = 100%.
        const double beatPos = barPhase * 4.0;
        const int beatIndex = static_cast<int>(std::floor(beatPos)) & 3;
        const double beatFrac = beatPos - std::floor(beatPos);
        const bool newBeat = (beatIndex != lastBeatIndex);
        lastBeatIndex = beatIndex;

        const bool wantStutter = bufferPrimed && (macro > 0.02f) && (beatFrac >= (1.0 - static_cast<double>(macro)));

        // Recapture on initial engage, on each new beat boundary, or after 4 repeats max
        const size_t maxHoldSamples = std::max(desiredLen * 4, static_cast<size_t>(sampleRate * 0.45));
        const bool needRecapture = wantStutter && (!isStuttering || newBeat || samplesSinceCapture >= maxHoldSamples);

        if (needRecapture)
        {
            captureLength = desiredLen;
            const size_t readStart = (ringWritePos + bufferSize - desiredLen) % bufferSize;
            for (size_t i = 0; i < desiredLen; ++i)
            {
                const size_t idx = (readStart + i) % bufferSize;
                captureL[i] = ringL[idx];
                captureR[i] = ringR[idx];
            }
            playPos = 0.0;
            samplesSinceCapture = 0;
            isStuttering = true;
        }
        else if (!wantStutter && isStuttering)
        {
            isStuttering = false;
        }

        const size_t activeLen = std::clamp(
            desiredLen,
            static_cast<size_t>(32),
            captureLength > 32 ? captureLength : static_cast<size_t>(32));

        // Micro-fade at repeat loop wrap boundaries (1.5 ms or 15% of loop length)
        const double fadeSamples = std::min(sampleRate * 0.0015, static_cast<double>(activeLen) * 0.15);
        float loopEnv = 1.0f;
        if (fadeSamples > 1.0)
        {
            if (playPos < fadeSamples)
            {
                const float x = static_cast<float>(playPos / fadeSamples);
                loopEnv = 0.5f * (1.0f - std::cos(3.14159265359f * x));
            }
            else if (playPos > static_cast<double>(activeLen) - fadeSamples)
            {
                const float x = static_cast<float>((static_cast<double>(activeLen) - playPos) / fadeSamples);
                loopEnv = 0.5f * (1.0f - std::cos(3.14159265359f * std::clamp(x, 0.0f, 1.0f)));
            }
        }

        const size_t i0 = static_cast<size_t>(playPos) % activeLen;
        const size_t i1 = (i0 + 1) % activeLen;
        const float frac = static_cast<float>(playPos - std::floor(playPos));
        const float stutL = (captureL[i0] + frac * (captureL[i1] - captureL[i0])) * loopEnv;
        const float stutR = (captureR[i0] + frac * (captureR[i1] - captureR[i0])) * loopEnv;

        playPos += 1.0;
        if (playPos >= static_cast<double>(activeLen))
            playPos -= static_cast<double>(activeLen);
        ++samplesSinceCapture;

        // Smooth engage/disengage crossfade envelope (2 ms)
        const float targetEnv = isStuttering ? macro : 0.0f;
        const float envCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, static_cast<float>(sampleRate * 0.002)));
        engageEnv += envCoeff * (targetEnv - engageEnv);

        outL = inL * (1.0f - engageEnv) + stutL * engageEnv;
        outR = inR * (1.0f - engageEnv) + stutR * engageEnv;

        if (++ringWritePos >= bufferSize)
            ringWritePos = 0;
    }

    bool isActive() const noexcept { return engageEnv > 0.05f; }

private:
    double sampleRate = 44100.0;
    std::vector<float> ringL;
    std::vector<float> ringR;
    std::vector<float> captureL;
    std::vector<float> captureR;
    size_t bufferSize = 0;
    size_t ringWritePos = 0;
    size_t totalWritten = 0;
    size_t captureLength = 2048;
    double playPos = 0.0;
    size_t samplesSinceCapture = 0;
    bool isStuttering = false;
    float engageEnv = 0.0f;
    double smoothedLen = 2048.0;
    int lastBeatIndex = -1;
};

} // namespace glitchfx::dsp
