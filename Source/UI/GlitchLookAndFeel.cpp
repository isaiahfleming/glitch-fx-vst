#include "GlitchLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace glitchfx::ui
{

GlitchLookAndFeel::GlitchLookAndFeel()
{
    setColour(juce::ResizableWindow::backgroundColourId, Palette::bgDark);
    setColour(juce::Label::textColourId, Palette::textPrimary);
    setColour(juce::Slider::textBoxTextColourId, Palette::textPrimary);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
}

void GlitchLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                         int x, int y, int width, int height,
                                         float sliderPosProportional,
                                         float rotaryStartAngle,
                                         float rotaryEndAngle,
                                         juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                               static_cast<float>(width), static_cast<float>(height)).reduced(4.0f);
    const float radius = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();

    const bool isMacro = static_cast<bool>(slider.getProperties().getWithDefault("isMacro", false));
    const bool isBipolar = static_cast<bool>(slider.getProperties().getWithDefault("isBipolar", false));
    const auto accentInt = static_cast<juce::uint32>(
        static_cast<juce::int64>(slider.getProperties().getWithDefault("accentColour", static_cast<juce::int64>(Palette::cyan.getARGB()))));
    const juce::Colour accent(accentInt);

    const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
    const float arcThickness = isMacro ? 8.5f : 4.5f;
    const float arcRadius = radius - arcThickness * 0.7f;

    // Outer ambient glow for the centerpiece GLITCH macro knob
    if (isMacro)
    {
        const float glowAlpha = 0.08f + 0.22f * sliderPosProportional;
        juce::ColourGradient glow(accent.withAlpha(glowAlpha), centre.x, centre.y,
                                  accent.withAlpha(0.0f), centre.x, centre.y - radius * 1.05f, true);
        g.setGradientFill(glow);
        g.fillEllipse(centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f);
    }

    // Background track arc
    juce::Path bgArc;
    bgArc.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(Palette::trackDark);
    g.strokePath(bgArc, juce::PathStrokeType(arcThickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Active value arc (center-out for bipolar pitch knob, start-to-value otherwise)
    const float startArcAngle = isBipolar ? (rotaryStartAngle + 0.5f * (rotaryEndAngle - rotaryStartAngle)) : rotaryStartAngle;
    if (std::fabs(angle - startArcAngle) > 0.005f)
    {
        juce::Path valArc;
        valArc.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                             std::min(startArcAngle, angle), std::max(startArcAngle, angle), true);
        g.setColour(accent.withAlpha(0.28f));
        g.strokePath(valArc, juce::PathStrokeType(arcThickness + 4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(accent);
        g.strokePath(valArc, juce::PathStrokeType(arcThickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Knob metallic body
    const float bodyRadius = arcRadius - (isMacro ? 14.0f : 8.5f);
    const auto bodyBounds = juce::Rectangle<float>(centre.x - bodyRadius, centre.y - bodyRadius,
                                                   bodyRadius * 2.0f, bodyRadius * 2.0f);

    juce::ColourGradient bodyGrad(juce::Colour(0xFF273146), centre.x, bodyBounds.getY(),
                                  juce::Colour(0xFF101520), centre.x, bodyBounds.getBottom(), false);
    g.setGradientFill(bodyGrad);
    g.fillEllipse(bodyBounds);

    g.setColour(isMacro ? accent.withAlpha(0.45f) : Palette::cardBorder.brighter(0.2f));
    g.drawEllipse(bodyBounds, isMacro ? 1.8f : 1.1f);

    // Inner recessed cap
    const float capRadius = bodyRadius * 0.78f;
    g.setColour(juce::Colour(0xFF131926));
    g.fillEllipse(centre.x - capRadius, centre.y - capRadius, capRadius * 2.0f, capRadius * 2.0f);

    // Indicator pointer line
    juce::Path pointer;
    const float pointerLength = bodyRadius * (isMacro ? 0.56f : 0.62f);
    const float pointerThickness = isMacro ? 4.0f : 2.6f;
    pointer.addRoundedRectangle(-pointerThickness * 0.5f, -bodyRadius * 0.86f,
                                pointerThickness, pointerLength, pointerThickness * 0.5f);
    pointer.applyTransform(juce::AffineTransform::rotation(angle).translated(centre.x, centre.y));
    g.setColour(accent.brighter(0.15f));
    g.fillPath(pointer);
}

void GlitchLookAndFeel::drawLinearSlider(juce::Graphics& g,
                                         int x, int y, int width, int height,
                                         float sliderPos,
                                         float /*minSliderPos*/,
                                         float /*maxSliderPos*/,
                                         juce::Slider::SliderStyle /*style*/,
                                         juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                               static_cast<float>(width), static_cast<float>(height));
    const float trackH = 8.0f;
    const float trackY = bounds.getCentreY() - trackH * 0.5f;
    const auto trackRect = juce::Rectangle<float>(bounds.getX() + 6.0f, trackY, bounds.getWidth() - 12.0f, trackH);

    // Background track
    g.setColour(Palette::trackDark);
    g.fillRoundedRectangle(trackRect, trackH * 0.5f);

    // Gradient active morph bar (Cyan GLITCH -> Violet HYBRID -> Emerald PAD)
    const float clampedX = std::clamp(sliderPos, trackRect.getX(), trackRect.getRight());
    const auto fillRect = juce::Rectangle<float>(trackRect.getX(), trackRect.getY(),
                                                 std::max(4.0f, clampedX - trackRect.getX()), trackH);
    juce::ColourGradient grad(Palette::coral, trackRect.getX(), trackRect.getCentreY(),
                              Palette::cyan, trackRect.getRight(), trackRect.getCentreY(), false);
    grad.addColour(0.5, Palette::violet);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(fillRect, trackH * 0.5f);

    // Subtle zone divider ticks at 35% and 70%
    g.setColour(Palette::bgDark.withAlpha(0.75f));
    g.fillRect(trackRect.getX() + trackRect.getWidth() * 0.35f, trackRect.getY(), 1.5f, trackH);
    g.fillRect(trackRect.getX() + trackRect.getWidth() * 0.70f, trackRect.getY(), 1.5f, trackH);

    // Glowing thumb
    const float thumbR = 7.5f;
    const float norm = static_cast<float>((slider.getValue() - slider.getMinimum())
                                          / std::max(1.0e-6, slider.getMaximum() - slider.getMinimum()));
    const juce::Colour thumbCol = (norm < 0.35f) ? Palette::coral
                                : (norm < 0.70f) ? Palette::violet
                                                 : Palette::cyan;

    g.setColour(thumbCol.withAlpha(0.32f));
    g.fillEllipse(clampedX - thumbR - 3.0f, bounds.getCentreY() - thumbR - 3.0f,
                  (thumbR + 3.0f) * 2.0f, (thumbR + 3.0f) * 2.0f);
    g.setColour(Palette::bgDark);
    g.fillEllipse(clampedX - thumbR, bounds.getCentreY() - thumbR, thumbR * 2.0f, thumbR * 2.0f);
    g.setColour(thumbCol);
    g.drawEllipse(clampedX - thumbR + 1.0f, bounds.getCentreY() - thumbR + 1.0f,
                  (thumbR - 1.0f) * 2.0f, (thumbR - 1.0f) * 2.0f, 2.2f);
}

void GlitchLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                             juce::Button& button,
                                             const juce::Colour& /*backgroundColour*/,
                                             bool shouldDrawButtonAsHighlighted,
                                             bool shouldDrawButtonAsDown)
{
    const auto r = button.getLocalBounds().toFloat().reduced(1.0f);
    const auto accentInt = static_cast<juce::uint32>(
        static_cast<juce::int64>(button.getProperties().getWithDefault("accentColour", static_cast<juce::int64>(Palette::violet.getARGB()))));
    const juce::Colour accent(accentInt);

    auto base = Palette::cardBg.brighter(shouldDrawButtonAsHighlighted ? 0.14f : 0.04f);
    if (shouldDrawButtonAsDown)
        base = accent.withAlpha(0.28f);

    g.setColour(base);
    g.fillRoundedRectangle(r, 6.0f);
    g.setColour(shouldDrawButtonAsDown ? accent : accent.withAlpha(shouldDrawButtonAsHighlighted ? 0.9f : 0.55f));
    g.drawRoundedRectangle(r, 6.0f, 1.3f);
}

void GlitchLookAndFeel::drawButtonText(juce::Graphics& g,
                                       juce::TextButton& button,
                                       bool /*shouldDrawButtonAsHighlighted*/,
                                       bool /*shouldDrawButtonAsDown*/)
{
    g.setColour(Palette::textPrimary);
    g.setFont(juce::FontOptions(11.5f).withStyle("Bold"));
    g.drawFittedText(button.getButtonText(), button.getLocalBounds().reduced(4, 2),
                     juce::Justification::centred, 1);
}

void GlitchLookAndFeel::drawToggleButton(juce::Graphics& g,
                                         juce::ToggleButton& button,
                                         bool shouldDrawButtonAsHighlighted,
                                         bool /*shouldDrawButtonAsDown*/)
{
    const auto r = button.getLocalBounds().toFloat().reduced(1.0f);
    const bool on = button.getToggleState();
    const bool isPowerPill = static_cast<bool>(button.getProperties().getWithDefault("isPowerPill", false));
    const auto accentInt = static_cast<juce::uint32>(
        static_cast<juce::int64>(button.getProperties().getWithDefault("accentColour", static_cast<juce::int64>(Palette::cyan.getARGB()))));
    const juce::Colour accent(accentInt);

    if (isPowerPill)
    {
        g.setColour(on ? accent.withAlpha(0.22f) : Palette::trackDark.withAlpha(shouldDrawButtonAsHighlighted ? 0.95f : 0.7f));
        g.fillRoundedRectangle(r, r.getHeight() * 0.5f);

        g.setColour(on ? accent : Palette::cardBorder.brighter(shouldDrawButtonAsHighlighted ? 0.25f : 0.0f));
        g.drawRoundedRectangle(r, r.getHeight() * 0.5f, 1.2f);

        const float dotR = 3.2f;
        const float dotX = r.getX() + 7.5f;
        const float dotY = r.getCentreY();
        g.setColour(on ? accent : Palette::textMuted.withAlpha(0.45f));
        g.fillEllipse(dotX - dotR, dotY - dotR, dotR * 2.0f, dotR * 2.0f);

        g.setColour(on ? Palette::textPrimary : Palette::textMuted);
        g.setFont(juce::FontOptions(9.5f).withStyle("Bold"));
        g.drawFittedText(on ? "ON" : "OFF",
                         r.withTrimmedLeft(12.0f).toNearestInt(),
                         juce::Justification::centred, 1);
        return;
    }

    g.setColour(on ? accent.withAlpha(0.20f) : Palette::cardBg.brighter(shouldDrawButtonAsHighlighted ? 0.1f : 0.0f));
    g.fillRoundedRectangle(r, 6.0f);

    g.setColour(on ? accent : Palette::cardBorder.brighter(shouldDrawButtonAsHighlighted ? 0.3f : 0.0f));
    g.drawRoundedRectangle(r, 6.0f, 1.3f);

    // Status LED dot
    const float ledR = 3.8f;
    const float ledX = r.getX() + 11.0f;
    const float ledY = r.getCentreY();
    g.setColour(on ? accent : Palette::textMuted.withAlpha(0.45f));
    g.fillEllipse(ledX - ledR, ledY - ledR, ledR * 2.0f, ledR * 2.0f);

    g.setColour(on ? Palette::textPrimary : Palette::textMuted);
    g.setFont(juce::FontOptions(11.0f).withStyle("Bold"));
    g.drawFittedText(button.getButtonText(),
                     r.withTrimmedLeft(18.0f).toNearestInt(),
                     juce::Justification::centred, 1);
}

//==============================================================================
// SampleWaveformDisplay
//==============================================================================

void SampleWaveformDisplay::setSampleData(bool hasSample,
                                          const juce::String& name,
                                          double durationSec,
                                          const std::array<float, kPreviewBins>& peaks)
{
    sampleLoaded = hasSample;
    sampleName = name;
    sampleDuration = durationSec;
    samplePeaks = peaks;
    repaint();
}

void SampleWaveformDisplay::updateLiveState(
    bool sampleSourceMode,
    bool textureEnabled,
    float mainPlayheadNorm,
    const std::array<float, glitchfx::dsp::TextureEngine::kNumTelemetryPlayheads>& grainPh,
    const std::array<float, glitchfx::dsp::VisualTelemetry::kLiveWaveBins>& livePeaks,
    int liveWriteIdx)
{
    sampleMode = sampleSourceMode;
    texEnabled = textureEnabled;
    playheadNorm = mainPlayheadNorm;
    grainPlayheads = grainPh;
    liveWave = livePeaks;
    liveWriteBin = liveWriteIdx;
    repaint();
}

void SampleWaveformDisplay::setDragOver(bool dragOver)
{
    if (isDragOver != dragOver)
    {
        isDragOver = dragOver;
        repaint();
    }
}

void SampleWaveformDisplay::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(Palette::subCardBg);
    g.fillRoundedRectangle(bounds, 7.0f);

    const auto inner = bounds.reduced(6.0f, 5.0f);
    const float midY = inner.getCentreY();

    // Subtle center horizon line
    g.setColour(Palette::cardBorder.withAlpha(0.45f));
    g.drawHorizontalLine(static_cast<int>(midY), inner.getX(), inner.getRight());

    if (sampleLoaded && sampleMode)
    {
        // Render loaded sample waveform
        const float barW = inner.getWidth() / static_cast<float>(kPreviewBins);
        const float maxHalfH = inner.getHeight() * 0.44f;

        for (int i = 0; i < kPreviewBins; ++i)
        {
            const float peak = samplePeaks[static_cast<size_t>(i)];
            const float h = std::max(1.5f, peak * maxHalfH);
            const float bx = inner.getX() + static_cast<float>(i) * barW;
            const float t = static_cast<float>(i) / static_cast<float>(kPreviewBins);
            const juce::Colour col = Palette::cyan.interpolatedWith(Palette::violet, t * 0.65f);
            g.setColour(col.withAlpha(0.75f));
            g.fillRect(bx, midY - h, std::max(1.0f, barW - 0.5f), h * 2.0f);
        }

        // Main sample playhead
        if (playheadNorm >= 0.0f && playheadNorm <= 1.0f)
        {
            const float px = inner.getX() + playheadNorm * inner.getWidth();
            g.setColour(Palette::textPrimary.withAlpha(0.85f));
            g.drawVerticalLine(static_cast<int>(px), inner.getY(), inner.getBottom());
        }

        // Animated glowing grain playheads
        if (texEnabled)
        {
            for (const float gp : grainPlayheads)
            {
                if (gp < 0.0f || gp > 1.0f)
                    continue;
                const float gx = inner.getX() + gp * inner.getWidth();
                g.setColour(Palette::amber.withAlpha(0.30f));
                g.fillRect(gx - 2.5f, inner.getY(), 5.0f, inner.getHeight());
                g.setColour(Palette::amber.withAlpha(0.95f));
                g.fillRect(gx - 0.8f, inner.getY() + 2.0f, 1.6f, inner.getHeight() - 4.0f);
            }
        }

        // Filename & duration pill badge
        const juce::String badgeText = sampleName + "  (" + juce::String(sampleDuration, 2) + " s)";
        g.setFont(juce::FontOptions(10.5f).withStyle("Bold"));
        const auto badgeBounds = juce::Rectangle<float>(inner.getX() + 4.0f, inner.getY() + 2.0f,
                                                        std::min(inner.getWidth() - 12.0f, 290.0f), 18.0f);
        g.setColour(Palette::bgDark.withAlpha(0.78f));
        g.fillRoundedRectangle(badgeBounds, 4.0f);
        g.setColour(Palette::cyan);
        g.drawFittedText(badgeText, badgeBounds.reduced(6.0f, 0.0f).toNearestInt(),
                         juce::Justification::centredLeft, 1);
    }
    else
    {
        // Render live rolling track input waveform
        constexpr int kBins = glitchfx::dsp::VisualTelemetry::kLiveWaveBins;
        const float barW = inner.getWidth() / static_cast<float>(kBins);
        const float maxHalfH = inner.getHeight() * 0.42f;

        for (int i = 0; i < kBins; ++i)
        {
            const int idx = (liveWriteBin + i) % kBins;
            const float peak = liveWave[static_cast<size_t>(idx)];
            const float h = std::max(1.0f, peak * maxHalfH);
            const float bx = inner.getX() + static_cast<float>(i) * barW;
            const float fade = 0.25f + 0.65f * (static_cast<float>(i) / static_cast<float>(kBins));
            g.setColour(Palette::emerald.withAlpha(fade));
            g.fillRoundedRectangle(bx + 1.0f, midY - h, std::max(2.0f, barW - 2.0f), h * 2.0f, 1.5f);
        }

        // Animated grain playheads in live track capture mode too
        if (texEnabled)
        {
            for (const float gp : grainPlayheads)
            {
                if (gp < 0.0f || gp > 1.0f)
                    continue;
                const float gx = inner.getX() + gp * inner.getWidth();
                g.setColour(Palette::cyan.withAlpha(0.75f));
                g.fillRect(gx - 0.8f, inner.getY() + 4.0f, 1.6f, inner.getHeight() - 8.0f);
            }
        }

        // Subtle prompt overlay
        g.setFont(juce::FontOptions(10.5f).withStyle("Bold"));
        const juce::String prompt = sampleLoaded
            ? ("TRACK INPUT LIVE  |  SAMPLE READY: " + sampleName)
            : "LIVE TRACK INPUT  |  DRAG & DROP AUDIO SAMPLE HERE (WAV / AIFF / FLAC / OGG / MP3)";
        g.setColour(Palette::textMuted.withAlpha(0.85f));
        g.drawFittedText(prompt, inner.reduced(8.0f, 2.0f).toNearestInt(),
                         juce::Justification::centredTop, 1);
    }

    // Drag-and-drop highlight overlay
    if (isDragOver)
    {
        g.setColour(Palette::cyan.withAlpha(0.18f));
        g.fillRoundedRectangle(bounds, 7.0f);
        g.setColour(Palette::cyan);
        g.drawRoundedRectangle(bounds.reduced(1.0f), 7.0f, 2.2f);

        g.setFont(juce::FontOptions(13.0f).withStyle("Bold"));
        g.setColour(Palette::textPrimary);
        g.drawFittedText("DROP AUDIO SAMPLE TO LOAD", bounds.toNearestInt(),
                         juce::Justification::centred, 1);
    }
    else
    {
        g.setColour(sampleLoaded && sampleMode ? Palette::cyan.withAlpha(0.45f) : Palette::cardBorder);
        g.drawRoundedRectangle(bounds.reduced(0.5f), 7.0f, 1.1f);
    }
}

//==============================================================================
// GatePatternVisualizer
//==============================================================================

void GatePatternVisualizer::updateState(const glitchfx::dsp::GatePattern& newPattern,
                                        int playheadStep,
                                        float effectiveGate,
                                        float liveGateGain,
                                        bool isEnabled)
{
    pattern = newPattern;
    currentStep = std::clamp(playheadStep, 0, glitchfx::dsp::GatePattern::kNumSteps - 1);
    effGate = std::clamp(effectiveGate, 0.0f, 1.0f);
    gateGain = std::clamp(liveGateGain, 0.0f, 1.0f);
    enabled = isEnabled;
    repaint();
}

void GatePatternVisualizer::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(Palette::bgMid);
    g.fillRoundedRectangle(bounds, 6.0f);

    const float pad = 6.0f;
    const auto inner = bounds.reduced(pad);
    constexpr int kSteps = glitchfx::dsp::GatePattern::kNumSteps;
    const float gap = 3.0f;
    const float cellW = (inner.getWidth() - gap * (kSteps - 1)) / static_cast<float>(kSteps);

    const float dimAlpha = enabled ? 1.0f : 0.25f;

    for (int i = 0; i < kSteps; ++i)
    {
        const float cx = inner.getX() + i * (cellW + gap);
        const auto cell = juce::Rectangle<float>(cx, inner.getY(), cellW, inner.getHeight());
        const float thresh = pattern.stepThreshold[static_cast<size_t>(i)];

        const bool isActive = (effGate <= 0.001f) ? true : ((effGate >= 0.995f) ? false : (thresh > effGate));
        const bool isPlayhead = enabled && (i == currentStep);

        juce::Colour fill = isActive ? Palette::amber.withAlpha(0.75f * dimAlpha)
                                     : Palette::trackDark.withAlpha(0.85f * dimAlpha);
        if (isPlayhead)
            fill = isActive ? Palette::amber.brighter(0.35f) : Palette::coral.withAlpha(0.6f);

        g.setColour(fill);
        g.fillRoundedRectangle(cell, 3.0f);

        if (i % 4 == 0)
        {
            g.setColour(Palette::textPrimary.withAlpha(0.30f * dimAlpha));
            g.fillRect(cell.getX() + 2.0f, cell.getBottom() - 3.0f, cell.getWidth() - 4.0f, 2.0f);
        }

        if (isPlayhead)
        {
            g.setColour(Palette::textPrimary);
            g.drawRoundedRectangle(cell, 3.0f, 1.4f);
        }
    }

    if (!enabled)
    {
        g.setColour(Palette::bgDark.withAlpha(0.65f));
        g.fillRoundedRectangle(bounds.getCentreX() - 44.0f, bounds.getCentreY() - 10.0f, 88.0f, 20.0f, 4.0f);
        g.setColour(Palette::textMuted);
        g.setFont(juce::FontOptions(10.0f).withStyle("Bold"));
        g.drawFittedText("BYPASSED", bounds.toNearestInt(), juce::Justification::centred, 1);
    }

    g.setColour(enabled ? Palette::amber.withAlpha(0.45f) : Palette::cardBorder);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);
}

