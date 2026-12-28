#include "PluginEditor.h"

#include <cmath>

using namespace glitchfx::ui;

GlitchFXAudioProcessorEditor::GlitchFXAudioProcessorEditor(GlitchFXAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setLookAndFeel(&lnf);
    setSize(960, 680);

    // Header controls
    tempoSyncButton.getProperties().set("accentColour", static_cast<juce::int64>(Palette::cyan.getARGB()));
    addAndMakeVisible(tempoSyncButton);

    randomizeButton.getProperties().set("accentColour", static_cast<juce::int64>(Palette::violet.getARGB()));
    randomizeButton.onClick = [this] {
        audioProcessor.randomizePatterns();
        cachedPatternVersion = 0;
    };
    addAndMakeVisible(randomizeButton);

    bpmBadge.setJustificationType(juce::Justification::centred);
    bpmBadge.setFont(juce::FontOptions(11.5f).withStyle("Bold"));
    bpmBadge.setColour(juce::Label::textColourId, Palette::cyan);
    bpmBadge.setColour(juce::Label::backgroundColourId, Palette::cardBg);
    addAndMakeVisible(bpmBadge);

    // Sample Drop Zone & Waveform Strip
    addAndMakeVisible(waveformDisplay);

    loadSampleButton.getProperties().set("accentColour", static_cast<juce::int64>(Palette::cyan.getARGB()));
    loadSampleButton.onClick = [this] { openSampleChooser(); };
    addAndMakeVisible(loadSampleButton);

    clearSampleButton.getProperties().set("accentColour", static_cast<juce::int64>(Palette::coral.getARGB()));
    clearSampleButton.onClick = [this] { audioProcessor.clearLoadedSample(); };
    addAndMakeVisible(clearSampleButton);

    sampleSourceButton.getProperties().set("accentColour", static_cast<juce::int64>(Palette::cyan.getARGB()));
    addAndMakeVisible(sampleSourceButton);

    sampleHoldButton.getProperties().set("accentColour", static_cast<juce::int64>(Palette::amber.getARGB()));
    addAndMakeVisible(sampleHoldButton);

    // Centerpiece GLITCH macro knob + Dry/Wet
    configureKnob(glitchSlider, glitchNameLabel, glitchValueLabel, "GLITCH", Palette::cyan, true, false);
    configureKnob(dryWetSlider, dryWetName, dryWetValue, "DRY / WET", Palette::emerald);

    // Left card knobs + power pills
    configureKnob(stutterSlider, stutterName, stutterValue, "STUTTER", Palette::coral);
    configureKnob(gateSlider, gateName, gateValue, "GATE", Palette::amber);
    configureKnob(sliceSlider, sliceName, sliceValue, "SLICE", Palette::emerald);

    configurePowerPill(stutterEnableBtn, Palette::coral);
    configurePowerPill(gateEnableBtn, Palette::amber);
    configurePowerPill(sliceEnableBtn, Palette::emerald);

    // Right card knobs + power pills
    configureKnob(pitchSlider, pitchName, pitchValue, "PITCH", Palette::violet, false, true);
    configureKnob(densitySlider, densityName, densityValue, "DENSITY", Palette::cyan);
    configurePowerPill(pitchEnableBtn, Palette::violet);

    // Sample-to-Texture sub-panel
    configurePowerPill(textureEnableBtn, Palette::cyan);
    configureKnob(texLengthSlider, texLengthName, texLengthValue, "TEX LENGTH", Palette::cyan);
    configureKnob(texDensitySlider, texDensityName, texDensityValue, "TEX DENSITY", Palette::violet);

    texModeSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    texModeSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    addAndMakeVisible(texModeSlider);

    texModeName.setText("GLITCH  <--->  PAD", juce::dontSendNotification);
    texModeName.setJustificationType(juce::Justification::centredLeft);
    texModeName.setFont(juce::FontOptions(10.0f).withStyle("Bold"));
    texModeName.setColour(juce::Label::textColourId, Palette::textMuted);
    addAndMakeVisible(texModeName);

    texModeZoneBadge.setJustificationType(juce::Justification::centred);
    texModeZoneBadge.setFont(juce::FontOptions(10.0f).withStyle("Bold"));
    texModeZoneBadge.setColour(juce::Label::textColourId, Palette::cyan);
    texModeZoneBadge.setColour(juce::Label::backgroundColourId, Palette::bgDark);
    addAndMakeVisible(texModeZoneBadge);

    // Visualizers
    gateVizTitle.setText("16-STEP GATE PATTERN", juce::dontSendNotification);
    gateVizTitle.setJustificationType(juce::Justification::centredLeft);
    gateVizTitle.setFont(juce::FontOptions(10.5f).withStyle("Bold"));
    gateVizTitle.setColour(juce::Label::textColourId, Palette::textMuted);
    addAndMakeVisible(gateVizTitle);
    addAndMakeVisible(gateViz);

    sliceVizTitle.setText("SLICE ORDER & FREEZE", juce::dontSendNotification);
    sliceVizTitle.setJustificationType(juce::Justification::centredLeft);
    sliceVizTitle.setFont(juce::FontOptions(10.5f).withStyle("Bold"));
    sliceVizTitle.setColour(juce::Label::textColourId, Palette::textMuted);
    addAndMakeVisible(sliceVizTitle);
    addAndMakeVisible(sliceViz);

    // Attach all 18 APVTS parameters
    auto& apvts = audioProcessor.getAPVTS();
    glitchAtt        = std::make_unique<SliderAttachment>(apvts, glitchfx::params::kGlitch, glitchSlider);
    stutterAtt       = std::make_unique<SliderAttachment>(apvts, glitchfx::params::kStutter, stutterSlider);
    gateAtt          = std::make_unique<SliderAttachment>(apvts, glitchfx::params::kGate, gateSlider);
    sliceAtt         = std::make_unique<SliderAttachment>(apvts, glitchfx::params::kSlice, sliceSlider);
    pitchAtt         = std::make_unique<SliderAttachment>(apvts, glitchfx::params::kPitch, pitchSlider);
    densityAtt       = std::make_unique<SliderAttachment>(apvts, glitchfx::params::kDensity, densitySlider);
    dryWetAtt        = std::make_unique<SliderAttachment>(apvts, glitchfx::params::kDryWet, dryWetSlider);
    tempoSyncAtt     = std::make_unique<ButtonAttachment>(apvts, glitchfx::params::kTempoSync, tempoSyncButton);

    stutterEnableAtt = std::make_unique<ButtonAttachment>(apvts, glitchfx::params::kStutterEnable, stutterEnableBtn);
    gateEnableAtt    = std::make_unique<ButtonAttachment>(apvts, glitchfx::params::kGateEnable, gateEnableBtn);
    sliceEnableAtt   = std::make_unique<ButtonAttachment>(apvts, glitchfx::params::kSliceEnable, sliceEnableBtn);
    pitchEnableAtt   = std::make_unique<ButtonAttachment>(apvts, glitchfx::params::kPitchEnable, pitchEnableBtn);
    textureEnableAtt = std::make_unique<ButtonAttachment>(apvts, glitchfx::params::kTextureEnable, textureEnableBtn);

    texModeAtt       = std::make_unique<SliderAttachment>(apvts, glitchfx::params::kTextureMode, texModeSlider);
    texLengthAtt     = std::make_unique<SliderAttachment>(apvts, glitchfx::params::kTextureLength, texLengthSlider);
    texDensityAtt    = std::make_unique<SliderAttachment>(apvts, glitchfx::params::kTextureDensity, texDensitySlider);

    sampleSourceAtt  = std::make_unique<ButtonAttachment>(apvts, glitchfx::params::kSampleSource, sampleSourceButton);
    sampleHoldAtt    = std::make_unique<ButtonAttachment>(apvts, glitchfx::params::kSampleHold, sampleHoldButton);

    cachedPattern = audioProcessor.getActivePatterns();
    cachedPatternVersion = audioProcessor.getPatternVersion();
    cachedSampleVersion = 0;

    refreshReadouts();
    startTimerHz(30);
}

