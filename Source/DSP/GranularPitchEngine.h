#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace glitchfx::dsp
{

/**
 * Lightweight RBJ biquad filter (no heap allocation, explicit denormal flush).
 */
struct Biquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
    float a1 = 0.0f, a2 = 0.0f;
    float z1 = 0.0f, z2 = 0.0f;

    void reset() noexcept { z1 = 0.0f; z2 = 0.0f; }

    void setBandPass(double sampleRate, double freqHz, double q) noexcept
    {
        const double nyquist = sampleRate * 0.45;
        const double fc = std::clamp(freqHz, 30.0, nyquist);
        const double w0 = 2.0 * 3.14159265358979323846 * fc / sampleRate;
        const double cosw = std::cos(w0);
        const double sinw = std::sin(w0);
        const double alpha = sinw / (2.0 * std::max(0.25, q));
        const double a0 = 1.0 + alpha;
        const double invA0 = 1.0 / a0;

        b0 = static_cast<float>(alpha * invA0);
        b1 = 0.0f;
        b2 = static_cast<float>(-alpha * invA0);
        a1 = static_cast<float>((-2.0 * cosw) * invA0);
        a2 = static_cast<float>((1.0 - alpha) * invA0);
    }

    void setPeakingEQ(double sampleRate, double freqHz, double q, double gainDb) noexcept
    {
        if (std::fabs(gainDb) < 0.02)
        {
            b0 = 1.0f; b1 = 0.0f; b2 = 0.0f;
            a1 = 0.0f; a2 = 0.0f;
            return;
        }
        const double nyquist = sampleRate * 0.45;
        const double fc = std::clamp(freqHz, 30.0, nyquist);
        const double A = std::pow(10.0, gainDb / 40.0);
        const double w0 = 2.0 * 3.14159265358979323846 * fc / sampleRate;
        const double cosw = std::cos(w0);
        const double sinw = std::sin(w0);
        const double alpha = sinw / (2.0 * std::max(0.25, q));
        const double a0 = 1.0 + alpha / A;
        const double invA0 = 1.0 / a0;

        b0 = static_cast<float>((1.0 + alpha * A) * invA0);
        b1 = static_cast<float>((-2.0 * cosw) * invA0);
        b2 = static_cast<float>((1.0 - alpha * A) * invA0);
        a1 = static_cast<float>((-2.0 * cosw) * invA0);
        a2 = static_cast<float>((1.0 - alpha / A) * invA0);
    }

    inline float process(float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        if (std::fabs(z1) < 1.0e-20f) z1 = 0.0f;
        if (std::fabs(z2) < 1.0e-20f) z2 = 0.0f;
        return y;
    }
};

/**
 * Multi-grain stereo pitch shifter (-12 to +12 semitones) with:
 *  - DENSITY control (0..100%) scaling grain spawn rate, overlap, and size
 *  - Real-time zero-latency Formant Preservation via a 12-band log-spaced
 *    envelope-transfer filterbank driving a phase-transparent peaking EQ cascade.
 *    When pitch == 0 semitones, all EQ gains converge to 0 dB (identity bypass).
 *  - Zero heap allocations on the audio thread.
 */
class GranularPitchEngine
{
public:
    static constexpr int kMaxGrains = 16;
    static constexpr int kFormantBands = 12;
    static constexpr int kControlInterval = 32;
    static constexpr double kMaxBufferSeconds = 1.25;

    void prepare(double newSampleRate)
    {
        sampleRate = (newSampleRate > 1.0) ? newSampleRate : 44100.0;
        bufferSize = static_cast<size_t>(std::ceil(sampleRate * kMaxBufferSeconds)) + 64;
        ringL.assign(bufferSize, 0.0f);
        ringR.assign(bufferSize, 0.0f);

        // Initialize 12 log-spaced formant bands (100 Hz .. 10 kHz)
        constexpr double fMin = 100.0;
        constexpr double fMax = 10000.0;
        constexpr double qBand = 1.65;
        for (int k = 0; k < kFormantBands; ++k)
        {
            const double t = static_cast<double>(k) / static_cast<double>(kFormantBands - 1);
            bandFreqs[static_cast<size_t>(k)] = fMin * std::pow(fMax / fMin, t);
            refBank[static_cast<size_t>(k)].setBandPass(sampleRate, bandFreqs[static_cast<size_t>(k)], qBand);
            shiftBank[static_cast<size_t>(k)].setBandPass(sampleRate, bandFreqs[static_cast<size_t>(k)], qBand);
            eqBankL[static_cast<size_t>(k)].setPeakingEQ(sampleRate, bandFreqs[static_cast<size_t>(k)], qBand, 0.0);
            eqBankR[static_cast<size_t>(k)].setPeakingEQ(sampleRate, bandFreqs[static_cast<size_t>(k)], qBand, 0.0);
        }

        // Smooth RMS envelope followers (~6 ms attack, ~28 ms release)
        envAttack = 1.0f - std::exp(-1.0f / std::max(1.0f, static_cast<float>(sampleRate * 0.006)));
        envRelease = 1.0f - std::exp(-1.0f / std::max(1.0f, static_cast<float>(sampleRate * 0.028)));

        reset();
    }

