#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

GlitchFXAudioProcessor::GlitchFXAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "GlitchFXState", createParameterLayout())
{
    pGlitch    = apvts.getRawParameterValue(kParamGlitch);
    pStutter   = apvts.getRawParameterValue(kParamStutter);
    pGate      = apvts.getRawParameterValue(kParamGate);
    pSlice     = apvts.getRawParameterValue(kParamSlice);
    pPitch     = apvts.getRawParameterValue(kParamPitch);
    pDensity   = apvts.getRawParameterValue(kParamDensity);
    pDryWet    = apvts.getRawParameterValue(kParamDryWet);
    pTempoSync = apvts.getRawParameterValue(kParamTempoSync);
}

juce::AudioProcessorValueTreeState::ParameterLayout GlitchFXAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    auto percentFormatter = [](float value, int) {
        return juce::String(juce::roundToInt(value)) + "%";
    };
    auto percentParser = [](const juce::String& text) {
        return text.trimCharactersAtEnd("% ").getFloatValue();
    };

    // 1. GLITCH Macro (0..100%)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamGlitch, 1 },
        "GLITCH",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        50.0f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction(percentFormatter)
            .withValueFromStringFunction(percentParser)));

    // 2. STUTTER (0..100% mapped to 1/64..1/4 note when synced, 15..500 ms when free)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamStutter, 1 },
        "STUTTER",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f),
        0.25f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction([](float val, int) {
                return getStutterDisplayText(val, true);
            })));

    // 3. GATE (0..100%, full on -> rhythmic dropouts -> full mute)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamGate, 1 },
        "GATE",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        35.0f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction(percentFormatter)
            .withValueFromStringFunction(percentParser)));

    // 4. SLICE (2, 4, 8, 16, 32 equal slices)
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ kParamSlice, 1 },
        "SLICE",
        juce::StringArray{ "2", "4", "8", "16", "32" },
        2)); // default: 8 slices

    // 5. PITCH (-12 to +12 semitones, formant-preserving)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamPitch, 1 },
        "PITCH",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.01f),
        0.0f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction([](float val, int) {
                const juce::String sign = (val > 0.04f) ? "+" : "";
                return sign + juce::String(val, 1) + " st";
            })
            .withValueFromStringFunction([](const juce::String& text) {
                return text.trimCharactersAtEnd("st ").getFloatValue();
            })));

    // 6. DENSITY (0..100%, sparse -> dense)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamDensity, 1 },
        "DENSITY",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        50.0f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction(percentFormatter)
            .withValueFromStringFunction(percentParser)));

    // 7. DRY/WET (0..100%)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamDryWet, 1 },
        "DRY/WET",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        75.0f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction(percentFormatter)
            .withValueFromStringFunction(percentParser)));

    // 8. TEMPO SYNC toggle
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ kParamTempoSync, 1 },
        "TEMPO SYNC",
        true));

    return { params.begin(), params.end() };
}

juce::String GlitchFXAudioProcessor::getStutterDisplayText(float normValue, bool tempoSync)
{
    if (tempoSync)
    {
        static const char* const kLabels[5] = { "1/64", "1/32", "1/16", "1/8", "1/4" };
        const int idx = glitchfx::dsp::TimingClock::getStutterSubdivisionIndex(normValue);
        return juce::String(kLabels[idx]);
    }
    const float ms = glitchfx::dsp::TimingClock::getStutterMsFree(normValue);
    return juce::String(juce::roundToInt(ms)) + " ms";
}

int GlitchFXAudioProcessor::getSliceCountFromChoiceIndex(int idx) noexcept
{
    return glitchfx::dsp::TimingClock::getSliceCountFromIndex(idx);
}

void GlitchFXAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    dspChain.prepare(sampleRate);
    monoScratch.setSize(2, std::max(1, samplesPerBlock));
}

void GlitchFXAudioProcessor::releaseResources()
{
    dspChain.reset();
}

bool GlitchFXAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    const auto& in  = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    if (in != out && !(in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo()))
        return false;
    return true;
}

glitchfx::dsp::GlitchParams GlitchFXAudioProcessor::readCurrentParams() const noexcept
{
    glitchfx::dsp::GlitchParams p;
    p.glitchMacro    = (pGlitch    != nullptr) ? pGlitch->load(std::memory_order_relaxed) * 0.01f : 0.5f;
    p.stutter        = (pStutter   != nullptr) ? pStutter->load(std::memory_order_relaxed) : 0.25f;
    p.gate           = (pGate      != nullptr) ? pGate->load(std::memory_order_relaxed) * 0.01f : 0.35f;
    p.sliceIndex     = (pSlice     != nullptr) ? static_cast<int>(std::lround(pSlice->load(std::memory_order_relaxed))) : 2;
    p.pitchSemitones = (pPitch     != nullptr) ? pPitch->load(std::memory_order_relaxed) : 0.0f;
    p.density        = (pDensity   != nullptr) ? pDensity->load(std::memory_order_relaxed) * 0.01f : 0.5f;
    p.dryWet         = (pDryWet    != nullptr) ? pDryWet->load(std::memory_order_relaxed) * 0.01f : 0.75f;
    p.tempoSync      = (pTempoSync != nullptr) ? (pTempoSync->load(std::memory_order_relaxed) >= 0.5f) : true;
    return p;
}

void GlitchFXAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused(midiMessages);

    const int numSamples = buffer.getNumSamples();
    const int totalIn = getTotalNumInputChannels();
    const int totalOut = getTotalNumOutputChannels();

    for (int ch = totalIn; ch < totalOut; ++ch)
        buffer.clear(ch, 0, numSamples);

    if (numSamples <= 0 || totalOut <= 0)
        return;

    glitchfx::dsp::TransportInfo transport;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (pos->getBpm().hasValue())
            {
                transport.bpm = *pos->getBpm();
                transport.hasHostTempo = true;
            }
            if (pos->getPpqPosition().hasValue())
            {
                transport.ppqPosition = *pos->getPpqPosition();
                transport.hasHostPpq = true;
            }
            transport.isPlaying = pos->getIsPlaying();
        }
    }

    const auto params = readCurrentParams();

    if (totalOut >= 2 && buffer.getNumChannels() >= 2)
    {
        if (totalIn == 1)
            buffer.copyFrom(1, 0, buffer, 0, 0, numSamples);

        dspChain.process(buffer.getWritePointer(0),
                         buffer.getWritePointer(1),
                         numSamples,
                         params,
                         transport);
    }
    else
    {
        if (monoScratch.getNumSamples() < numSamples)
            monoScratch.setSize(2, numSamples, false, false, true);

        monoScratch.copyFrom(0, 0, buffer, 0, 0, numSamples);
        monoScratch.copyFrom(1, 0, buffer, 0, 0, numSamples);

        dspChain.process(monoScratch.getWritePointer(0),
                         monoScratch.getWritePointer(1),
                         numSamples,
                         params,
                         transport);

        // Sum stereo back cleanly to mono output
        auto* out = buffer.getWritePointer(0);
        const auto* l = monoScratch.getReadPointer(0);
        const auto* r = monoScratch.getReadPointer(1);
        for (int i = 0; i < numSamples; ++i)
            out[i] = 0.5f * (l[i] + r[i]);
    }
}

glitchfx::dsp::PatternSnapshot GlitchFXAudioProcessor::randomizePatterns()
{
    return dspChain.randomizePatterns(0);
}

void GlitchFXAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    if (xml == nullptr)
        return;

    const auto pat = dspChain.getActivePatterns();
    auto* patXml = xml->createNewChildElement("GlitchPatterns");
    patXml->setAttribute("seed", static_cast<int>(pat.seed));

    juce::String sliceOrderStr;
    juce::String sliceFreezeStr;
    for (int i = 0; i < glitchfx::dsp::SlicePattern::kMaxSlices; ++i)
    {
        if (i > 0)
        {
            sliceOrderStr << ",";
            sliceFreezeStr << ",";
        }
        sliceOrderStr << static_cast<int>(pat.slice.sourceSlice[static_cast<size_t>(i)]);
        sliceFreezeStr << static_cast<int>(pat.slice.frozen[static_cast<size_t>(i)]);
    }
    patXml->setAttribute("sliceOrder", sliceOrderStr);
    patXml->setAttribute("sliceFreeze", sliceFreezeStr);

    juce::String gateStr;
    for (int i = 0; i < glitchfx::dsp::GatePattern::kNumSteps; ++i)
    {
        if (i > 0)
            gateStr << ",";
        gateStr << juce::String(pat.gate.stepThreshold[static_cast<size_t>(i)], 4);
    }
    patXml->setAttribute("gateThresholds", gateStr);

    copyXmlToBinary(*xml, destData);
}

void GlitchFXAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml == nullptr || !xml->hasTagName(apvts.state.getType()))
        return;

    if (auto* patXml = xml->getChildByName("GlitchPatterns"))
    {
        glitchfx::dsp::PatternSnapshot pat = dspChain.getActivePatterns();
        pat.seed = static_cast<uint32_t>(patXml->getIntAttribute("seed", static_cast<int>(pat.seed)));

        const auto orderTokens = juce::StringArray::fromTokens(patXml->getStringAttribute("sliceOrder"), ",", "");
        const auto freezeTokens = juce::StringArray::fromTokens(patXml->getStringAttribute("sliceFreeze"), ",", "");
        for (int i = 0; i < glitchfx::dsp::SlicePattern::kMaxSlices; ++i)
        {
            if (i < orderTokens.size())
                pat.slice.sourceSlice[static_cast<size_t>(i)] = static_cast<uint8_t>(
                    juce::jlimit(0, glitchfx::dsp::SlicePattern::kMaxSlices - 1, orderTokens[i].getIntValue()));
            if (i < freezeTokens.size())
                pat.slice.frozen[static_cast<size_t>(i)] = static_cast<uint8_t>(freezeTokens[i].getIntValue() != 0 ? 1 : 0);
        }

        const auto gateTokens = juce::StringArray::fromTokens(patXml->getStringAttribute("gateThresholds"), ",", "");
        for (int i = 0; i < glitchfx::dsp::GatePattern::kNumSteps; ++i)
        {
            if (i < gateTokens.size())
                pat.gate.stepThreshold[static_cast<size_t>(i)] = juce::jlimit(0.0f, 1.0f, gateTokens[i].getFloatValue());
        }

        dspChain.setPatterns(pat);
        xml->removeChildElement(patXml, true);
    }

    apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessorEditor* GlitchFXAudioProcessor::createEditor()
{
    return new GlitchFXAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GlitchFXAudioProcessor();
}