GlitchFXAudioProcessorEditor::~GlitchFXAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void GlitchFXAudioProcessorEditor::configureKnob(juce::Slider& slider,
                                                 juce::Label& nameLabel,
                                                 juce::Label& valueLabel,
                                                 const juce::String& name,
                                                 juce::Colour accent,
                                                 bool isMacro,
                                                 bool isBipolar)
{
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    slider.getProperties().set("accentColour", static_cast<juce::int64>(accent.getARGB()));
    slider.getProperties().set("isMacro", isMacro);
    slider.getProperties().set("isBipolar", isBipolar);
    addAndMakeVisible(slider);

    nameLabel.setText(name, juce::dontSendNotification);
    nameLabel.setJustificationType(juce::Justification::centred);
    nameLabel.setFont(juce::FontOptions(isMacro ? 14.0f : 10.5f).withStyle("Bold"));
    nameLabel.setColour(juce::Label::textColourId, isMacro ? Palette::textPrimary : Palette::textMuted);
    addAndMakeVisible(nameLabel);

    valueLabel.setJustificationType(juce::Justification::centred);
    valueLabel.setFont(juce::FontOptions(isMacro ? 16.0f : 11.0f).withStyle("Bold"));
    valueLabel.setColour(juce::Label::textColourId, isMacro ? accent : Palette::textPrimary);
    valueLabel.setColour(juce::Label::backgroundColourId, isMacro ? juce::Colours::transparentBlack : Palette::bgDark);
    addAndMakeVisible(valueLabel);
}

