#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace glitchfx::dsp
{

struct TransportInfo
{
    double bpm = 128.0;
    double ppqPosition = 0.0;
    bool isPlaying = false;
    bool hasHostTempo = false;
    bool hasHostPpq = false;
};

/**
 * Sample-accurate transport clock supporting DAW host sync (BPM/PPQ)
 * and a seamless free-running fallback clock (default 128 BPM) for standalone
 * or non-playing transport states.
 */
class TimingClock
{
public:
    static constexpr double kDefaultBpm = 128.0;
    static constexpr double kBeatsPerBar = 4.0;
    static constexpr int kGateSteps = 16;

    void prepare(double newSampleRate) noexcept
    {
        sampleRate = (newSampleRate > 1.0) ? newSampleRate : 44100.0;
        reset();
    }

    void reset() noexcept
    {
        internalPpq = 0.0;
        currentPpq = 0.0;
        currentBpm = kDefaultBpm;
        freePhase = 0.0;
        wasHostPlaying = false;
    }

    void beginBlock(const TransportInfo& host, bool tempoSync) noexcept
    {
        useTempoSync = tempoSync;
        if (host.hasHostTempo && std::isfinite(host.bpm) && host.bpm >= 20.0 && host.bpm <= 400.0)
            currentBpm = host.bpm;
        else
            currentBpm = kDefaultBpm;

        if (tempoSync && host.isPlaying && host.hasHostPpq && std::isfinite(host.ppqPosition))
        {
            currentPpq = host.ppqPosition;
            internalPpq = host.ppqPosition;
            wasHostPlaying = true;
        }
        else
        {
            if (wasHostPlaying)
                wasHostPlaying = false;
            currentPpq = internalPpq;
        }
    }

    void advanceSample() noexcept
    {
        const double beatsPerSample = currentBpm / (60.0 * sampleRate);
        internalPpq += beatsPerSample;
        if (internalPpq >= 1.0e9)
            internalPpq = std::fmod(internalPpq, kBeatsPerBar);

        currentPpq += beatsPerSample;
        if (currentPpq >= 1.0e9)
            currentPpq = std::fmod(currentPpq, kBeatsPerBar);

        // Free-running phase advances at fixed 128 BPM equivalent for fallback LFO/step
        freePhase += (kDefaultBpm / (60.0 * sampleRate)) / kBeatsPerBar;
        if (freePhase >= 1.0)
            freePhase -= std::floor(freePhase);
    }

    double getSampleRate() const noexcept { return sampleRate; }
    double getBpm() const noexcept { return currentBpm; }
    bool isTempoSynced() const noexcept { return useTempoSync; }
    double getPpq() const noexcept { return currentPpq; }

    double getSamplesPerBeat() const noexcept
    {
        return (sampleRate * 60.0) / std::max(20.0, currentBpm);
    }

    double getSamplesPerBar() const noexcept
    {
        return getSamplesPerBeat() * kBeatsPerBar;
    }

    // Normalized position within one 4/4 bar [0, 1)
    double getBarPhase() const noexcept
    {
        if (useTempoSync)
        {
            double barPos = std::fmod(currentPpq, kBeatsPerBar);
            if (barPos < 0.0)
                barPos += kBeatsPerBar;
            return barPos / kBeatsPerBar;
        }
        return freePhase;
    }

    // Current 16th-note step [0, 15]
    int getGateStep() const noexcept
    {
        const double phase = getBarPhase();
        int step = static_cast<int>(std::floor(phase * kGateSteps));
        return std::clamp(step, 0, kGateSteps - 1);
    }

    // Normalized phase inside the current step [0, 1)
    double getGateStepPhase() const noexcept
    {
        const double scaled = getBarPhase() * kGateSteps;
        return scaled - std::floor(scaled);
    }

    // Beat repeat length in samples for stutter parameter [0..1]
    // Sync ON: maps cleanly to 1/64, 1/32, 1/16, 1/8, 1/4 note subdivisions
    // Sync OFF: smooth exponential range 15 ms .. 500 ms
    static int getStutterSubdivisionIndex(float normParam) noexcept
    {
        const float clamped = std::clamp(normParam, 0.0f, 1.0f);
        int idx = static_cast<int>(std::floor(clamped * 5.0f));
        return std::clamp(idx, 0, 4);
    }

    static double getStutterDivisionInBeats(int index) noexcept
    {
        // Note fraction of a whole note (4 beats in 4/4):
        // 1/64 -> 1/16 beat, 1/32 -> 1/8, 1/16 -> 1/4, 1/8 -> 1/2, 1/4 -> 1 beat
        static constexpr double kBeats[5] = { 0.0625, 0.125, 0.25, 0.5, 1.0 };
        return kBeats[std::clamp(index, 0, 4)];
    }

    static float getStutterMsFree(float normParam) noexcept
    {
        const float clamped = std::clamp(normParam, 0.0f, 1.0f);
        // Smooth exponential curve from 15 ms to 500 ms
        return 15.0f * std::pow(500.0f / 15.0f, clamped);
    }

    double getStutterLengthSamples(float normParam) const noexcept
    {
        if (useTempoSync)
        {
            const int idx = getStutterSubdivisionIndex(normParam);
            const double beats = getStutterDivisionInBeats(idx);
            return std::max(32.0, beats * getSamplesPerBeat());
        }
        return std::max(32.0, (getStutterMsFree(normParam) * 0.001) * sampleRate);
    }

    static int getSliceCountFromIndex(int sliceIndex) noexcept
    {
        static constexpr int kCounts[5] = { 2, 4, 8, 16, 32 };
        return kCounts[std::clamp(sliceIndex, 0, 4)];
    }

private:
    double sampleRate = 44100.0;
    double currentBpm = kDefaultBpm;
    double currentPpq = 0.0;
    double internalPpq = 0.0;
    double freePhase = 0.0;
    bool useTempoSync = true;
    bool wasHostPlaying = false;
};

} // namespace glitchfx::dsp
