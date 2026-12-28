#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

GlitchFXAudioProcessor::GlitchFXAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "GlitchFXState", createParameterLayout())
{
    formatManager.registerBasicFormats();

    pGlitch         = apvts.getRawParameterValue(glitchfx::params::kGlitch);
    pStutter        = apvts.getRawParameterValue(glitchfx::params::kStutter);
    pGate           = apvts.getRawParameterValue(glitchfx::params::kGate);
    pSlice          = apvts.getRawParameterValue(glitchfx::params::kSlice);
    pPitch          = apvts.getRawParameterValue(glitchfx::params::kPitch);
    pDensity        = apvts.getRawParameterValue(glitchfx::params::kDensity);
    pDryWet         = apvts.getRawParameterValue(glitchfx::params::kDryWet);
    pTempoSync      = apvts.getRawParameterValue(glitchfx::params::kTempoSync);

    pStutterEnable  = apvts.getRawParameterValue(glitchfx::params::kStutterEnable);
    pGateEnable     = apvts.getRawParameterValue(glitchfx::params::kGateEnable);
    pSliceEnable    = apvts.getRawParameterValue(glitchfx::params::kSliceEnable);
    pPitchEnable    = apvts.getRawParameterValue(glitchfx::params::kPitchEnable);
    pTextureEnable  = apvts.getRawParameterValue(glitchfx::params::kTextureEnable);

    pTextureMode    = apvts.getRawParameterValue(glitchfx::params::kTextureMode);
    pTextureLength  = apvts.getRawParameterValue(glitchfx::params::kTextureLength);
    pTextureDensity = apvts.getRawParameterValue(glitchfx::params::kTextureDensity);

    pSampleSource   = apvts.getRawParameterValue(glitchfx::params::kSampleSource);
    pSampleHold     = apvts.getRawParameterValue(glitchfx::params::kSampleHold);
}

juce::AudioProcessorValueTreeState::ParameterLayout GlitchFXAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    auto pctAttrs = juce::AudioParameterFloatAttributes()
                        .withStringFromValueFunction([](float v, int) {
                            return juce::String(std::round(v)) + "%";
                        });

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ glitchfx::params::kGlitch, 1 },
        "GLITCH",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        50.0f,
        pctAttrs));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ glitchfx::params::kStutter, 1 },
        "STUTTER",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        25.0f,
        pctAttrs));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ glitchfx::params::kGate, 1 },
        "GATE",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        35.0f,
        pctAttrs));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ glitchfx::params::kSlice, 1 },
        "SLICE",
        juce::StringArray{ "2", "4", "8", "16", "32" },
        2));

    auto pitchAttrs = juce::AudioParameterFloatAttributes()
                          .withStringFromValueFunction([](float v, int) {
                              const auto s = juce::String(v, 1);
                              return (v > 0.05f ? "+" : "") + s + " st";
                          });

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ glitchfx::params::kPitch, 1 },
        "PITCH",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f),
        0.0f,
        pitchAttrs));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ glitchfx::params::kDensity, 1 },
        "DENSITY",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        50.0f,
        pctAttrs));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ glitchfx::params::kDryWet, 1 },
        "DRY/WET",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        75.0f,
        pctAttrs));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ glitchfx::params::kTempoSync, 1 },
        "TEMPO SYNC",
        true));

    // v2.0 Independent Per-Effect Toggles (only TEXTURE + STUTTER active by default)
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ glitchfx::params::kStutterEnable, 2 },
        "STUTTER ON",
        true));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ glitchfx::params::kGateEnable, 2 },
        "GATE ON",
        false));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ glitchfx::params::kSliceEnable, 2 },
        "SLICE ON",
        false));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ glitchfx::params::kPitchEnable, 2 },
        "PITCH ON",
        false));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ glitchfx::params::kTextureEnable, 2 },
        "TEXTURE ON",
        true));

    // v2.0 Sample-to-Texture Controls
    auto modeAttrs = juce::AudioParameterFloatAttributes()
                         .withStringFromValueFunction([](float v, int) {
                             if (v < 35.0f) return juce::String("GLITCH ") + juce::String(std::round(v)) + "%";
                             if (v < 70.0f) return juce::String("HYBRID ") + juce::String(std::round(v)) + "%";
                             return juce::String("PAD ") + juce::String(std::round(v)) + "%";
                         });

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ glitchfx::params::kTextureMode, 2 },
        "TEXTURE MODE",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        25.0f,
        modeAttrs));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ glitchfx::params::kTextureLength, 2 },
        "TEX LENGTH",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        45.0f,
        pctAttrs));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ glitchfx::params::kTextureDensity, 2 },
        "TEX DENSITY",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        55.0f,
        pctAttrs));

    // v2.0 Sample Input Controls
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ glitchfx::params::kSampleSource, 2 },
        "SAMPLE SOURCE",
        false));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ glitchfx::params::kSampleHold, 2 },
        "SAMPLE HOLD",
        false));

    return { params.begin(), params.end() };
}

void GlitchFXAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    dspChain.prepare(sampleRate);
    monoScratch.setSize(2, std::max(512, samplesPerBlock), false, true, true);
    midiNotesHeld = 0;
    midiPitchRatio = 1.0;
}

void GlitchFXAudioProcessor::releaseResources()
{
    dspChain.reset();
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool GlitchFXAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo())
        return false;
    return true;
}
#endif

glitchfx::dsp::GlitchParams GlitchFXAudioProcessor::readCurrentParams() const noexcept
{
    glitchfx::dsp::GlitchParams p;
    p.glitchMacro    = (pGlitch  != nullptr ? pGlitch->load(std::memory_order_relaxed)  : 50.0f) * 0.01f;
    p.stutter        = (pStutter != nullptr ? pStutter->load(std::memory_order_relaxed) : 25.0f) * 0.01f;
    p.gate           = (pGate    != nullptr ? pGate->load(std::memory_order_relaxed)    : 35.0f) * 0.01f;
    p.sliceIndex     = static_cast<int>(std::round(pSlice != nullptr ? pSlice->load(std::memory_order_relaxed) : 2.0f));
    p.pitchSemitones = (pPitch   != nullptr ? pPitch->load(std::memory_order_relaxed)   : 0.0f);
    p.density        = (pDensity != nullptr ? pDensity->load(std::memory_order_relaxed) : 50.0f) * 0.01f;
    p.dryWet         = (pDryWet  != nullptr ? pDryWet->load(std::memory_order_relaxed)  : 75.0f) * 0.01f;
    p.tempoSync      = (pTempoSync != nullptr ? (pTempoSync->load(std::memory_order_relaxed) >= 0.5f) : true);

    p.stutterEnable  = (pStutterEnable != nullptr ? (pStutterEnable->load(std::memory_order_relaxed) >= 0.5f) : true);
    p.gateEnable     = (pGateEnable    != nullptr ? (pGateEnable->load(std::memory_order_relaxed)    >= 0.5f) : false);
    p.sliceEnable    = (pSliceEnable   != nullptr ? (pSliceEnable->load(std::memory_order_relaxed)   >= 0.5f) : false);
    p.pitchEnable    = (pPitchEnable   != nullptr ? (pPitchEnable->load(std::memory_order_relaxed)   >= 0.5f) : false);
    p.textureEnable  = (pTextureEnable != nullptr ? (pTextureEnable->load(std::memory_order_relaxed) >= 0.5f) : true);

    p.textureMode    = (pTextureMode    != nullptr ? pTextureMode->load(std::memory_order_relaxed)    : 25.0f) * 0.01f;
    p.textureLength  = (pTextureLength  != nullptr ? pTextureLength->load(std::memory_order_relaxed)  : 45.0f) * 0.01f;
    p.textureDensity = (pTextureDensity != nullptr ? pTextureDensity->load(std::memory_order_relaxed) : 55.0f) * 0.01f;

    p.useSampleSource = (pSampleSource != nullptr ? (pSampleSource->load(std::memory_order_relaxed) >= 0.5f) : false);
    p.sampleHold      = (pSampleHold   != nullptr ? (pSampleHold->load(std::memory_order_relaxed)   >= 0.5f) : false);
    return p;
}

void GlitchFXAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalIn = getTotalNumInputChannels();
    const int totalOut = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    for (int ch = totalIn; ch < totalOut; ++ch)
        buffer.clear(ch, 0, numSamples);

    if (numSamples <= 0 || totalOut <= 0)
        return;

    // Handle MIDI note triggers for dropped-in sample playback
    bool retrigger = false;
    for (const auto metadata : midiMessages)
    {
        const auto msg = metadata.getMessage();
        if (msg.isNoteOn())
        {
            ++midiNotesHeld;
            midiPitchRatio = std::pow(2.0, static_cast<double>(msg.getNoteNumber() - 60) / 12.0);
            retrigger = true;
        }
        else if (msg.isNoteOff())
        {
            midiNotesHeld = std::max(0, midiNotesHeld - 1);
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
        {
            midiNotesHeld = 0;
        }
    }

    glitchfx::dsp::TransportInfo transport;
    if (auto* ph = getPlayHead())
    {
        if (const auto pos = ph->getPosition())
        {
            if (const auto bpmOpt = pos->getBpm())
            {
                if (*bpmOpt > 20.0 && *bpmOpt < 400.0)
                {
                    transport.bpm = *bpmOpt;
                    transport.hasHostTempo = true;
                }
            }
            if (const auto ppqOpt = pos->getPpqPosition())
            {
                transport.ppqPosition = *ppqOpt;
                transport.hasHostPpq = true;
            }
            transport.isPlaying = pos->getIsPlaying();
        }
    }

    // Lock-free snapshot of currently loaded sample slot
    glitchfx::dsp::SampleView sampleView;
    const int slotIdx = activeSampleSlot.load(std::memory_order_acquire);
    if (slotIdx >= 0 && slotIdx < kNumSampleSlots)
    {
        const auto& slot = sampleSlots[static_cast<size_t>(slotIdx)];
        if (slot.numSamples > 32 && !slot.left.empty() && !slot.right.empty())
        {
            sampleView.left = slot.left.data();
            sampleView.right = slot.right.data();
            sampleView.numSamples = slot.numSamples;
            sampleView.sampleRate = slot.sampleRate;
        }
    }

    glitchfx::dsp::SamplePlaybackState samplePlay;
    samplePlay.midiGateActive = (midiNotesHeld > 0);
    samplePlay.retriggerRequested = retrigger;
    samplePlay.pitchRatio = midiPitchRatio;

    const auto params = readCurrentParams();

    if (totalOut >= 2 && buffer.getNumChannels() >= 2)
    {
        if (totalIn == 1)
            buffer.copyFrom(1, 0, buffer, 0, 0, numSamples);

        dspChain.process(buffer.getWritePointer(0),
                         buffer.getWritePointer(1),
                         numSamples,
                         params,
                         transport,
                         sampleView,
                         samplePlay);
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
                         transport,
                         sampleView,
                         samplePlay);

        auto* out = buffer.getWritePointer(0);
        const auto* l = monoScratch.getReadPointer(0);
        const auto* r = monoScratch.getReadPointer(1);
        for (int i = 0; i < numSamples; ++i)
            out[i] = 0.5f * (l[i] + r[i]);
    }
}

bool GlitchFXAudioProcessor::isSupportedAudioFile(const juce::File& file) const
{
    if (!file.existsAsFile())
        return false;
    const auto ext = file.getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aif" || ext == ".aiff"
        || ext == ".flac" || ext == ".ogg" || ext == ".mp3";
}

juce::String GlitchFXAudioProcessor::getSupportedSampleWildcard() const
{
    return "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3";
}

bool GlitchFXAudioProcessor::loadSampleFromFile(const juce::File& file, bool autoSwitchToSample)
{
    if (!file.existsAsFile())
        return false;

    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (reader == nullptr || reader->lengthInSamples <= 32)
        return false;

    // Cap single sample length to 60 seconds to keep memory usage reasonable
    const int maxSamples = static_cast<int>(std::min<int64_t>(
        reader->lengthInSamples,
        static_cast<int64_t>(std::max(8000.0, reader->sampleRate) * 60.0)));

    if (maxSamples <= 32)
        return false;

    juce::AudioBuffer<float> temp(static_cast<int>(std::max<unsigned int>(1u, reader->numChannels)), maxSamples);
    if (!reader->read(&temp, 0, maxSamples, 0, true, true))
        return false;

    // Pick an inactive slot in our 4-slot ring
    int targetSlot = nextWriteSlot;
    if (targetSlot == activeSampleSlot.load(std::memory_order_acquire))
        targetSlot = (targetSlot + 1) % kNumSampleSlots;
    nextWriteSlot = (targetSlot + 1) % kNumSampleSlots;

    auto& slot = sampleSlots[static_cast<size_t>(targetSlot)];
    slot.left.resize(static_cast<size_t>(maxSamples));
    slot.right.resize(static_cast<size_t>(maxSamples));

    const float* srcL = temp.getReadPointer(0);
    const float* srcR = (temp.getNumChannels() > 1) ? temp.getReadPointer(1) : srcL;

    float peak = 0.0f;
    for (int i = 0; i < maxSamples; ++i)
    {
        slot.left[static_cast<size_t>(i)] = srcL[i];
        slot.right[static_cast<size_t>(i)] = srcR[i];
        peak = std::max(peak, std::max(std::fabs(srcL[i]), std::fabs(srcR[i])));
    }

    // Gentle normalization only if peak > 1.0 to avoid clipping
    if (peak > 1.0f)
    {
        const float inv = 0.98f / peak;
        for (int i = 0; i < maxSamples; ++i)
        {
            slot.left[static_cast<size_t>(i)] *= inv;
            slot.right[static_cast<size_t>(i)] *= inv;
        }
    }

    // Pre-compute downsampled waveform preview peaks for fast UI rendering
    slot.previewPeaks.fill(0.0f);
    for (int b = 0; b < kWaveformPreviewBins; ++b)
    {
        const int i0 = static_cast<int>((static_cast<int64_t>(b) * maxSamples) / kWaveformPreviewBins);
        const int i1 = std::max(i0 + 1, static_cast<int>((static_cast<int64_t>(b + 1) * maxSamples) / kWaveformPreviewBins));
        float binPeak = 0.0f;
        for (int i = i0; i < std::min(i1, maxSamples); ++i)
        {
            const float m = 0.5f * (std::fabs(slot.left[static_cast<size_t>(i)])
                                    + std::fabs(slot.right[static_cast<size_t>(i)]));
            if (m > binPeak)
                binPeak = m;
        }
        slot.previewPeaks[static_cast<size_t>(b)] = std::clamp(binPeak, 0.0f, 1.0f);
    }

    slot.sampleRate = reader->sampleRate;
    slot.numSamples = maxSamples;
    slot.fileName = file.getFileName();
    slot.fullPath = file.getFullPathName();

    // Publish atomically to the audio thread
    activeSampleSlot.store(targetSlot, std::memory_order_release);
    sampleVersion.fetch_add(1, std::memory_order_release);

    if (autoSwitchToSample)
    {
        if (auto* srcParam = apvts.getParameter(glitchfx::params::kSampleSource))
            srcParam->setValueNotifyingHost(1.0f);
    }

    return true;
}