void GlitchFXAudioProcessorEditor::configurePowerPill(juce::ToggleButton& btn, juce::Colour accent)
{
    btn.getProperties().set("isPowerPill", true);
    btn.getProperties().set("accentColour", static_cast<juce::int64>(accent.getARGB()));
    addAndMakeVisible(btn);
}

void GlitchFXAudioProcessorEditor::openSampleChooser()
{
    fileChooser = std::make_unique<juce::FileChooser>(
        "Load Audio Sample for Glitch FX Texture Engine",
        juce::File{},
        audioProcessor.getSupportedSampleWildcard());

    constexpr auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    fileChooser->launchAsync(chooserFlags, [this](const juce::FileChooser& fc) {
        const auto file = fc.getResult();
        if (file.existsAsFile())
            audioProcessor.loadSampleFromFile(file, true);
    });
}

bool GlitchFXAudioProcessorEditor::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        if (audioProcessor.isSupportedAudioFile(juce::File(f)))
            return true;
    }
    return false;
}

void GlitchFXAudioProcessorEditor::fileDragEnter(const juce::StringArray&, int, int)
{
    waveformDisplay.setDragOver(true);
}

void GlitchFXAudioProcessorEditor::fileDragExit(const juce::StringArray&)
{
    waveformDisplay.setDragOver(false);
}

void GlitchFXAudioProcessorEditor::filesDropped(const juce::StringArray& files, int, int)
{
    waveformDisplay.setDragOver(false);
    for (const auto& f : files)
    {
        juce::File file(f);
        if (audioProcessor.isSupportedAudioFile(file))
        {
            audioProcessor.loadSampleFromFile(file, true);
            break;
        }
    }
}