    void reset() noexcept
    {
        std::fill(ringL.begin(), ringL.end(), 0.0f);
        std::fill(ringR.begin(), ringR.end(), 0.0f);
        writePos = 0;
        samplesUntilSpawn = 0.0;
        spawnCounter = 0;
        controlCounter = 0;

        for (auto& g : grains)
            g = Grain{};

        for (int k = 0; k < kFormantBands; ++k)
        {
            const size_t idx = static_cast<size_t>(k);
            refBank[idx].reset();
            shiftBank[idx].reset();
            eqBankL[idx].reset();
            eqBankR[idx].reset();
            eqBankL[idx].setPeakingEQ(sampleRate, bandFreqs[idx], 1.65, 0.0);
            eqBankR[idx].setPeakingEQ(sampleRate, bandFreqs[idx], 1.65, 0.0);
            envRefSq[idx] = 0.0f;
            envShiftSq[idx] = 0.0f;
            bandGainDb[idx] = 0.0f;
        }

        wetSmooth = 0.0f;
        pitchSmooth = 0.0f;
        makeupSmooth = 1.0f;
    }

    void processSample(float inL, float inR,
                       float& outL, float& outR,
                       float pitchSemitones,
                       float densityNorm,
                       float glitchMacro) noexcept
    {
        if (bufferSize < 128)
        {
            outL = inL;
            outR = inR;
            return;
        }

        // Write incoming signal to grain ring buffer
        ringL[writePos] = inL;
        ringR[writePos] = inR;

        const float macro = std::clamp(glitchMacro, 0.0f, 1.0f);
        const float density = std::clamp(densityNorm, 0.0f, 1.0f);
        const float targetPitch = std::clamp(pitchSemitones, -12.0f, 12.0f) * macro;

        // Smooth pitch & wet blend
        const float paramCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, static_cast<float>(sampleRate * 0.010)));
        pitchSmooth += paramCoeff * (targetPitch - pitchSmooth);

        const float pitchFactor = std::min(1.0f, std::fabs(pitchSemitones) / 12.0f);
        // When GLITCH=0 -> wet=0 (transparent bypass).
        // When GLITCH=1 and pitch!=0 -> ramps smoothly to full granular shift.
        // Even at pitch=0, density adds subtle granular chop/texture when GLITCH>0.
        const float targetWet = (macro <= 0.001f)
            ? 0.0f
            : std::clamp(macro * (0.30f + 0.70f * std::max(pitchFactor * 1.5f, density)), 0.0f, 1.0f);
        wetSmooth += paramCoeff * (targetWet - wetSmooth);

        const double ratio = std::pow(2.0, static_cast<double>(pitchSmooth) / 12.0);

        // Density controls grain duration & spawn interval:
        //   Sparse (0%):  ~52 ms grains every ~95 ms (audible rhythmic droplets)
        //   Medium (50%): ~75 ms grains every ~26 ms (smooth musical overlap)
        //   Dense (100%): ~115 ms grains every ~11 ms (thick lush cloud)
        const double grainDurMs = 52.0 + 63.0 * static_cast<double>(density);
        const double spawnIntMs = 95.0 * std::pow(11.0 / 95.0, static_cast<double>(density));
        const double grainLenSamples = std::clamp(grainDurMs * 0.001 * sampleRate, 128.0, static_cast<double>(bufferSize) * 0.45);
        const double spawnIntervalSamples = std::max(64.0, spawnIntMs * 0.001 * sampleRate);

        // Spawn new grain when due
        samplesUntilSpawn -= 1.0;
        if (samplesUntilSpawn <= 0.0)
        {
            spawnGrain(grainLenSamples, ratio, density);
            samplesUntilSpawn += spawnIntervalSamples;
        }

        // Accumulate active grains using Hann windowing
        float sumL = 0.0f;
        float sumR = 0.0f;
        float winSqSum = 0.0f;

        for (auto& g : grains)
        {
            if (!g.active)
                continue;

            const float phase = static_cast<float>(g.age / g.length);
            if (phase >= 1.0f)
            {
                g.active = false;
                continue;
            }

            // Hann window
            const float win = 0.5f * (1.0f - std::cos(6.28318530718f * phase));

            float sL = 0.0f;
            float sR = 0.0f;
            readLinear(g.readPos, sL, sR);

            // Slight stereo width spread across alternating grains at higher density
            sumL += sL * win * g.gainL;
            sumR += sR * win * g.gainR;
            winSqSum += win * win;

            g.readPos += ratio;
            if (g.readPos >= static_cast<double>(bufferSize))
                g.readPos -= static_cast<double>(bufferSize);
            g.age += 1.0;
        }

        // Constant-power overlap normalization (capped so sparse gaps stay rhythmic, not noisy)
        const float norm = (winSqSum > 0.08f) ? (1.0f / std::sqrt(winSqSum)) : (winSqSum > 1.0e-5f ? 3.5f : 0.0f);
        const float grainL = sumL * norm;
        const float grainR = sumR * norm;

        // === Real-Time Formant Preservation ===
        // Analyze mono sum of pre-shift reference and post-shift granular output
        const float refMono = 0.5f * (inL + inR);
        const float shiftMono = 0.5f * (grainL + grainR);

        for (int k = 0; k < kFormantBands; ++k)
        {
            const size_t idx = static_cast<size_t>(k);
            const float rBand = refBank[idx].process(refMono);
            const float sBand = shiftBank[idx].process(shiftMono);
            const float rSq = rBand * rBand;
            const float sSq = sBand * sBand;

            const float rCoeff = (rSq > envRefSq[idx]) ? envAttack : envRelease;
            const float sCoeff = (sSq > envShiftSq[idx]) ? envAttack : envRelease;
            envRefSq[idx] += rCoeff * (rSq - envRefSq[idx]);
            envShiftSq[idx] += sCoeff * (sSq - envShiftSq[idx]);
        }

        // Update peaking EQ transfer filterbank at control rate (every 32 samples)
        if (++controlCounter >= kControlInterval)
        {
            controlCounter = 0;
            const float formantAmount = std::clamp(std::fabs(pitchSmooth) / 3.0f, 0.0f, 1.0f);

            float totalRefE = 1.0e-8f;
            float totalShiftE = 1.0e-8f;
            for (int k = 0; k < kFormantBands; ++k)
            {
                const size_t idx = static_cast<size_t>(k);
                totalRefE += envRefSq[idx];
                totalShiftE += envShiftSq[idx];
            }

            // Global level ratio normalized so formant EQ reshapes spectral tilt/peaks
            // rather than acting like an unstable compressor.
            const float energyNorm = std::sqrt(totalShiftE / totalRefE);
            const float floorEps = 1.0e-5f;

            for (int k = 0; k < kFormantBands; ++k)
            {
                const size_t idx = static_cast<size_t>(k);
                const float refRms = std::sqrt(envRefSq[idx] + floorEps * floorEps) * energyNorm;
                const float shiftRms = std::sqrt(envShiftSq[idx] + floorEps * floorEps);

                float targetDb = 0.0f;
                if (formantAmount > 0.01f && totalRefE > 1.0e-6f && totalShiftE > 1.0e-6f)
                {
                    const float ratioEnv = refRms / std::max(shiftRms, floorEps);
                    targetDb = std::clamp(20.0f * std::log10(std::max(ratioEnv, 0.05f)), -11.0f, 11.0f);
                    // Gentle dampening near bands with almost no energy prevents noise pumping
                    const float bandPresence = std::clamp(std::sqrt(envRefSq[idx] + envShiftSq[idx]) * 18.0f, 0.0f, 1.0f);
                    targetDb *= formantAmount * bandPresence;
                }

                // Smooth dB updates to eliminate zipper noise
                bandGainDb[idx] += 0.35f * (targetDb - bandGainDb[idx]);
                eqBankL[idx].setPeakingEQ(sampleRate, bandFreqs[idx], 1.65, bandGainDb[idx]);
                eqBankR[idx].setPeakingEQ(sampleRate, bandFreqs[idx], 1.65, bandGainDb[idx]);
            }

            // Gentle makeup matching
            const float desiredMakeup = (totalShiftE > 1.0e-6f && totalRefE > 1.0e-6f)
                ? std::clamp(std::sqrt(totalRefE / totalShiftE), 0.7f, 1.5f)
                : 1.0f;
            const float blendedMakeup = 1.0f + formantAmount * (desiredMakeup - 1.0f);
            makeupSmooth += 0.15f * (blendedMakeup - makeupSmooth);
        }

        // Apply formant-preserving EQ cascade to granular output
        float formantL = grainL;
        float formantR = grainR;
        for (int k = 0; k < kFormantBands; ++k)
        {
            const size_t idx = static_cast<size_t>(k);
            formantL = eqBankL[idx].process(formantL);
            formantR = eqBankR[idx].process(formantR);
        }
        formantL *= makeupSmooth;
        formantR *= makeupSmooth;

        // Equal-power blend between pre-granular input and formant-shifted granular output
        const float wAngle = std::clamp(wetSmooth, 0.0f, 1.0f) * 1.5707963267948966f;
        const float dGain = std::cos(wAngle);
        const float wGain = std::sin(wAngle);
        outL = inL * dGain + formantL * wGain;
        outR = inR * dGain + formantR * wGain;

        if (++writePos >= bufferSize)
            writePos = 0;
    }

    float getBandGainDb(int band) const noexcept
    {
        return bandGainDb[static_cast<size_t>(std::clamp(band, 0, kFormantBands - 1))];
    }

