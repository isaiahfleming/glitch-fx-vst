#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "UI/GlitchLookAndFeel.h"

#include <memory>

class GlitchFXAudioProcessorEditor : public juce::AudioProcessorEditor,
                                     public juce::FileDragAndDropTarget,
                                     private juce::Timer
{
public:
    explicit GlitchFXAudioProcessorEditor(GlitchFXAudioProcessor&);
    ~GlitchFXAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    // FileDragAndDropTarget
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    void timerCallback() override;
    void configureKnob(juce::Slider& slider,
                       juce::Label& nameLabel,
                       juce::Label& valueLabel,
                       const juce::String& name,
                       juce::Colour accent,
                       bool isMacro = false,
                       bool isBipolar = false);
    void configurePowerPill(juce::ToggleButton& btn, juce::Colour accent);
    void refreshReadouts();
    void openSampleChooser();

    GlitchFXAudioProcessor& audioProcessor;
    glitchfx::ui::GlitchLookAndFeel lnf;

    // Header controls
    juce::ToggleButton tempoSyncButton { "TEMPO SYNC" };
    juce::TextButton randomizeButton   { "RANDOMIZE" };
    juce::Label bpmBadge;

    // Sample Drop Zone & Waveform Strip
    glitchfx::ui::SampleWaveformDisplay waveformDisplay;
    juce::TextButton loadSampleButton   { "LOAD" };
    juce::TextButton clearSampleButton  { "CLEAR" };
    juce::ToggleButton sampleSourceButton { "SAMPLE" };
    juce::ToggleButton sampleHoldButton   { "HOLD" };
    std::unique_ptr<juce::FileChooser> fileChooser;

    // Centerpiece macro knob + Dry/Wet
    juce::Slider glitchSlider;
    juce::Label glitchNameLabel;
    juce::Label glitchValueLabel;

    juce::Slider dryWetSlider;
    juce::Label dryWetName;
    juce::Label dryWetValue;

    // Left card: TIME & RHYTHM (with individual ON/OFF power pills)
    juce::Slider stutterSlider, gateSlider, sliceSlider;
    juce::Label stutterName, gateName, sliceName;
    juce::Label stutterValue, gateValue, sliceValue;
    juce::ToggleButton stutterEnableBtn, gateEnableBtn, sliceEnableBtn;

    // Right card: GRAIN & TEXTURE
    juce::Slider pitchSlider, densitySlider;
    juce::Label pitchName, densityName;
    juce::Label pitchValue, densityValue;
    juce::ToggleButton pitchEnableBtn;

    // Sample-to-Texture sub-panel
    juce::ToggleButton textureEnableBtn;
    juce::Slider texLengthSlider, texDensitySlider, texModeSlider;
    juce::Label texLengthName, texDensityName, texModeName;
    juce::Label texLengthValue, texDensityValue, texModeZoneBadge;

    // Live visualizers
    glitchfx::ui::GatePatternVisualizer gateViz;
    glitchfx::ui::SlicePatternVisualizer sliceViz;
    juce::Label gateVizTitle;
    juce::Label sliceVizTitle;

    // APVTS Attachments
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<SliderAttachment> glitchAtt;
    std::unique_ptr<SliderAttachment> stutterAtt;
    std::unique_ptr<SliderAttachment> gateAtt;
    std::unique_ptr<SliderAttachment> sliceAtt;
    std::unique_ptr<SliderAttachment> pitchAtt;
    std::unique_ptr<SliderAttachment> densityAtt;
    std::unique_ptr<SliderAttachment> dryWetAtt;
    std::unique_ptr<ButtonAttachment> tempoSyncAtt;

    std::unique_ptr<ButtonAttachment> stutterEnableAtt;
    std::unique_ptr<ButtonAttachment> gateEnableAtt;
    std::unique_ptr<ButtonAttachment> sliceEnableAtt;
    std::unique_ptr<ButtonAttachment> pitchEnableAtt;
    std::unique_ptr<ButtonAttachment> textureEnableAtt;

    std::unique_ptr<SliderAttachment> texModeAtt;
    std::unique_ptr<SliderAttachment> texLengthAtt;
    std::unique_ptr<SliderAttachment> texDensityAtt;

    std::unique_ptr<ButtonAttachment> sampleSourceAtt;
    std::unique_ptr<ButtonAttachment> sampleHoldAtt;

    glitchfx::dsp::PatternSnapshot cachedPattern;
    uint32_t cachedPatternVersion = 0;
    uint32_t cachedSampleVersion = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GlitchFXAudioProcessorEditor)
};