void GlitchFXAudioProcessorEditor::paint(juce::Graphics& g)
{
    juce::ColourGradient bg(Palette::bgMid, 0.0f, 0.0f, Palette::bgDark, 0.0f, static_cast<float>(getHeight()), false);
    g.setGradientFill(bg);
    g.fillAll();

    // Header bar background
    const auto headerRect = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(getWidth()), 56.0f);
    g.setColour(Palette::bgDark.withAlpha(0.92f));
    g.fillRect(headerRect);
    g.setColour(Palette::cardBorder);
    g.drawHorizontalLine(56, 0.0f, static_cast<float>(getWidth()));

    // Brand title + v2.0 badge
    g.setColour(Palette::textPrimary);
    g.setFont(juce::FontOptions(22.0f).withStyle("Bold"));
    g.drawText("GLITCH FX", 20, 8, 125, 24, juce::Justification::centredLeft);

    const auto verPill = juce::Rectangle<float>(146.0f, 11.0f, 40.0f, 18.0f);
    g.setColour(Palette::cyan.withAlpha(0.18f));
    g.fillRoundedRectangle(verPill, 4.0f);
    g.setColour(Palette::cyan);
    g.drawRoundedRectangle(verPill, 4.0f, 1.0f);
    g.setFont(juce::FontOptions(10.0f).withStyle("Bold"));
    g.drawText("v2.0", verPill.toNearestInt(), juce::Justification::centred);

    g.setColour(Palette::textMuted);
    g.setFont(juce::FontOptions(10.0f).withStyle("Bold"));
    g.drawText("GRANULAR GLITCH & SAMPLE-TO-TEXTURE ENGINE", 20, 34, 340, 14, juce::Justification::centredLeft);

    // Sample drop zone card container
    const auto sampleCard = juce::Rectangle<float>(20.0f, 64.0f, 920.0f, 88.0f);
    g.setColour(Palette::cardBg);
    g.fillRoundedRectangle(sampleCard, 10.0f);
    g.setColour(Palette::cardBorder);
    g.drawRoundedRectangle(sampleCard, 10.0f, 1.1f);

    // Main 3-column control deck cards
    auto drawCard = [&](juce::Rectangle<float> r, const juce::String& heading, juce::Colour accent) {
        g.setColour(Palette::cardBg);
        g.fillRoundedRectangle(r, 10.0f);
        g.setColour(accent.withAlpha(0.30f));
        g.drawRoundedRectangle(r, 10.0f, 1.2f);
        g.setColour(Palette::textMuted);
        g.setFont(juce::FontOptions(10.0f).withStyle("Bold"));
        g.drawText(heading, r.withHeight(24.0f).reduced(12.0f, 4.0f).toNearestInt(),
                   juce::Justification::centredLeft);
    };

    drawCard({ 20.0f,  162.0f, 288.0f, 370.0f }, "TIME & RHYTHM",   Palette::coral);
    drawCard({ 320.0f, 162.0f, 320.0f, 370.0f }, "MACRO ENGINE",    Palette::cyan);
    drawCard({ 652.0f, 162.0f, 288.0f, 370.0f }, "GRAIN & TEXTURE", Palette::violet);

    // Nested SAMPLE-TO-TEXTURE sub-panel inside right card
    const auto texSubCard = juce::Rectangle<float>(662.0f, 336.0f, 268.0f, 186.0f);
    g.setColour(Palette::subCardBg);
    g.fillRoundedRectangle(texSubCard, 8.0f);
    g.setColour(textureEnableBtn.getToggleState() ? Palette::cyan.withAlpha(0.45f) : Palette::cardBorder);
    g.drawRoundedRectangle(texSubCard, 8.0f, 1.2f);

    g.setColour(textureEnableBtn.getToggleState() ? Palette::cyan : Palette::textMuted);
    g.setFont(juce::FontOptions(10.0f).withStyle("Bold"));
    g.drawText("SAMPLE-TO-TEXTURE", 672, 342, 165, 18, juce::Justification::centredLeft);

    // Bottom visualizer deck card
    const auto vizCard = juce::Rectangle<float>(20.0f, 544.0f, 920.0f, 122.0f);
    g.setColour(Palette::cardBg);
    g.fillRoundedRectangle(vizCard, 10.0f);
    g.setColour(Palette::cardBorder);
    g.drawRoundedRectangle(vizCard, 10.0f, 1.1f);
}

