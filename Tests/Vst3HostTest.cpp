#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>

#include <cmath>
#include <cstdio>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace
{

class MockPlayHead : public juce::AudioPlayHead
{
public:
    double bpm = 128.0;
    double ppq = 0.0;
    bool playing = true;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm(bpm);
        info.setPpqPosition(ppq);
        info.setIsPlaying(playing);
        return info;
    }
};

bool check(bool cond, const std::string& name, const std::string& detail = {})
{
    if (cond)
    {
        std::cout << "[PASS] " << name;
        if (!detail.empty())
            std::cout << " (" << detail << ")";
        std::cout << "\n";
        return true;
    }
    std::cerr << "[FAIL] " << name;
    if (!detail.empty())
        std::cerr << " (" << detail << ")";
    std::cerr << "\n";
    return false;
}

juce::AudioProcessorParameter* findParam(juce::AudioPluginInstance& plugin,
                                         const juce::String& nameToMatch)
{
    for (auto* p : plugin.getParameters())
    {
        const auto pName = p->getName(64).trim();
        if (pName.equalsIgnoreCase(nameToMatch))
            return p;
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*>(p))
        {
            if (withId->paramID.equalsIgnoreCase(nameToMatch))
                return p;
        }
    }
    return nullptr;
}

void generateTestSignal(juce::AudioBuffer<float>& buf, int64_t sampleOffset, double sampleRate)
{
    constexpr double kTwoPi = 6.28318530717958647692;
    const int n = buf.getNumSamples();
    auto* l = buf.getWritePointer(0);
    auto* r = buf.getWritePointer(1);

    for (int i = 0; i < n; ++i)
    {
        const double t = static_cast<double>(sampleOffset + i) / sampleRate;
        // 128 BPM kick-like pulse envelope (every 0.46875 s)
        const double beatPos = std::fmod(t, 60.0 / 128.0);
        const double kickEnv = std::exp(-beatPos * 14.0);
        const double kickFreq = 55.0 + 110.0 * std::exp(-beatPos * 28.0);
        const float kick = static_cast<float>(0.45 * kickEnv * std::sin(kTwoPi * kickFreq * beatPos));

        // Stereo harmonic chord pad (A minor triad + octave)
        const float padL = static_cast<float>(0.14 * std::sin(kTwoPi * 220.0 * t)
                                              + 0.10 * std::sin(kTwoPi * 261.63 * t)
                                              + 0.08 * std::sin(kTwoPi * 329.63 * t)
                                              + 0.06 * std::sin(kTwoPi * 440.0 * t));
        const float padR = static_cast<float>(0.14 * std::sin(kTwoPi * 220.0 * t + 0.3)
                                              + 0.10 * std::sin(kTwoPi * 261.63 * t + 0.7)
                                              + 0.08 * std::sin(kTwoPi * 329.63 * t + 1.1)
                                              + 0.06 * std::sin(kTwoPi * 440.0 * t + 0.5));

        l[i] = kick + padL;
        r[i] = kick + padR;
    }
}

} // namespace

