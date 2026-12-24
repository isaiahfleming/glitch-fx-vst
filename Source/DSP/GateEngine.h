#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace glitchfx::dsp
{

/**
 * 16-step rhythmic gate pattern.
 * Each step has a normalized priority/threshold in [0, 1].
 * Sweeping GATE (scaled by GLITCH macro) from 0% to 100%:
 *  - 0%  -> all 16 steps fully open (gain = 1.0)
 *  - mid -> steps whose threshold < effectiveGate smoothly drop out
 *  - 100% -> all 16 steps fully muted (gain = 0.0)
 */
struct GatePattern
{
    static constexpr int kNumSteps = 16;
    std::array<float, kNumSteps> stepThreshold{};

    static GatePattern makeDefault() noexcept
    {
        GatePattern p;
        // Classic EDM trance-gate priority curve: off-beats & fills drop out first,
        // downbeats drop out last before full mute.
        static constexpr float kDefaults[kNumSteps] = {
            0.90f, 0.18f, 0.55f, 0.25f,
            0.85f, 0.12f, 0.48f, 0.30f,
            0.88f, 0.20f, 0.52f, 0.15f,
            0.82f, 0.28f, 0.42f, 0.08f
        };
        for (int i = 0; i < kNumSteps; ++i)
            p.stepThreshold[static_cast<size_t>(i)] = kDefaults[i];
        return p;
    }

    // Helper for UI & DSP consistency: returns target open gain [0..1] for a step
    static float computeStepGain(float threshold, float effectiveGate) noexcept
    {
        const float g = std::clamp(effectiveGate, 0.0f, 1.0f);
        if (g <= 0.001f)
            return 1.0f;
        if (g >= 0.999f)
            return 0.0f;

        // Steps drop out cleanly over a narrow transition window around their threshold,
        // while keeping full-on at 0 and full-mute guaranteed at 1.
        const float softWidth = 0.08f;
        // Shift threshold slightly inside (0.04 .. 0.96) so endpoints are guaranteed exact
        const float t = 0.04f + 0.92f * std::clamp(threshold, 0.0f, 1.0f);
        if (g >= t + softWidth)
            return 0.0f;
        if (g <= t - softWidth)
            return 1.0f;

        const float frac = (g - (t - softWidth)) / (2.0f * softWidth);
        return 1.0f - std::clamp(frac, 0.0f, 1.0f);
    }
};

/**
 * 16-step rhythmic dropout gate with click-free attack/release smoothing (3 ms).
 * Zero heap allocations.
 */
class GateEngine
{
public:
    void prepare(double newSampleRate) noexcept
    {
        sampleRate = (newSampleRate > 1.0) ? newSampleRate : 44100.0;
        // 3 ms attack / 4 ms release smoothing for crisp, click-free EDM gating
        attackCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, static_cast<float>(sampleRate * 0.003)));
        releaseCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, static_cast<float>(sampleRate * 0.004)));
        reset();
    }

    void reset() noexcept
    {
        currentGain = 1.0f;
        currentStep = 0;
    }

    void processSample(float inL, float inR,
                       float& outL, float& outR,
                       int stepIndex,
                       const GatePattern& pattern,
                       float gateAmount,
                       float glitchMacro) noexcept
    {
        const int idx = std::clamp(stepIndex, 0, GatePattern::kNumSteps - 1);
        const float effectiveGate = std::clamp(gateAmount, 0.0f, 1.0f) * std::clamp(glitchMacro, 0.0f, 1.0f);

        const float targetGain = GatePattern::computeStepGain(
            pattern.stepThreshold[static_cast<size_t>(idx)], effectiveGate);

        const float coeff = (targetGain < currentGain) ? releaseCoeff : attackCoeff;
        currentGain += coeff * (targetGain - currentGain);

        // Snap tiny residuals to exact 0.0 / 1.0 for clean silence and bypass
        if (targetGain <= 1.0e-6f && currentGain < 1.0e-5f)
            currentGain = 0.0f;
        else if (targetGain >= (1.0f - 1.0e-6f) && (1.0f - currentGain) < 1.0e-5f)
            currentGain = 1.0f;

        outL = inL * currentGain;
        outR = inR * currentGain;
        currentStep = idx;
    }

    float getCurrentGain() const noexcept { return currentGain; }
    int getCurrentStep() const noexcept { return currentStep; }

private:
    double sampleRate = 44100.0;
    float attackCoeff = 0.01f;
    float releaseCoeff = 0.008f;
    float currentGain = 1.0f;
    int currentStep = 0;
};

} // namespace glitchfx::dsp