void GlitchFXAudioProcessorEditor::resized()
{
    // Header controls (right-aligned)
    randomizeButton.setBounds(getWidth() - 122, 13, 102, 30);
    tempoSyncButton.setBounds(getWidth() - 252, 13, 120, 30);
    bpmBadge.setBounds(getWidth() - 390, 13, 128, 30);

    // Sample Drop Zone & Waveform Strip (y: 64..152)
    waveformDisplay.setBounds(28, 72, 650, 72);
    loadSampleButton.setBounds(690, 73, 114, 32);
    clearSampleButton.setBounds(812, 73, 118, 32);
    sampleSourceButton.setBounds(690, 111, 114, 32);
    sampleHoldButton.setBounds(812, 111, 118, 32);

    // Helper for placing a knob with an optional ON/OFF power pill beside its title
    auto placeModuleKnob = [](int cx, int topY, int knobSize,
                              juce::Slider& s, juce::Label& name, juce::Label& val,
                              juce::ToggleButton* powerPill) {
        if (powerPill != nullptr)
        {
            name.setJustificationType(juce::Justification::centredLeft);
            name.setBounds(cx - 58, topY, 68, 18);
            powerPill->setBounds(cx + 12, topY, 46, 18);
        }
        else
        {
            name.setJustificationType(juce::Justification::centred);
            name.setBounds(cx - 54, topY, 108, 18);
        }
        s.setBounds(cx - knobSize / 2, topY + 20, knobSize, knobSize);
        val.setBounds(cx - 42, topY + 22 + knobSize, 84, 19);
    };

    // Left Card: TIME & RHYTHM (x: 20..308, y: 162..532)
    placeModuleKnob(92,  194, 92, stutterSlider, stutterName, stutterValue, &stutterEnableBtn);
    placeModuleKnob(236, 194, 92, gateSlider,    gateName,    gateValue,    &gateEnableBtn);
    placeModuleKnob(164, 366, 92, sliceSlider,   sliceName,   sliceValue,   &sliceEnableBtn);

    // Center Card: MACRO ENGINE (x: 320..640, y: 162..532)
    glitchNameLabel.setBounds(400, 182, 160, 20);
    glitchSlider.setBounds(372, 198, 216, 216);
    glitchValueLabel.setBounds(420, 410, 120, 24);

    // DRY/WET anchored neatly below GLITCH dial
    dryWetName.setJustificationType(juce::Justification::centredRight);
    dryWetName.setBounds(340, 468, 90, 20);
    dryWetSlider.setBounds(442, 444, 72, 72);
    dryWetValue.setBounds(524, 468, 76, 22);

    // Right Card: GRAIN & TEXTURE (x: 652..940, y: 162..532)
    placeModuleKnob(724, 190, 82, pitchSlider,   pitchName,   pitchValue,   &pitchEnableBtn);
    placeModuleKnob(868, 190, 82, densitySlider, densityName, densityValue, nullptr);

    // Nested SAMPLE-TO-TEXTURE sub-panel (x: 662..930, y: 336..522)
    textureEnableBtn.setBounds(874, 342, 48, 18);
    placeModuleKnob(730, 366, 58, texLengthSlider,  texLengthName,  texLengthValue,  nullptr);
    placeModuleKnob(862, 366, 58, texDensitySlider, texDensityName, texDensityValue, nullptr);

    texModeName.setBounds(672, 470, 140, 16);
    texModeZoneBadge.setBounds(844, 469, 76, 18);
    texModeSlider.setBounds(670, 490, 252, 26);

    // Bottom Visualizer Deck (y: 544..666)
    gateVizTitle.setBounds(32, 552, 260, 16);
    gateViz.setBounds(32, 572, 440, 82);

    sliceVizTitle.setBounds(488, 552, 260, 16);
    sliceViz.setBounds(488, 572, 440, 82);
}