int main(int argc, char* argv[])
{
    if (argc < 2)
    {
        std::cerr << "Usage: GlitchFX_Vst3HostTest <path-to-Glitch FX.vst3>\n";
        return 2;
    }

    juce::ScopedJuceInitialiser_GUI juceInit;
    const juce::String vst3Path(argv[1]);
    std::cout << "=== Glitch FX VST3 Host-Load Test ===\n";
    std::cout << "Bundle: " << vst3Path.toStdString() << "\n";

    bool ok = true;

    juce::File bundleFile(vst3Path);
    ok &= check(bundleFile.exists(), "VST3 bundle exists on disk");
    if (!ok)
        return 1;

    juce::VST3PluginFormat vst3Format;
    juce::OwnedArray<juce::PluginDescription> foundTypes;
    vst3Format.findAllTypesForFile(foundTypes, vst3Path);

    ok &= check(foundTypes.size() > 0, "VST3PluginFormat::findAllTypesForFile discovered plugin",
                "count=" + std::to_string(foundTypes.size()));
    if (foundTypes.isEmpty())
        return 1;

    const auto& desc = *foundTypes[0];
    std::cout << "  Name:         " << desc.name.toStdString() << "\n"
              << "  Manufacturer: " << desc.manufacturerName.toStdString() << "\n"
              << "  Version:      " << desc.version.toStdString() << "\n"
              << "  Category:     " << desc.category.toStdString() << "\n"
              << "  Format:       " << desc.pluginFormatName.toStdString() << "\n"
              << "  I/O:          " << desc.numInputChannels << " in / " << desc.numOutputChannels << " out\n"
              << "  IsInstrument: " << (desc.isInstrument ? "true" : "false") << "\n";

    ok &= check(desc.name == "Glitch FX", "Metadata name matches 'Glitch FX'");
    ok &= check(desc.manufacturerName == "GlitchFX Audio", "Metadata manufacturer matches 'GlitchFX Audio'");
    ok &= check(!desc.isInstrument, "Metadata reports audio effect (isInstrument == false)");
    ok &= check(desc.pluginFormatName == "VST3", "Metadata format is VST3");

    constexpr double kSampleRate = 48000.0;
    constexpr int kBlockSize = 512;
    juce::String errorMessage;
    std::unique_ptr<juce::AudioPluginInstance> instance =
        vst3Format.createInstanceFromDescription(desc, kSampleRate, kBlockSize, errorMessage);

    ok &= check(instance != nullptr, "VST3PluginFormat::createPluginInstance succeeded",
                errorMessage.isEmpty() ? "OK" : errorMessage.toStdString());
    if (instance == nullptr)
        return 1;

    // Verify stereo I/O configuration
    const int inCh = instance->getTotalNumInputChannels();
    const int outCh = instance->getTotalNumOutputChannels();
    ok &= check(inCh == 2 && outCh == 2, "Stereo bus I/O verified",
                std::to_string(inCh) + " in / " + std::to_string(outCh) + " out");

    // Verify all 8 required parameters are exposed through the VST3 host interface
    std::cout << "  Exposed VST3 parameters (" << instance->getParameters().size() << "):\n";
    for (int i = 0; i < instance->getParameters().size(); ++i)
    {
        auto* p = instance->getParameters()[i];
        std::cout << "    [" << i << "] " << p->getName(64).toStdString()
                  << " = " << p->getValue()
                  << " (" << p->getCurrentValueAsText().toStdString() << ")\n";
    }

    const std::vector<juce::String> requiredParams = {
        "GLITCH", "STUTTER", "GATE", "SLICE", "PITCH", "DENSITY", "DRY/WET", "TEMPO SYNC"
    };
    int matchedCount = 0;
    for (const auto& name : requiredParams)
    {
        auto* p = findParam(*instance, name);
        if (p != nullptr)
            ++matchedCount;
        else
            std::cerr << "    MISSING PARAM: " << name.toStdString() << "\n";
    }
    ok &= check(matchedCount == static_cast<int>(requiredParams.size()),
                "All 8 required parameters exposed by VST3 host interface",
                std::to_string(matchedCount) + "/" + std::to_string(requiredParams.size()));

    // Prepare & attach mock transport playhead (128 BPM)
    MockPlayHead playHead;
    instance->setPlayHead(&playHead);
    instance->prepareToPlay(kSampleRate, kBlockSize);

    // Apply parameter sweep values
    auto setNorm = [&](const juce::String& name, float val) {
        if (auto* p = findParam(*instance, name))
            p->setValueNotifyingHost(val);
    };
    setNorm("GLITCH",     0.75f);
    setNorm("STUTTER",    0.50f);
    setNorm("GATE",       0.35f);
    setNorm("SLICE",      0.50f); // 8 slices
    setNorm("PITCH",      0.75f); // +6 semitones
    setNorm("DENSITY",    0.60f);
    setNorm("DRY/WET",    0.80f);
    setNorm("TEMPO SYNC", 1.00f);

    // Process 64 stereo blocks (~0.68 s) through the real VST3 binary
    juce::AudioBuffer<float> audioBuf(2, kBlockSize);
    juce::MidiBuffer midiBuf;
    double sumSq = 0.0;
    double sampleCount = 0.0;
    float peakAbs = 0.0f;
    bool allFinite = true;

    constexpr int kNumBlocks = 64;
    for (int b = 0; b < kNumBlocks; ++b)
    {
        const int64_t offset = static_cast<int64_t>(b) * kBlockSize;
        generateTestSignal(audioBuf, offset, kSampleRate);
        midiBuf.clear();

        // Sweep stutter/pitch slightly mid-stream to mimic automation
        if (b == 24)
        {
            setNorm("STUTTER", 0.25f);
            setNorm("PITCH",   0.25f); // -6 st
        }
        else if (b == 48)
        {
            setNorm("GLITCH",  0.90f);
            setNorm("GATE",    0.45f);
        }

        instance->processBlock(audioBuf, midiBuf);
        playHead.ppq += (playHead.bpm / (60.0 * kSampleRate)) * kBlockSize;

        for (int ch = 0; ch < 2; ++ch)
        {
            const float* ptr = audioBuf.getReadPointer(ch);
            for (int i = 0; i < kBlockSize; ++i)
            {
                const float s = ptr[i];
                if (!std::isfinite(s))
                {
                    allFinite = false;
                }
                else
                {
                    const float a = std::fabs(s);
                    if (a > peakAbs)
                        peakAbs = a;
                    sumSq += static_cast<double>(s) * static_cast<double>(s);
                    sampleCount += 1.0;
                }
            }
        }
    }

    const float rms = sampleCount > 0.0 ? static_cast<float>(std::sqrt(sumSq / sampleCount)) : 0.0f;
    char statsBuf[160];
    std::snprintf(statsBuf, sizeof(statsBuf), "blocks=%d rms=%.4f peak=%.4f", kNumBlocks, rms, peakAbs);
    ok &= check(allFinite && rms > 0.02f && peakAbs <= 1.001f,
                "Processed stereo audio blocks (finite, non-silent, peak <= 1.0)", statsBuf);

    // State save/restore round-trip verification
    if (auto* glitchParam = findParam(*instance, "GLITCH"))
    {
        glitchParam->setValueNotifyingHost(0.25f);
        // VST3 delivers host parameter edits to the processor on the next audio block.
        instance->processBlock(audioBuf, midiBuf);
        juce::MemoryBlock stateBlob;
        instance->getStateInformation(stateBlob);
        const bool blobNonEmpty = stateBlob.getSize() > 0;

        glitchParam->setValueNotifyingHost(0.95f);
        instance->setStateInformation(stateBlob.getData(), static_cast<int>(stateBlob.getSize()));
        const float restored = glitchParam->getValue();

        char stBuf[160];
        std::snprintf(stBuf, sizeof(stBuf), "stateBytes=%zu restoredGlitch=%.3f (expected ~0.250)",
                      stateBlob.getSize(), restored);
        ok &= check(blobNonEmpty && std::fabs(restored - 0.25f) < 0.02f,
                    "VST3 getStateInformation / setStateInformation round-trip", stBuf);
    }
    else
    {
        ok &= check(false, "State round-trip skipped (GLITCH param not found)");
    }

    // Clean shutdown
    instance->setPlayHead(nullptr);
    instance->releaseResources();
    instance.reset();
    ok &= check(true, "Cleanly released VST3 plugin instance");

    std::cout << (ok ? "\nALL VST3 HOST-LOAD TESTS PASSED\n" : "\nVST3 HOST-LOAD TEST FAILED\n");
    return ok ? 0 : 1;
}
