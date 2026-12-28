#include "../Source/DSP/GlitchDSPChain.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <vector>

using namespace glitchfx::dsp;

namespace
{

constexpr double kSampleRate = 48000.0;
constexpr double kTwoPi = 6.28318530717958647692;

float computeRms(const std::vector<float>& buf, size_t start = 0, size_t end = 0)
{
    const size_t stop = (end > start && end <= buf.size()) ? end : buf.size();
    double sum = 0.0;
    size_t count = 0;
    for (size_t i = start; i < stop; ++i)
    {
        sum += static_cast<double>(buf[i]) * static_cast<double>(buf[i]);
        ++count;
    }
    return count > 0 ? static_cast<float>(std::sqrt(sum / static_cast<double>(count))) : 0.0f;
}

float maxAbs(const std::vector<float>& buf)
{
    float m = 0.0f;
    for (float s : buf)
    {
        if (!std::isfinite(s))
            return 1.0e9f;
        m = std::max(m, std::fabs(s));
    }
    return m;
}

bool allFinite(const std::vector<float>& l, const std::vector<float>& r)
{
    for (size_t i = 0; i < l.size(); ++i)
        if (!std::isfinite(l[i]) || !std::isfinite(r[i]))
            return false;
    return true;
}

float measureBandRms(const std::vector<float>& sig, double sampleRate, double centerHz, double q = 2.0, size_t skip = 0)
{
    Biquad bpf;
    bpf.setBandPass(sampleRate, centerHz, q);
    double sum = 0.0;
    size_t count = 0;
    for (size_t i = 0; i < sig.size(); ++i)
    {
        const float y = bpf.process(sig[i]);
        if (i >= skip)
        {
            sum += static_cast<double>(y) * static_cast<double>(y);
            ++count;
        }
    }
    return count > 0 ? static_cast<float>(std::sqrt(sum / static_cast<double>(count))) : 0.0f;
}

void generateFormantSignal(std::vector<float>& l, std::vector<float>& r, double f0, double sampleRate)
{
    Biquad f1, f2;
    f1.setBandPass(sampleRate, 650.0, 4.0);
    f2.setBandPass(sampleRate, 1900.0, 5.0);

    double phase = 0.0;
    for (size_t i = 0; i < l.size(); ++i)
    {
        float src = 0.0f;
        for (int h = 1; h <= 24; ++h)
        {
            const double fh = f0 * h;
            if (fh > sampleRate * 0.42)
                break;
            src += static_cast<float>(std::sin(phase * h) / static_cast<double>(h));
        }
        src *= 0.45f;
        const float v = std::clamp(0.8f * f1.process(src) + 0.5f * f2.process(src) + 0.1f * src, -0.9f, 0.9f);
        l[i] = v;
        r[i] = v;
        phase += kTwoPi * f0 / sampleRate;
        if (phase >= kTwoPi)
            phase -= kTwoPi;
    }
}

void runBlocks(GlitchDSPChain& chain, std::vector<float>& l, std::vector<float>& r,
               const GlitchParams& p, TransportInfo t, int blockSize = 256,
               const SampleView& sv = SampleView{}, const SamplePlaybackState& sp = SamplePlaybackState{})
{
    const int total = static_cast<int>(l.size());
    SamplePlaybackState localSp = sp;
    for (int offset = 0; offset < total; offset += blockSize)
    {
        const int n = std::min(blockSize, total - offset);
        chain.process(l.data() + offset, r.data() + offset, n, p, t, sv, localSp);
        localSp.retriggerRequested = false;
        if (t.hasHostPpq && t.isPlaying)
            t.ppqPosition += (t.bpm / (60.0 * kSampleRate)) * n;
    }
}

bool check(bool cond, const char* name, const char* detail = "")
{
    if (cond)
    {
        std::cout << "[PASS] " << name;
        if (detail && detail[0] != '\0')
            std::cout << " (" << detail << ")";
        std::cout << "\n";
        return true;
    }
    std::cerr << "[FAIL] " << name;
    if (detail && detail[0] != '\0')
        std::cerr << " (" << detail << ")";
    std::cerr << "\n";
    return false;
}

} // namespace