void GlitchFXAudioProcessorEditor::refreshReadouts()
{
    const auto& apvts = audioProcessor.getAPVTS();
    const bool syncOn     = (*apvts.getRawParameterValue(glitchfx::params::kTempoSync)) >= 0.5f;
    const float macroPct  = *apvts.getRawParameterValue(glitchfx::params::kGlitch);
    const float stutter   = *apvts.getRawParameterValue(glitchfx::params::kStutter) * 0.01f;
    const float gatePct   = *apvts.getRawParameterValue(glitchfx::params::kGate);
    const int sliceIdx    = static_cast<int>(std::round(*apvts.getRawParameterValue(glitchfx::params::kSlice)));
    const float pitchSt   = *apvts.getRawParameterValue(glitchfx::params::kPitch);
    const float densPct   = *apvts.getRawParameterValue(glitchfx::params::kDensity);
    const float dryWetPct = *apvts.getRawParameterValue(glitchfx::params::kDryWet);

    const bool stutterOn  = (*apvts.getRawParameterValue(glitchfx::params::kStutterEnable)) >= 0.5f;
    const bool gateOn     = (*apvts.getRawParameterValue(glitchfx::params::kGateEnable)) >= 0.5f;
    const bool sliceOn    = (*apvts.getRawParameterValue(glitchfx::params::kSliceEnable)) >= 0.5f;
    const bool pitchOn    = (*apvts.getRawParameterValue(glitchfx::params::kPitchEnable)) >= 0.5f;
    const bool texOn      = (*apvts.getRawParameterValue(glitchfx::params::kTextureEnable)) >= 0.5f;

    const float texModePct = *apvts.getRawParameterValue(glitchfx::params::kTextureMode);
    const float texLenPct  = *apvts.getRawParameterValue(glitchfx::params::kTextureLength);
    const float texDenPct  = *apvts.getRawParameterValue(glitchfx::params::kTextureDensity);
    const bool sampleSrc   = (*apvts.getRawParameterValue(glitchfx::params::kSampleSource)) >= 0.5f;

    glitchValueLabel.setText(juce::String(static_cast<int>(std::round(macroPct))) + "%", juce::dontSendNotification);

    if (syncOn)
    {
        static constexpr const char* kDivLabels[5] = { "1/64", "1/32", "1/16", "1/8", "1/4" };
        const int divIdx = glitchfx::dsp::TimingClock::getStutterSubdivisionIndex(stutter);
        stutterValue.setText(kDivLabels[divIdx], juce::dontSendNotification);
    }
    else
    {
        const double ms = 15.0 * std::pow(500.0 / 15.0, static_cast<double>(std::clamp(stutter, 0.0f, 1.0f)));
        stutterValue.setText(juce::String(static_cast<int>(std::round(ms))) + " ms", juce::dontSendNotification);
    }

    gateValue.setText(juce::String(static_cast<int>(std::round(gatePct))) + "%", juce::dontSendNotification);
    sliceValue.setText(juce::String(glitchfx::dsp::TimingClock::getSliceCountFromIndex(sliceIdx)) + " slices",
                       juce::dontSendNotification);

    const auto pitchStr = (pitchSt > 0.05f ? "+" : "") + juce::String(pitchSt, 1) + " st";
    pitchValue.setText(pitchStr, juce::dontSendNotification);
    densityValue.setText(juce::String(static_cast<int>(std::round(densPct))) + "%", juce::dontSendNotification);
    dryWetValue.setText(juce::String(static_cast<int>(std::round(dryWetPct))) + "%", juce::dontSendNotification);

    texLengthValue.setText(juce::String(static_cast<int>(std::round(texLenPct))) + "%", juce::dontSendNotification);
    texDensityValue.setText(juce::String(static_cast<int>(std::round(texDenPct))) + "%", juce::dontSendNotification);

    if (texModePct < 35.0f)
    {
        texModeZoneBadge.setText("GLITCH", juce::dontSendNotification);
        texModeZoneBadge.setColour(juce::Label::textColourId, Palette::coral);
    }
    else if (texModePct < 70.0f)
    {
        texModeZoneBadge.setText("HYBRID", juce::dontSendNotification);
        texModeZoneBadge.setColour(juce::Label::textColourId, Palette::violet);
    }
    else
    {
        texModeZoneBadge.setText("PAD", juce::dontSendNotification);
        texModeZoneBadge.setColour(juce::Label::textColourId, Palette::cyan);
    }

    sampleSourceButton.setButtonText(sampleSrc ? "SAMPLE" : "TRACK");

    // Visually dim disabled modules so the active signal chain is immediately clear
    stutterSlider.setAlpha(stutterOn ? 1.0f : 0.32f);
    stutterValue.setAlpha(stutterOn ? 1.0f : 0.40f);

    gateSlider.setAlpha(gateOn ? 1.0f : 0.32f);
    gateValue.setAlpha(gateOn ? 1.0f : 0.40f);

    sliceSlider.setAlpha(sliceOn ? 1.0f : 0.32f);
    sliceValue.setAlpha(sliceOn ? 1.0f : 0.40f);

    pitchSlider.setAlpha(pitchOn ? 1.0f : 0.32f);
    pitchValue.setAlpha(pitchOn ? 1.0f : 0.40f);
    densitySlider.setAlpha(pitchOn ? 1.0f : 0.45f);
    densityValue.setAlpha(pitchOn ? 1.0f : 0.50f);

    const float texAlpha = texOn ? 1.0f : 0.32f;
    texLengthSlider.setAlpha(texAlpha);
    texLengthValue.setAlpha(texOn ? 1.0f : 0.40f);
    texDensitySlider.setAlpha(texAlpha);
    texDensityValue.setAlpha(texOn ? 1.0f : 0.40f);
    texModeSlider.setAlpha(texAlpha);
    texModeZoneBadge.setAlpha(texOn ? 1.0f : 0.40f);

    const auto& tel = audioProcessor.getTelemetry();
    const float bpm = tel.currentBpm.load(std::memory_order_relaxed);
    bpmBadge.setText(juce::String(bpm, 1) + (syncOn ? " BPM · SYNC" : " BPM · FREE"),
                     juce::dontSendNotification);
}

