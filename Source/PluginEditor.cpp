#include "PluginEditor.h"

using glitchfx::ui::Palette;

GlitchFXAudioProcessorEditor::GlitchFXAudioProcessorEditor(GlitchFXAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setLookAndFeel(&lnf);
    setSize(820, 540);

    // Header controls
    tempoSyncButton.setClickingTogglesState(true);
    addAndMakeVisible(tempoSyncButton);

    randomizeButton.getProperties().set("isRandomize", true);
    randomizeButton.onClick = [this] {
        cachedPattern = audioProcessor.randomizePatterns();
        cachedPatternVersion = audioProcessor.getPatternVersion();
        refreshReadouts();
    };
    addAndMakeVisible(randomizeButton);

    bpmBadge.setJustificationType(juce::Justification::centred);
    bpmBadge.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
    bpmBadge.setColour(juce::Label::textColourId, Palette::cyan);
    addAndMakeVisible(bpmBadge);

    // Centerpiece macro knob
    configureKnob(glitchSlider, glitchNameLabel, glitchValueLabel, "GLITCH", Palette::cyan, true, false);
    glitchNameLabel.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
    glitchValueLabel.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold)));
    glitchValueLabel.setColour(juce::Label::textColourId, Palette::cyan);

    // Left wing knobs
    configureKnob(stutterSlider, stutterName, stutterValue, "STUTTER", Palette::coral);
    configureKnob(gateSlider,    gateName,    gateValue,    "GATE",    Palette::amber);
    configureKnob(sliceSlider,   sliceName,   sliceValue,   "SLICE",   Palette::emerald);

    // Right wing knobs
    configureKnob(pitchSlider,   pitchName,   pitchValue,   "PITCH",   Palette::violet, false, true);
    configureKnob(densitySlider, densityName, densityValue, "DENSITY", Palette::cyan);
    configureKnob(dryWetSlider,  dryWetName,  dryWetValue,  "DRY/WET", Palette::emerald);

    // Live visualizer labels & components
    auto styleVizTitle = [](juce::Label& lbl, const juce::String& text, juce::Colour col) {
        lbl.setText(text, juce::dontSendNotification);
        lbl.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        lbl.setColour(juce::Label::textColourId, col);
        lbl.setJustificationType(juce::Justification::centredLeft);
    };
    styleVizTitle(gateVizTitle,  "16-STEP GATE PATTERN  //  DROPOUT MATRIX", Palette::amber);
    styleVizTitle(sliceVizTitle, "SLICE ORDER & FREEZE  //  WHITE BAR = FROZEN", Palette::cyan);

    addAndMakeVisible(gateVizTitle);
    addAndMakeVisible(sliceVizTitle);
    addAndMakeVisible(gateViz);
    addAndMakeVisible(sliceViz);

    // Bind APVTS attachments
    auto& apvts = audioProcessor.getAPVTS();
    glitchAtt    = std::make_unique<SliderAttachment>(apvts, GlitchFXAudioProcessor::kParamGlitch,    glitchSlider);
    stutterAtt   = std::make_unique<SliderAttachment>(apvts, GlitchFXAudioProcessor::kParamStutter,   stutterSlider);
    gateAtt      = std::make_unique<SliderAttachment>(apvts, GlitchFXAudioProcessor::kParamGate,      gateSlider);
    sliceAtt     = std::make_unique<SliderAttachment>(apvts, GlitchFXAudioProcessor::kParamSlice,     sliceSlider);
    pitchAtt     = std::make_unique<SliderAttachment>(apvts, GlitchFXAudioProcessor::kParamPitch,     pitchSlider);
    densityAtt   = std::make_unique<SliderAttachment>(apvts, GlitchFXAudioProcessor::kParamDensity,   densitySlider);
    dryWetAtt    = std::make_unique<SliderAttachment>(apvts, GlitchFXAudioProcessor::kParamDryWet,    dryWetSlider);
    tempoSyncAtt = std::make_unique<ButtonAttachment>(apvts, GlitchFXAudioProcessor::kParamTempoSync, tempoSyncButton);

    // Immediate readout refresh when dragging knobs
    auto hook = [this](juce::Slider& s) {
        s.onValueChange = [this] { refreshReadouts(); };
    };
    hook(glitchSlider);
    hook(stutterSlider);
    hook(gateSlider);
    hook(sliceSlider);
    hook(pitchSlider);
    hook(densitySlider);
    hook(dryWetSlider);

    cachedPattern = audioProcessor.getActivePatterns();
    cachedPatternVersion = audioProcessor.getPatternVersion();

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
    slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.22f,
                               juce::MathConstants<float>::pi * 2.78f,
                               true);
    slider.getProperties().set("accentColour", static_cast<juce::int64>(accent.getARGB()));
    if (isMacro)
        slider.getProperties().set("isMacro", true);
    if (isBipolar)
        slider.getProperties().set("isBipolar", true);
    addAndMakeVisible(slider);

    nameLabel.setText(name, juce::dontSendNotification);
    nameLabel.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
    nameLabel.setJustificationType(juce::Justification::centred);
    nameLabel.setColour(juce::Label::textColourId, Palette::textMuted.brighter(0.25f));
    addAndMakeVisible(nameLabel);

    valueLabel.setFont(juce::Font(juce::FontOptions(12.5f, juce::Font::bold)));
    valueLabel.setJustificationType(juce::Justification::centred);
    valueLabel.setColour(juce::Label::textColourId, Palette::textPrimary);
    addAndMakeVisible(valueLabel);
}