private:
    struct Grain
    {
        bool active = false;
        double readPos = 0.0;
        double age = 0.0;
        double length = 2048.0;
        float gainL = 1.0f;
        float gainR = 1.0f;
    };

    void spawnGrain(double lengthSamples, double ratio, float density) noexcept
    {
        // Find an inactive slot, or recycle the oldest grain
        Grain* slot = nullptr;
        double maxAgeRatio = -1.0;
        for (auto& g : grains)
        {
            if (!g.active)
            {
                slot = &g;
                break;
            }
            const double r = g.age / std::max(1.0, g.length);
            if (r > maxAgeRatio)
            {
                maxAgeRatio = r;
                slot = &g;
            }
        }
        if (slot == nullptr)
            return;

        // Ensure pitch-up grains never overtake the write head during their lifetime
        const double overrun = std::max(0.0, (ratio - 1.0) * lengthSamples);
        // Add subtle deterministic jitter (no RNG lock/alloc) scaled by density for lush clouds
        const float jitterHash = static_cast<float>((spawnCounter * 2654435761u) & 0xFFFFu) / 65535.0f;
        const double jitter = static_cast<double>(jitterHash) * sampleRate * (0.008 + 0.025 * density);
        const double baseDelay = sampleRate * 0.012 + overrun + jitter;
        const double clampedDelay = std::clamp(baseDelay, 32.0, static_cast<double>(bufferSize) - 64.0);

        double startPos = static_cast<double>(writePos) - clampedDelay;
        if (startPos < 0.0)
            startPos += static_cast<double>(bufferSize);

        // Alternating subtle stereo pan spread at high density
        const float panAngle = (0.5f + ((spawnCounter & 1u) ? 0.14f : -0.14f) * density) * 1.5707963267948966f;
        const float gainL = std::cos(panAngle) * 1.41421356f;
        const float gainR = std::sin(panAngle) * 1.41421356f;

        slot->active = true;
        slot->readPos = startPos;
        slot->age = 0.0;
        slot->length = lengthSamples;
        slot->gainL = gainL;
        slot->gainR = gainR;
        ++spawnCounter;
    }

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

        l = ringL[i0] + frac * (ringL[i1] - ringL[i0]);
        r = ringR[i0] + frac * (ringR[i1] - ringR[i0]);
    }

    double sampleRate = 44100.0;
    std::vector<float> ringL;
    std::vector<float> ringR;
    size_t bufferSize = 0;
    size_t writePos = 0;

    std::array<Grain, kMaxGrains> grains{};
    double samplesUntilSpawn = 0.0;
    uint32_t spawnCounter = 0;

    std::array<double, kFormantBands> bandFreqs{};
    std::array<Biquad, kFormantBands> refBank{};
    std::array<Biquad, kFormantBands> shiftBank{};
    std::array<Biquad, kFormantBands> eqBankL{};
    std::array<Biquad, kFormantBands> eqBankR{};
    std::array<float, kFormantBands> envRefSq{};
    std::array<float, kFormantBands> envShiftSq{};
    std::array<float, kFormantBands> bandGainDb{};

    float envAttack = 0.01f;
    float envRelease = 0.002f;
    int controlCounter = 0;
    float wetSmooth = 0.0f;
    float pitchSmooth = 0.0f;
    float makeupSmooth = 1.0f;
};

} // namespace glitchfx::dsp