void GlitchFXAudioProcessorEditor::timerCallback()
{
    refreshReadouts();

    const uint32_t patVer = audioProcessor.getPatternVersion();
    if (patVer != cachedPatternVersion)
    {
        cachedPattern = audioProcessor.getActivePatterns();
        cachedPatternVersion = patVer;
    }

    const uint32_t smpVer = audioProcessor.getSampleVersion();
    if (smpVer != cachedSampleVersion)
    {
        std::array<float, SampleWaveformDisplay::kPreviewBins> peaks{};
        audioProcessor.copySampleWaveformPeaks(peaks);
        waveformDisplay.setSampleData(audioProcessor.hasLoadedSample(),
                                      audioProcessor.getLoadedSampleName(),
                                      audioProcessor.getLoadedSampleDurationSeconds(),
                                      peaks);
        cachedSampleVersion = smpVer;
    }

    const auto& apvts = audioProcessor.getAPVTS();
    const float macro     = *apvts.getRawParameterValue(glitchfx::params::kGlitch) * 0.01f;
    const float gate      = *apvts.getRawParameterValue(glitchfx::params::kGate) * 0.01f;
    const int sliceIdx    = static_cast<int>(std::round(*apvts.getRawParameterValue(glitchfx::params::kSlice)));
    const int numSlices   = glitchfx::dsp::TimingClock::getSliceCountFromIndex(sliceIdx);
    const bool gateOn     = (*apvts.getRawParameterValue(glitchfx::params::kGateEnable)) >= 0.5f;
    const bool sliceOn    = (*apvts.getRawParameterValue(glitchfx::params::kSliceEnable)) >= 0.5f;
    const bool texOn      = (*apvts.getRawParameterValue(glitchfx::params::kTextureEnable)) >= 0.5f;
    const bool sampleSrc  = (*apvts.getRawParameterValue(glitchfx::params::kSampleSource)) >= 0.5f;

    const auto& tel = audioProcessor.getTelemetry();
    gateViz.updateState(cachedPattern.gate,
                        tel.currentGateStep.load(std::memory_order_relaxed),
                        gate * macro,
                        tel.currentGateGain.load(std::memory_order_relaxed),
                        gateOn);

    sliceViz.updateState(cachedPattern.slice,
                         numSlices,
                         tel.currentSliceIndex.load(std::memory_order_relaxed),
                         macro,
                         sliceOn);

    std::array<float, glitchfx::dsp::TextureEngine::kNumTelemetryPlayheads> grainPh{};
    for (size_t i = 0; i < grainPh.size(); ++i)
        grainPh[i] = tel.grainPlayheads[i].load(std::memory_order_relaxed);

    std::array<float, glitchfx::dsp::VisualTelemetry::kLiveWaveBins> livePeaks{};
    for (size_t i = 0; i < livePeaks.size(); ++i)
        livePeaks[i] = tel.liveWavePeaks[i].load(std::memory_order_relaxed);

    waveformDisplay.updateLiveState(sampleSrc,
                                    texOn,
                                    tel.samplePlayheadNorm.load(std::memory_order_relaxed),
                                    grainPh,
                                    livePeaks,
                                    tel.liveWaveWriteBin.load(std::memory_order_relaxed));
}