void GlitchFXAudioProcessorEditor::refreshReadouts()
{
    const auto& apvts = audioProcessor.getAPVTS();
    const float glitchVal  = apvts.getRawParameterValue(GlitchFXAudioProcessor::kParamGlitch)->load();
    const float stutterVal = apvts.getRawParameterValue(GlitchFXAudioProcessor::kParamStutter)->load();
    const float gateVal    = apvts.getRawParameterValue(GlitchFXAudioProcessor::kParamGate)->load();
    const int sliceIdx     = static_cast<int>(std::lround(apvts.getRawParameterValue(GlitchFXAudioProcessor::kParamSlice)->load()));
    const float pitchVal   = apvts.getRawParameterValue(GlitchFXAudioProcessor::kParamPitch)->load();
    const float densityVal = apvts.getRawParameterValue(GlitchFXAudioProcessor::kParamDensity)->load();
    const float dryWetVal  = apvts.getRawParameterValue(GlitchFXAudioProcessor::kParamDryWet)->load();
    const bool syncOn      = apvts.getRawParameterValue(GlitchFXAudioProcessor::kParamTempoSync)->load() >= 0.5f;

    glitchValueLabel.setText(juce::String(juce::roundToInt(glitchVal)) + "%", juce::dontSendNotification);
    stutterValue.setText(GlitchFXAudioProcessor::getStutterDisplayText(stutterVal, syncOn), juce::dontSendNotification);
    gateValue.setText(juce::String(juce::roundToInt(gateVal)) + "%", juce::dontSendNotification);
    const int numSlices = GlitchFXAudioProcessor::getSliceCountFromChoiceIndex(sliceIdx);
    sliceValue.setText(juce::String(numSlices) + " SL", juce::dontSendNotification);

    const juce::String pSign = (pitchVal > 0.04f) ? "+" : "";
    pitchValue.setText(pSign + juce::String(pitchVal, 1) + " st", juce::dontSendNotification);
    densityValue.setText(juce::String(juce::roundToInt(densityVal)) + "%", juce::dontSendNotification);
    dryWetValue.setText(juce::String(juce::roundToInt(dryWetVal)) + "%", juce::dontSendNotification);

    const auto& tel = audioProcessor.getTelemetry();
    const float bpm = tel.currentBpm.load(std::memory_order_relaxed);
    bpmBadge.setText(syncOn ? (juce::String(juce::roundToInt(bpm)) + " BPM SYNC") : "FREE MS",
                     juce::dontSendNotification);

    const uint32_t ver = audioProcessor.getPatternVersion();
    if (ver != cachedPatternVersion)
    {
        cachedPattern = audioProcessor.getActivePatterns();
        cachedPatternVersion = ver;
    }

    const float effGate = (gateVal * 0.01f) * (glitchVal * 0.01f);
    gateViz.updateState(cachedPattern.gate,
                        tel.currentGateStep.load(std::memory_order_relaxed),
                        effGate,
                        tel.currentGateGain.load(std::memory_order_relaxed));

    sliceViz.updateState(cachedPattern.slice,
                         numSlices,
                         tel.currentSliceIndex.load(std::memory_order_relaxed),
                         glitchVal * 0.01f);
}