int main()
{
    bool ok = true;
    const size_t numSamples = static_cast<size_t>(kSampleRate * 1.5); // 1.5 seconds

    // 1. Dry/Wet Bypass (0% wet should match input within floating-point precision)
    {
        GlitchDSPChain chain;
        chain.prepare(kSampleRate);
        std::vector<float> inL(numSamples), inR(numSamples);
        for (size_t i = 0; i < numSamples; ++i)
        {
            const float s = 0.5f * std::sin(static_cast<float>(kTwoPi * 220.0 * i / kSampleRate));
            inL[i] = s;
            inR[i] = s * 0.8f;
        }
        auto outL = inL, outR = inR;
        GlitchParams p;
        p.glitchMacro = 1.0f;
        p.gate = 1.0f;
        p.pitchSemitones = 12.0f;
        p.stutterEnable = true;
        p.gateEnable = true;
        p.sliceEnable = true;
        p.pitchEnable = true;
        p.textureEnable = true;
        p.dryWet = 0.0f;
        TransportInfo t{ 128.0, 0.0, true, true, true };
        runBlocks(chain, outL, outR, p, t);

        float maxDiff = 0.0f;
        for (size_t i = 0; i < numSamples; ++i)
            maxDiff = std::max({ maxDiff, std::fabs(outL[i] - inL[i]), std::fabs(outR[i] - inR[i]) });

        char buf[128];
        std::snprintf(buf, sizeof(buf), "maxDiff=%.2e", maxDiff);
        ok &= check(maxDiff < 1.0e-5f, "Dry/Wet 0% bypass transparency", buf);
    }

    // 2. GLITCH macro 0% transparency at 100% wet (with all stages enabled)
    {
        GlitchDSPChain chain;
        chain.prepare(kSampleRate);
        std::vector<float> inL(numSamples), inR(numSamples);
        for (size_t i = 0; i < numSamples; ++i)
        {
            const float s = 0.4f * std::sin(static_cast<float>(kTwoPi * 330.0 * i / kSampleRate));
            inL[i] = s;
            inR[i] = s;
        }
        auto outL = inL, outR = inR;
        GlitchParams p;
        p.glitchMacro = 0.0f;
        p.gate = 1.0f;
        p.stutter = 0.75f;
        p.pitchSemitones = -12.0f;
        p.stutterEnable = true;
        p.gateEnable = true;
        p.sliceEnable = true;
        p.pitchEnable = true;
        p.textureEnable = true;
        p.dryWet = 1.0f;
        TransportInfo t{ 128.0, 0.0, true, true, true };
        runBlocks(chain, outL, outR, p, t);

        float maxDiff = 0.0f;
        for (size_t i = 0; i < numSamples; ++i)
            maxDiff = std::max(maxDiff, std::fabs(outL[i] - inL[i]));

        char buf[128];
        std::snprintf(buf, sizeof(buf), "maxDiff=%.2e", maxDiff);
        ok &= check(maxDiff < 1.0e-4f, "GLITCH macro 0% full-wet transparency", buf);
    }

    // 3. Gate full mute (GATE=100%, gateEnable=true, GLITCH=100%, WET=100%)
    {
        GlitchDSPChain chain;
        chain.prepare(kSampleRate);
        std::vector<float> l(numSamples), r(numSamples);
        for (size_t i = 0; i < numSamples; ++i)
        {
            const float s = 0.6f * std::sin(static_cast<float>(kTwoPi * 440.0 * i / kSampleRate));
            l[i] = s;
            r[i] = s;
        }
        GlitchParams p;
        p.glitchMacro = 1.0f;
        p.gate = 1.0f;
        p.gateEnable = true;
        p.textureEnable = false;
        p.dryWet = 1.0f;
        p.pitchSemitones = 0.0f;
        TransportInfo t{ 128.0, 0.0, true, true, true };
        runBlocks(chain, l, r, p, t);

        const float tailRms = computeRms(l, static_cast<size_t>(kSampleRate * 0.05));
        char buf[128];
        std::snprintf(buf, sizeof(buf), "tailRMS=%.2e", tailRms);
        ok &= check(tailRms < 1.0e-4f, "Gate 100% full mute silence", buf);
    }

    // 4. Gate full on (GATE=0%, gateEnable=true, GLITCH=100%, WET=100%) passes audio
    {
        GlitchDSPChain chain;
        chain.prepare(kSampleRate);
        std::vector<float> l(numSamples), r(numSamples);
        for (size_t i = 0; i < numSamples; ++i)
        {
            const float s = 0.5f * std::sin(static_cast<float>(kTwoPi * 261.63 * i / kSampleRate));
            l[i] = s;
            r[i] = s;
        }
        GlitchParams p;
        p.glitchMacro = 1.0f;
        p.gate = 0.0f;
        p.gateEnable = true;
        p.density = 0.8f;
        p.dryWet = 1.0f;
        TransportInfo t{ 128.0, 0.0, true, true, true };
        runBlocks(chain, l, r, p, t);

        const float rms = computeRms(l, static_cast<size_t>(kSampleRate * 0.1));
        char buf[128];
        std::snprintf(buf, sizeof(buf), "rms=%.3f", rms);
        ok &= check(rms > 0.15f && allFinite(l, r), "Gate 0% full-on passes active audio", buf);
    }

    // 5. Parameter sweep across all slice counts, stutter subdivisions, pitch (-12..+12), density, texture, sync/free, & randomize
    {
        GlitchDSPChain chain;
        chain.prepare(kSampleRate);
        bool sweepFinite = true;
        float peakSeen = 0.0f;
        uint32_t initialVersion = chain.getPatternVersion();

        for (int sliceIdx = 0; sliceIdx < 5; ++sliceIdx)
        {
            for (int subIdx = 0; subIdx < 5; ++subIdx)
            {
                std::vector<float> l(4096), r(4096);
                for (size_t i = 0; i < l.size(); ++i)
                {
                    const float s = 0.8f * std::sin(static_cast<float>(kTwoPi * (110.0 + subIdx * 55.0) * i / kSampleRate));
                    l[i] = s;
                    r[i] = -s * 0.9f;
                }
                GlitchParams p;
                p.glitchMacro = 0.25f + 0.18f * sliceIdx;
                p.stutter = static_cast<float>(subIdx) * 0.24f;
                p.gate = 0.35f;
                p.sliceIndex = sliceIdx;
                p.pitchSemitones = -12.0f + 6.0f * subIdx;
                p.density = static_cast<float>(sliceIdx) * 0.25f;
                p.dryWet = 0.85f;
                p.tempoSync = ((sliceIdx + subIdx) % 2) == 0;
                p.stutterEnable = true;
                p.gateEnable = true;
                p.sliceEnable = true;
                p.pitchEnable = true;
                p.textureEnable = true;
                p.textureMode = static_cast<float>(subIdx) * 0.25f;
                p.textureLength = static_cast<float>(sliceIdx) * 0.22f;
                p.textureDensity = 0.2f + 0.18f * subIdx;

                if (subIdx == 2)
                    chain.randomizePatterns(static_cast<uint32_t>(1000 + sliceIdx * 77 + subIdx));

                TransportInfo t{ 128.0 + sliceIdx * 8.0, subIdx * 1.25, true, p.tempoSync, p.tempoSync };
                runBlocks(chain, l, r, p, t);
                sweepFinite &= allFinite(l, r);
                peakSeen = std::max(peakSeen, std::max(maxAbs(l), maxAbs(r)));
            }
        }

        const bool randomizedOk = chain.getPatternVersion() > initialVersion;
        char buf[128];
        std::snprintf(buf, sizeof(buf), "peak=%.3f, patVer=%u", peakSeen, chain.getPatternVersion());
        ok &= check(sweepFinite && peakSeen <= 1.001f && randomizedOk,
                    "Full parameter sweep (finite, soft-clipped <=1.0, randomized)", buf);
    }

    // 6. Formant-preserving pitch shift (+12 st & -12 st) on vowel-like harmonic signal
    {
        const size_t fSamples = static_cast<size_t>(kSampleRate * 1.0);
        std::vector<float> dryL(fSamples), dryR(fSamples);
        generateFormantSignal(dryL, dryR, 180.0, kSampleRate);

        const size_t skip = static_cast<size_t>(kSampleRate * 0.25);
        const float dryF1 = measureBandRms(dryL, kSampleRate, 650.0, 2.2, skip);
        const float dryF2 = measureBandRms(dryL, kSampleRate, 1900.0, 2.2, skip);
        const float dryRatio = dryF1 / std::max(1.0e-5f, dryF2);

        auto upL = dryL, upR = dryR;
        {
            GlitchDSPChain chain;
            chain.prepare(kSampleRate);
            GlitchParams p;
            p.glitchMacro = 1.0f;
            p.stutterEnable = false;
            p.gateEnable = false;
            p.sliceEnable = false;
            p.textureEnable = false;
            p.pitchEnable = true;
            p.pitchSemitones = 12.0f;
            p.density = 0.9f;
            p.dryWet = 1.0f;
            TransportInfo t{ 128.0, 0.0, false, false, false };
            runBlocks(chain, upL, upR, p, t);
        }

        const float upF1 = measureBandRms(upL, kSampleRate, 650.0, 2.2, skip);
        const float upF2 = measureBandRms(upL, kSampleRate, 1900.0, 2.2, skip);
        const float upRatio = upF1 / std::max(1.0e-5f, upF2);

        auto downL = dryL, downR = dryR;
        {
            GlitchDSPChain chain;
            chain.prepare(kSampleRate);
            GlitchParams p;
            p.glitchMacro = 1.0f;
            p.stutterEnable = false;
            p.gateEnable = false;
            p.sliceEnable = false;
            p.textureEnable = false;
            p.pitchEnable = true;
            p.pitchSemitones = -12.0f;
            p.density = 0.9f;
            p.dryWet = 1.0f;
            TransportInfo t{ 128.0, 0.0, false, false, false };
            runBlocks(chain, downL, downR, p, t);
        }

        const float downRms = computeRms(downL, skip);
        const float upRms = computeRms(upL, skip);
        char buf[192];
        std::snprintf(buf, sizeof(buf),
                      "upRMS=%.3f downRMS=%.3f dryF1/F2=%.2f upF1/F2=%.2f",
                      upRms, downRms, dryRatio, upRatio);
        ok &= check(allFinite(upL, upR) && allFinite(downL, downR) && upRms > 0.05f && downRms > 0.05f
                        && (upRatio > dryRatio * 0.35f) && (upRatio < dryRatio * 3.0f),
                    "Formant-preserving pitch shift (+12/-12 st)", buf);
    }

    // 7. Soft-clipper safety under hot +12 dBFS input
    {
        GlitchDSPChain chain;
        chain.prepare(kSampleRate);
        std::vector<float> l(8192, 4.0f), r(8192, -4.0f);
        l[100] = std::numeric_limits<float>::quiet_NaN();
        r[200] = std::numeric_limits<float>::infinity();
        GlitchParams p;
        p.glitchMacro = 0.5f;
        p.dryWet = 0.5f;
        TransportInfo t{ 128.0, 0.0, true, true, true };
        runBlocks(chain, l, r, p, t);

        const float m = std::max(maxAbs(l), maxAbs(r));
        char buf[128];
        std::snprintf(buf, sizeof(buf), "maxAbs=%.4f", m);
        ok &= check(allFinite(l, r) && m <= 1.0001f, "NaN/Inf sanitization & soft-clip safety", buf);
    }

    // 8. Randomize determinism & uniqueness
    {
        GlitchDSPChain chain;
        chain.prepare(kSampleRate);
        const auto p1 = chain.randomizePatterns(42);
        const auto p2 = chain.randomizePatterns(43);
        bool diff = false;
        for (int i = 0; i < GatePattern::kNumSteps; ++i)
            if (std::fabs(p1.gate.stepThreshold[static_cast<size_t>(i)] - p2.gate.stepThreshold[static_cast<size_t>(i)]) > 1e-4f)
                diff = true;
        bool sliceDiff = false;
        for (int i = 0; i < SlicePattern::kMaxSlices; ++i)
            if (p1.slice.sourceSlice[static_cast<size_t>(i)] != p2.slice.sourceSlice[static_cast<size_t>(i)])
                sliceDiff = true;
        ok &= check(diff && sliceDiff, "Randomize updates both gate & slice patterns");
    }

    // 9. v2.0 Per-effect independent toggles: disabling all 5 effects bypasses cleanly at 100% wet & 100% macro
    {
        GlitchDSPChain chain;
        chain.prepare(kSampleRate);
        std::vector<float> inL(numSamples), inR(numSamples);
        for (size_t i = 0; i < numSamples; ++i)
        {
            const float s = 0.45f * std::sin(static_cast<float>(kTwoPi * 311.13 * i / kSampleRate));
            inL[i] = s;
            inR[i] = -s * 0.7f;
        }
        auto outL = inL, outR = inR;
        GlitchParams p;
        p.glitchMacro = 1.0f;
        p.dryWet = 1.0f;
        p.gate = 1.0f;
        p.pitchSemitones = 12.0f;
        p.stutter = 0.8f;
        p.stutterEnable = false;
        p.gateEnable = false;
        p.sliceEnable = false;
        p.pitchEnable = false;
        p.textureEnable = false;
        TransportInfo t{ 128.0, 0.0, true, true, true };
        runBlocks(chain, outL, outR, p, t);

        float maxDiff = 0.0f;
        for (size_t i = 0; i < numSamples; ++i)
            maxDiff = std::max({ maxDiff, std::fabs(outL[i] - inL[i]), std::fabs(outR[i] - inR[i]) });

        char buf[128];
        std::snprintf(buf, sizeof(buf), "maxDiff=%.2e", maxDiff);
        ok &= check(maxDiff < 1.0e-5f, "v2.0 All 5 per-effect toggles OFF bypass cleanly", buf);
    }

    // 10. v2.0 Sample-to-Texture: Short rhythmic glitch texture from dropped-in sample buffer
    {
        // Build a synthetic 0.5 s chord sample
        const size_t smpLen = static_cast<size_t>(kSampleRate * 0.5);
        std::vector<float> smpL(smpLen), smpR(smpLen);
        for (size_t i = 0; i < smpLen; ++i)
        {
            const double tt = static_cast<double>(i) / kSampleRate;
            const float env = static_cast<float>(std::exp(-tt * 3.5));
            smpL[i] = env * static_cast<float>(0.45 * std::sin(kTwoPi * 220.0 * tt) + 0.30 * std::sin(kTwoPi * 329.63 * tt));
            smpR[i] = env * static_cast<float>(0.45 * std::sin(kTwoPi * 220.0 * tt + 0.4) + 0.30 * std::sin(kTwoPi * 440.0 * tt));
        }
        SampleView sv{ smpL.data(), smpR.data(), static_cast<int>(smpLen), kSampleRate };

        GlitchDSPChain chain;
        chain.prepare(kSampleRate);
        std::vector<float> l(numSamples, 0.0f), r(numSamples, 0.0f);

        GlitchParams p;
        p.glitchMacro = 0.85f;
        p.dryWet = 1.0f;
        p.stutterEnable = false;
        p.gateEnable = false;
        p.sliceEnable = false;
        p.pitchEnable = false;
        p.textureEnable = true;
        p.textureMode = 0.0f;     // Short GLITCH texture
        p.textureLength = 0.10f;
        p.textureDensity = 0.70f;
        p.useSampleSource = true;
        p.sampleHold = true;

        TransportInfo t{ 128.0, 0.0, true, true, true };
        runBlocks(chain, l, r, p, t, 256, sv);

        const float rms = computeRms(l, static_cast<size_t>(kSampleRate * 0.05));
        const float peak = std::max(maxAbs(l), maxAbs(r));
        char buf[160];
        std::snprintf(buf, sizeof(buf), "glitchTexRMS=%.4f peak=%.3f", rms, peak);
        ok &= check(allFinite(l, r) && rms > 0.04f && peak <= 1.001f,
                    "v2.0 Sample-to-Texture short GLITCH mode from sample buffer", buf);
    }

    // 11. v2.0 Sample-to-Texture: Long evolving atmospheric PAD tail from a short 50 ms impulse
    {
        const size_t totalLen = static_cast<size_t>(kSampleRate * 1.5);
        const size_t burstLen = static_cast<size_t>(kSampleRate * 0.05); // 50 ms impulse
        std::vector<float> l(totalLen, 0.0f), r(totalLen, 0.0f);
        for (size_t i = 0; i < burstLen; ++i)
        {
            const double tt = static_cast<double>(i) / kSampleRate;
            const float win = static_cast<float>(std::sin(3.14159265 * static_cast<double>(i) / static_cast<double>(burstLen)));
            const float sig = win * static_cast<float>(0.55 * std::sin(kTwoPi * 330.0 * tt) + 0.35 * std::sin(kTwoPi * 495.0 * tt));
            l[i] = sig;
            r[i] = sig * 0.9f;
        }

        GlitchDSPChain chain;
        chain.prepare(kSampleRate);
        GlitchParams p;
        p.glitchMacro = 1.0f;
        p.dryWet = 1.0f;
        p.stutterEnable = false;
        p.gateEnable = false;
        p.sliceEnable = false;
        p.pitchEnable = false;
        p.textureEnable = true;
        p.textureMode = 1.0f;     // Long atmospheric PAD
        p.textureLength = 0.95f;
        p.textureDensity = 0.85f;
        p.useSampleSource = false;

        TransportInfo t{ 128.0, 0.0, true, true, true };
        runBlocks(chain, l, r, p, t);

        // Measure sustained atmospheric pad tail between 0.50 s and 1.40 s (long after the 50 ms impulse ended!)
        const float tailRmsL = computeRms(l, static_cast<size_t>(kSampleRate * 0.50), static_cast<size_t>(kSampleRate * 1.40));
        const float tailRmsR = computeRms(r, static_cast<size_t>(kSampleRate * 0.50), static_cast<size_t>(kSampleRate * 1.40));
        const float peak = std::max(maxAbs(l), maxAbs(r));
        char buf[160];
        std::snprintf(buf, sizeof(buf), "padTailRMS_L=%.4f padTailRMS_R=%.4f peak=%.3f", tailRmsL, tailRmsR, peak);
        ok &= check(allFinite(l, r) && tailRmsL > 0.015f && tailRmsR > 0.015f && peak <= 1.001f,
                    "v2.0 Sample-to-Texture long atmospheric PAD tail after 50 ms impulse", buf);
    }

    std::cout << (ok ? "\nALL DSP SMOKE TESTS PASSED\n" : "\nSOME DSP TESTS FAILED\n");
    return ok ? 0 : 1;
}
