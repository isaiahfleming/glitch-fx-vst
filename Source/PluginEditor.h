#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "UI/GlitchLookAndFeel.h"

class GlitchFXAudioProcessorEditor : public juce::AudioProcessorEditor,
                                     private juce::Timer
{
public:
    explicit GlitchFXAudioProcessorEditor(GlitchFXAudioProcessor&);
    ~GlitchFXAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void configureKnob(juce::Slider& slider,
                       juce::Label& nameLabel,
                       juce::Label& valueLabel,
                       const juce::String& name,
                       juce::Colour accent,
                       bool isMacro = false,
                       bool isBipolar = false);
    void refreshReadouts();

    GlitchFXAudioProcessor& audioProcessor;
    glitchfx::ui::GlitchLookAndFeel lnf;

    // Header controls
    juce::ToggleButton tempoSyncButton { "TEMPO SYNC" };
    juce::TextButton randomizeButton   { "RANDOMIZE" };
    juce::Label bpmBadge;

    // Centerpiece macro knob
    juce::Slider glitchSlider;
    juce::Label glitchNameLabel;
    juce::Label glitchValueLabel;

    // Secondary knobs (3 left, 3 right)
    juce::Slider stutterSlider, gateSlider, sliceSlider;
    juce::Slider pitchSlider, densitySlider, dryWetSlider;

    juce::Label stutterName, gateName, sliceName;
    juce::Label pitchName, densityName, dryWetName;

    juce::Label stutterValue, gateValue, sliceValue;
    juce::Label pitchValue, densityValue, dryWetValue;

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

    glitchfx::dsp::PatternSnapshot cachedPattern;
    uint32_t cachedPatternVersion = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GlitchFXAudioProcessorEditor)
};
