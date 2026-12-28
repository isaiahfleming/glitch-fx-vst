#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "DSP/GlitchDSPChain.h"

#include <array>
#include <atomic>
#include <string>
#include <vector>

namespace glitchfx::params
{
    inline constexpr const char* kGlitch         = "glitch";
    inline constexpr const char* kStutter        = "stutter";
    inline constexpr const char* kGate           = "gate";
    inline constexpr const char* kSlice          = "slice";
    inline constexpr const char* kPitch          = "pitch";
    inline constexpr const char* kDensity        = "density";
    inline constexpr const char* kDryWet         = "dryWet";
    inline constexpr const char* kTempoSync      = "tempoSync";

    // v2.0 Per-effect independent enable toggles
    inline constexpr const char* kStutterEnable  = "stutterEnable";
    inline constexpr const char* kGateEnable     = "gateEnable";
    inline constexpr const char* kSliceEnable    = "sliceEnable";
    inline constexpr const char* kPitchEnable    = "pitchEnable";
    inline constexpr const char* kTextureEnable  = "textureEnable";

    // v2.0 Sample-to-Texture controls
    inline constexpr const char* kTextureMode    = "textureMode";
    inline constexpr const char* kTextureLength  = "textureLength";
    inline constexpr const char* kTextureDensity = "textureDensity";

    // v2.0 Sample input controls
    inline constexpr const char* kSampleSource   = "sampleSource";
    inline constexpr const char* kSampleHold     = "sampleHold";
}

class GlitchFXAudioProcessor : public juce::AudioProcessor
{
public:
    static constexpr int kWaveformPreviewBins = 256;

    GlitchFXAudioProcessor();
    ~GlitchFXAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
   #endif

    using juce::AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Init"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // UI/Message-thread helpers
    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    glitchfx::dsp::PatternSnapshot randomizePatterns();
    glitchfx::dsp::PatternSnapshot getActivePatterns() const noexcept { return dspChain.getActivePatterns(); }
    uint32_t getPatternVersion() const noexcept { return dspChain.getPatternVersion(); }
    const glitchfx::dsp::VisualTelemetry& getTelemetry() const noexcept { return dspChain.getTelemetry(); }

    // v2.0 Lock-free sample loading (message thread -> audio thread)
    bool loadSampleFromFile(const juce::File& file, bool autoSwitchToSample = true);
    void clearLoadedSample();
    bool hasLoadedSample() const noexcept { return activeSampleSlot.load(std::memory_order_acquire) >= 0; }
    uint32_t getSampleVersion() const noexcept { return sampleVersion.load(std::memory_order_acquire); }
    juce::String getLoadedSampleName() const;
    juce::String getLoadedSamplePath() const;
    double getLoadedSampleDurationSeconds() const noexcept;
    void copySampleWaveformPeaks(std::array<float, kWaveformPreviewBins>& outPeaks) const noexcept;
    juce::String getSupportedSampleWildcard() const;
    bool isSupportedAudioFile(const juce::File& file) const;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    struct SampleSlot
    {
        std::vector<float> left;
        std::vector<float> right;
        double sampleRate = 48000.0;
        int numSamples = 0;
        juce::String fileName;
        juce::String fullPath;
        std::array<float, kWaveformPreviewBins> previewPeaks{};
    };

    glitchfx::dsp::GlitchParams readCurrentParams() const noexcept;

    juce::AudioProcessorValueTreeState apvts;
    glitchfx::dsp::GlitchDSPChain dspChain;
    juce::AudioBuffer<float> monoScratch;

    // Lock-free 4-slot sample ring (message thread writes inactive slot, flips atomic index)
    static constexpr int kNumSampleSlots = 4;
    std::array<SampleSlot, kNumSampleSlots> sampleSlots;
    std::atomic<int> activeSampleSlot{ -1 };
    int nextWriteSlot = 0;
    std::atomic<uint32_t> sampleVersion{ 1 };
    juce::AudioFormatManager formatManager;

    // Audio-thread MIDI tracking
    int midiNotesHeld = 0;
    double midiPitchRatio = 1.0;

    // Cached atomic parameter pointers (no string lookup on audio thread)
    std::atomic<float>* pGlitch         = nullptr;
    std::atomic<float>* pStutter        = nullptr;
    std::atomic<float>* pGate           = nullptr;
    std::atomic<float>* pSlice          = nullptr;
    std::atomic<float>* pPitch          = nullptr;
    std::atomic<float>* pDensity        = nullptr;
    std::atomic<float>* pDryWet         = nullptr;
    std::atomic<float>* pTempoSync      = nullptr;

    std::atomic<float>* pStutterEnable  = nullptr;
    std::atomic<float>* pGateEnable     = nullptr;
    std::atomic<float>* pSliceEnable    = nullptr;
    std::atomic<float>* pPitchEnable    = nullptr;
    std::atomic<float>* pTextureEnable  = nullptr;

    std::atomic<float>* pTextureMode    = nullptr;
    std::atomic<float>* pTextureLength  = nullptr;
    std::atomic<float>* pTextureDensity = nullptr;

    std::atomic<float>* pSampleSource   = nullptr;
    std::atomic<float>* pSampleHold     = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GlitchFXAudioProcessor)
};