//==============================================================================
// SlicePatternVisualizer
//==============================================================================

void SlicePatternVisualizer::updateState(const glitchfx::dsp::SlicePattern& newPattern,
                                         int activeSliceCount,
                                         int playheadSlice,
                                         float glitchMacro,
                                         bool isEnabled)
{
    pattern = newPattern;
    numSlices = std::clamp(activeSliceCount, 2, glitchfx::dsp::SlicePattern::kMaxSlices);
    currentSlice = std::clamp(playheadSlice, 0, numSlices - 1);
    macro = std::clamp(glitchMacro, 0.0f, 1.0f);
    enabled = isEnabled;
    repaint();
}

void SlicePatternVisualizer::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(Palette::bgMid);
    g.fillRoundedRectangle(bounds, 6.0f);

    const float pad = 6.0f;
    const auto inner = bounds.reduced(pad);
    const float gap = numSlices > 16 ? 1.5f : 3.0f;
    const float cellW = (inner.getWidth() - gap * (numSlices - 1)) / static_cast<float>(numSlices);
    const float dimAlpha = enabled ? 1.0f : 0.25f;

    for (int i = 0; i < numSlices; ++i)
    {
        const float cx = inner.getX() + i * (cellW + gap);
        const auto cell = juce::Rectangle<float>(cx, inner.getY(), cellW, inner.getHeight());
        const int src = static_cast<int>(pattern.sourceSlice[static_cast<size_t>(i)]) % numSlices;
        const bool frozen = (pattern.frozen[static_cast<size_t>(i)] != 0);
        const bool isPlayhead = enabled && (i == currentSlice);

        const float heightFrac = 0.28f + 0.72f * (static_cast<float>(src + 1) / static_cast<float>(numSlices));
        const float barH = cell.getHeight() * heightFrac;
        const auto barRect = juce::Rectangle<float>(cell.getX(), cell.getBottom() - barH, cell.getWidth(), barH);

        juce::Colour col = frozen ? Palette::coral : Palette::emerald;
        if (macro < 0.02f)
            col = Palette::textMuted;

        g.setColour(col.withAlpha((isPlayhead ? 0.95f : 0.55f) * dimAlpha));
        g.fillRoundedRectangle(barRect, 2.5f);

        if (frozen)
        {
            g.setColour(Palette::textPrimary.withAlpha(0.85f * dimAlpha));
            g.fillRect(cell.getX() + 1.0f, cell.getY() + 1.0f, std::max(1.0f, cell.getWidth() - 2.0f), 2.5f);
        }

        if (isPlayhead)
        {
            g.setColour(Palette::textPrimary);
            g.drawRoundedRectangle(cell, 2.5f, 1.3f);
        }
    }

    if (!enabled)
    {
        g.setColour(Palette::bgDark.withAlpha(0.65f));
        g.fillRoundedRectangle(bounds.getCentreX() - 44.0f, bounds.getCentreY() - 10.0f, 88.0f, 20.0f, 4.0f);
        g.setColour(Palette::textMuted);
        g.setFont(juce::FontOptions(10.0f).withStyle("Bold"));
        g.drawFittedText("BYPASSED", bounds.toNearestInt(), juce::Justification::centred, 1);
    }

    g.setColour(enabled ? Palette::emerald.withAlpha(0.45f) : Palette::cardBorder);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);
}

} // namespace glitchfx::ui
