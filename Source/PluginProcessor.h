#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/GlitchDSPChain.h"

class GlitchFXAudioProcessor : public juce::AudioProcessor
{
public:
    GlitchFXAudioProcessor();
    ~GlitchFXAudioProcessor() override = default;

    //==============================================================================
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==============================================================================
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }

    //==============================================================================
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    //==============================================================================
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    //==============================================================================
    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    const juce::AudioProcessorValueTreeState& getAPVTS() const noexcept { return apvts; }

    glitchfx::dsp::PatternSnapshot randomizePatterns();
    glitchfx::dsp::PatternSnapshot getActivePatterns() const noexcept { return dspChain.getActivePatterns(); }
    uint32_t getPatternVersion() const noexcept { return dspChain.getPatternVersion(); }
    const glitchfx::dsp::VisualTelemetry& getTelemetry() const noexcept { return dspChain.getTelemetry(); }

    static juce::String getStutterDisplayText(float normValue, bool tempoSync);
    static int getSliceCountFromChoiceIndex(int idx) noexcept;

    // Parameter IDs
    static constexpr const char* kParamGlitch    = "glitch";
    static constexpr const char* kParamStutter   = "stutter";
    static constexpr const char* kParamGate      = "gate";
    static constexpr const char* kParamSlice     = "slice";
    static constexpr const char* kParamPitch     = "pitch";
    static constexpr const char* kParamDensity   = "density";
    static constexpr const char* kParamDryWet    = "dryWet";
    static constexpr const char* kParamTempoSync = "tempoSync";

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    glitchfx::dsp::GlitchParams readCurrentParams() const noexcept;

    juce::AudioProcessorValueTreeState apvts;
    glitchfx::dsp::GlitchDSPChain dspChain;
    juce::AudioBuffer<float> monoScratch;

    std::atomic<float>* pGlitch    = nullptr;
    std::atomic<float>* pStutter   = nullptr;
    std::atomic<float>* pGate      = nullptr;
    std::atomic<float>* pSlice     = nullptr;
    std::atomic<float>* pPitch     = nullptr;
    std::atomic<float>* pDensity   = nullptr;
    std::atomic<float>* pDryWet    = nullptr;
    std::atomic<float>* pTempoSync = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GlitchFXAudioProcessor)
};