void GlitchFXAudioProcessor::clearLoadedSample()
{
    activeSampleSlot.store(-1, std::memory_order_release);
    sampleVersion.fetch_add(1, std::memory_order_release);
    if (auto* srcParam = apvts.getParameter(glitchfx::params::kSampleSource))
        srcParam->setValueNotifyingHost(0.0f);
}

juce::String GlitchFXAudioProcessor::getLoadedSampleName() const
{
    const int idx = activeSampleSlot.load(std::memory_order_acquire);
    if (idx < 0 || idx >= kNumSampleSlots)
        return {};
    return sampleSlots[static_cast<size_t>(idx)].fileName;
}

juce::String GlitchFXAudioProcessor::getLoadedSamplePath() const
{
    const int idx = activeSampleSlot.load(std::memory_order_acquire);
    if (idx < 0 || idx >= kNumSampleSlots)
        return {};
    return sampleSlots[static_cast<size_t>(idx)].fullPath;
}

double GlitchFXAudioProcessor::getLoadedSampleDurationSeconds() const noexcept
{
    const int idx = activeSampleSlot.load(std::memory_order_acquire);
    if (idx < 0 || idx >= kNumSampleSlots)
        return 0.0;
    const auto& slot = sampleSlots[static_cast<size_t>(idx)];
    return slot.sampleRate > 1.0 ? (static_cast<double>(slot.numSamples) / slot.sampleRate) : 0.0;
}

void GlitchFXAudioProcessor::copySampleWaveformPeaks(std::array<float, kWaveformPreviewBins>& outPeaks) const noexcept
{
    const int idx = activeSampleSlot.load(std::memory_order_acquire);
    if (idx < 0 || idx >= kNumSampleSlots)
    {
        outPeaks.fill(0.0f);
        return;
    }
    outPeaks = sampleSlots[static_cast<size_t>(idx)].previewPeaks;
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

    const auto samplePath = getLoadedSamplePath();
    if (samplePath.isNotEmpty())
    {
        auto* smpXml = xml->createNewChildElement("GlitchSample");
        smpXml->setAttribute("path", samplePath);
    }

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

    juce::String savedSamplePath;
    if (auto* smpXml = xml->getChildByName("GlitchSample"))
    {
        savedSamplePath = smpXml->getStringAttribute("path");
        xml->removeChildElement(smpXml, true);
    }

    apvts.replaceState(juce::ValueTree::fromXml(*xml));

    if (savedSamplePath.isNotEmpty())
    {
        juce::File f(savedSamplePath);
        if (f.existsAsFile())
            loadSampleFromFile(f, false);
    }
}

juce::AudioProcessorEditor* GlitchFXAudioProcessor::createEditor()
{
    return new GlitchFXAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GlitchFXAudioProcessor();
}