void GlitchFXAudioProcessorEditor::timerCallback()
{
    refreshReadouts();
}

void GlitchFXAudioProcessorEditor::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    // Background obsidian gradient
    juce::ColourGradient bg(Palette::bgMid, 0.0f, 0.0f,
                            Palette::bgDark, 0.0f, bounds.getHeight(), false);
    g.setGradientFill(bg);
    g.fillAll();

    // Subtle background dot grid
    g.setColour(juce::Colours::white.withAlpha(0.025f));
    for (int gx = 16; gx < getWidth(); gx += 24)
        for (int gy = 70; gy < getHeight() - 12; gy += 24)
            g.fillRect(gx, gy, 1, 1);

    // Header bar
    const auto headerRect = juce::Rectangle<float>(0.0f, 0.0f, bounds.getWidth(), 62.0f);
    g.setColour(juce::Colour(0xFF0E121B));
    g.fillRect(headerRect);
    g.setColour(Palette::cardBorder);
    g.drawLine(0.0f, 62.0f, bounds.getWidth(), 62.0f, 1.0f);

    // Subtle glowing accent hairline along top edge
    juce::ColourGradient topGlow(Palette::cyan.withAlpha(0.0f), 0.0f, 0.0f,
                                 Palette::cyan.withAlpha(0.75f), bounds.getCentreX(), 0.0f, false);
    topGlow.addColour(1.0, Palette::violet.withAlpha(0.0f));
    g.setGradientFill(topGlow);
    g.fillRect(0.0f, 0.0f, bounds.getWidth(), 2.5f);

    // Brand Title
    g.setColour(Palette::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold)));
    g.drawText("GLITCH FX", 24, 11, 220, 26, juce::Justification::centredLeft, false);

    g.setColour(Palette::cyan.withAlpha(0.85f));
    g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
    g.drawText("GRANULAR  //  STUTTER  //  FORMANT SHIFT", 25, 37, 280, 14, juce::Justification::centredLeft, false);

    // BPM badge pill frame
    const auto bpmRect = bpmBadge.getBounds().toFloat();
    g.setColour(Palette::cardBg);
    g.fillRoundedRectangle(bpmRect, 6.0f);
    g.setColour(Palette::cyan.withAlpha(0.35f));
    g.drawRoundedRectangle(bpmRect, 6.0f, 1.0f);

    // Control deck cards (left wing, center macro, right wing)
    auto drawCard = [&g](juce::Rectangle<float> r, juce::Colour accent) {
        g.setColour(Palette::cardBg.withAlpha(0.92f));
        g.fillRoundedRectangle(r, 12.0f);
        g.setColour(accent.withAlpha(0.22f));
        g.drawRoundedRectangle(r, 12.0f, 1.2f);
    };

    drawCard({ 20.0f, 80.0f, 240.0f, 300.0f }, Palette::amber);
    drawCard({ 276.0f, 76.0f, 268.0f, 308.0f }, Palette::cyan);
    drawCard({ 560.0f, 80.0f, 240.0f, 300.0f }, Palette::violet);

    // Subtle section tags inside wing cards
    g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
    g.setColour(Palette::textMuted.withAlpha(0.75f));
    g.drawText("TIME & RHYTHM", 20, 89, 240, 14, juce::Justification::centred, false);
    g.drawText("MACRO ENGINE",  276, 87, 268, 14, juce::Justification::centred, false);
    g.drawText("GRAIN & MIX",   560, 89, 240, 14, juce::Justification::centred, false);

    // Subtle radial halo behind GLITCH macro knob
    const auto mc = glitchSlider.getBounds().toFloat().getCentre();
    juce::ColourGradient halo(Palette::cyan.withAlpha(0.11f), mc.x, mc.y,
                              Palette::cyan.withAlpha(0.0f), mc.x, mc.y + 128.0f, true);
    g.setGradientFill(halo);
    g.fillEllipse(mc.x - 128.0f, mc.y - 128.0f, 256.0f, 256.0f);

    // Bottom visualizer panel card
    drawCard({ 20.0f, 398.0f, 780.0f, 124.0f }, Palette::cardBorder.brighter(0.3f));

    // Pill background behind secondary value readouts
    auto drawValuePill = [&g](const juce::Label& lbl, juce::Colour accent) {
        const auto r = lbl.getBounds().toFloat();
        g.setColour(Palette::bgDark.withAlpha(0.85f));
        g.fillRoundedRectangle(r, 4.0f);
        g.setColour(accent.withAlpha(0.30f));
        g.drawRoundedRectangle(r, 4.0f, 0.8f);
    };
    drawValuePill(stutterValue, Palette::coral);
    drawValuePill(gateValue,    Palette::amber);
    drawValuePill(sliceValue,   Palette::emerald);
    drawValuePill(pitchValue,   Palette::violet);
    drawValuePill(densityValue, Palette::cyan);
    drawValuePill(dryWetValue,  Palette::emerald);
}

void GlitchFXAudioProcessorEditor::resized()
{
    // Header controls
    randomizeButton.setBounds(getWidth() - 150, 14, 128, 34);
    tempoSyncButton.setBounds(getWidth() - 284, 14, 122, 34);
    bpmBadge.setBounds(getWidth() - 404, 17, 108, 28);

    // Helper to lay out a secondary knob column
    auto placeSmallKnob = [](juce::Slider& s, juce::Label& name, juce::Label& val, int cx, int topY) {
        const int kw = 94;
        const int kh = 92;
        name.setBounds(cx - 48, topY, 96, 15);
        s.setBounds(cx - kw / 2, topY + 14, kw, kh);
        val.setBounds(cx - 38, topY + 104, 76, 20);
    };

    // Left Wing card (x=20..260, y=80..380)
    placeSmallKnob(stutterSlider, stutterName, stutterValue, 86, 108);
    placeSmallKnob(gateSlider,    gateName,    gateValue,    194, 108);
    placeSmallKnob(sliceSlider,   sliceName,   sliceValue,   140, 240);

    // Centerpiece Macro card (x=276..544, y=76..384)
    const int mcx = 410;
    glitchSlider.setBounds(mcx - 108, 104, 216, 216);
    glitchValueLabel.setBounds(mcx - 60, 316, 120, 28);
    glitchNameLabel.setBounds(mcx - 70, 344, 140, 22);

    // Right Wing card (x=560..800, y=80..380)
    placeSmallKnob(pitchSlider,   pitchName,   pitchValue,   626, 108);
    placeSmallKnob(densitySlider, densityName, densityValue, 734, 108);
    placeSmallKnob(dryWetSlider,  dryWetName,  dryWetValue,  680, 240);

    // Bottom Live Visualizers (x=20..800, y=398..522)
    gateVizTitle.setBounds(36, 408, 360, 16);
    gateViz.setBounds(36, 428, 366, 78);

    sliceVizTitle.setBounds(418, 408, 366, 16);
    sliceViz.setBounds(418, 428, 366, 78);
}
