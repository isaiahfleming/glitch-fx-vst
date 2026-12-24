#include "GlitchLookAndFeel.h"

namespace glitchfx::ui
{

GlitchLookAndFeel::GlitchLookAndFeel()
{
    setColour(juce::ResizableWindow::backgroundColourId, Palette::bgDark);
    setColour(juce::Label::textColourId, Palette::textPrimary);
    setColour(juce::Slider::textBoxTextColourId, Palette::textPrimary);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
}

void GlitchLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                         int x, int y, int width, int height,
                                         float sliderPos,
                                         float rotaryStartAngle,
                                         float rotaryEndAngle,
                                         juce::Slider& slider)
{
    const bool isMacro = slider.getProperties().contains("isMacro")
                         && static_cast<bool>(slider.getProperties()["isMacro"]);
    const bool isBipolar = slider.getProperties().contains("isBipolar")
                           && static_cast<bool>(slider.getProperties()["isBipolar"]);
    const juce::Colour accent = slider.getProperties().contains("accentColour")
                                ? juce::Colour(static_cast<juce::uint32>(
                                      static_cast<juce::int64>(slider.getProperties()["accentColour"])))
                                : Palette::cyan;

    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                               static_cast<float>(width), static_cast<float>(height))
                            .reduced(isMacro ? 8.0f : 5.0f);

    const float diameter = std::min(bounds.getWidth(), bounds.getHeight());
    const float radius = diameter * 0.5f;
    const auto centre = bounds.getCentre();
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    // Subtle radial tick marks around the perimeter
    const int numTicks = isMacro ? 25 : 11;
    const float tickInner = radius * (isMacro ? 0.90f : 0.88f);
    const float tickOuter = radius * (isMacro ? 0.99f : 0.97f);
    for (int i = 0; i < numTicks; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(numTicks - 1);
        const float ta = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle);
        const float sinA = std::sin(ta);
        const float cosA = -std::cos(ta);
        const bool lit = isBipolar
            ? ((sliderPos >= 0.5f && t >= 0.5f && t <= sliderPos) || (sliderPos < 0.5f && t <= 0.5f && t >= sliderPos))
            : (t <= sliderPos + 0.005f);

        g.setColour(lit ? accent.withAlpha(isMacro ? 0.88f : 0.72f) : Palette::cardBorder.brighter(0.15f));
        g.drawLine(centre.x + sinA * tickInner,
                   centre.y + cosA * tickInner,
                   centre.x + sinA * tickOuter,
                   centre.y + cosA * tickOuter,
                   isMacro && (i % 6 == 0) ? 2.2f : (isMacro ? 1.4f : 1.2f));
    }

    // Arc track
    const float arcRadius = radius * (isMacro ? 0.78f : 0.76f);
    const float trackThickness = isMacro ? 9.5f : 5.0f;

    juce::Path bgArc;
    bgArc.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                        rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(Palette::trackDark);
    g.strokePath(bgArc, juce::PathStrokeType(trackThickness, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));

    // Active arc glow + solid stroke
    const float arcStart = isBipolar ? (rotaryStartAngle + 0.5f * (rotaryEndAngle - rotaryStartAngle))
                                     : rotaryStartAngle;
    if (std::fabs(angle - arcStart) > 0.008f)
    {
        juce::Path valArc;
        valArc.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                             std::min(arcStart, angle), std::max(arcStart, angle), true);

        if (isMacro)
        {
            g.setColour(accent.withAlpha(0.22f));
            g.strokePath(valArc, juce::PathStrokeType(trackThickness + 8.0f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
            // Secondary inner neon ring for macro presence
            juce::Path innerArc;
            innerArc.addCentredArc(centre.x, centre.y, arcRadius - 12.0f, arcRadius - 12.0f, 0.0f,
                                   rotaryStartAngle, angle, true);
            g.setColour(accent.withAlpha(0.35f));
            g.strokePath(innerArc, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));
        }
        else
        {
            g.setColour(accent.withAlpha(0.18f));
            g.strokePath(valArc, juce::PathStrokeType(trackThickness + 4.5f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
        }

        g.setColour(accent);
        g.strokePath(valArc, juce::PathStrokeType(trackThickness, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));
    }

    // Dial cap with subtle metallic vertical gradient
    const float capRadius = radius * (isMacro ? 0.59f : 0.60f);
    const auto capRect = juce::Rectangle<float>(centre.x - capRadius, centre.y - capRadius,
                                                capRadius * 2.0f, capRadius * 2.0f);

    // Drop shadow under cap
    g.setColour(juce::Colours::black.withAlpha(0.50f));
    g.fillEllipse(capRect.translated(0.0f, isMacro ? 4.0f : 2.5f).expanded(isMacro ? 2.0f : 1.0f));

    juce::ColourGradient capGrad(juce::Colour(0xFF232B3D), centre.x, capRect.getY(),
                                 juce::Colour(0xFF121620), centre.x, capRect.getBottom(), false);
    g.setGradientFill(capGrad);
    g.fillEllipse(capRect);

    g.setColour(isMacro ? accent.withAlpha(0.45f) : Palette::cardBorder.brighter(0.25f));
    g.drawEllipse(capRect, isMacro ? 1.8f : 1.2f);

    // Inner recessed bevel ring on macro knob
    if (isMacro)
    {
        g.setColour(juce::Colour(0xFF0C1018).withAlpha(0.75f));
        g.drawEllipse(capRect.reduced(10.0f), 1.4f);
    }

    // Indicator pointer needle
    const float pointerLen = capRadius * (isMacro ? 0.34f : 0.60f);
    const float pointerStart = isMacro ? (capRadius - pointerLen - 4.0f) : (capRadius * 0.25f);
    const float pointerEnd = capRadius - (isMacro ? 4.0f : 3.5f);
    const float sinP = std::sin(angle);
    const float cosP = -std::cos(angle);

    g.setColour(isMacro ? accent : Palette::textPrimary);
    g.drawLine(centre.x + sinP * pointerStart,
               centre.y + cosP * pointerStart,
               centre.x + sinP * pointerEnd,
               centre.y + cosP * pointerEnd,
               isMacro ? 3.8f : 2.6f);

    // Small glowing dot at pointer tip for macro knob
    if (isMacro)
    {
        const float dotR = 3.2f;
        const float dx = centre.x + sinP * (capRadius - 6.0f);
        const float dy = centre.y + cosP * (capRadius - 6.0f);
        g.setColour(accent.withAlpha(0.45f));
        g.fillEllipse(dx - dotR * 1.9f, dy - dotR * 1.9f, dotR * 3.8f, dotR * 3.8f);
        g.setColour(juce::Colours::white);
        g.fillEllipse(dx - dotR * 0.7f, dy - dotR * 0.7f, dotR * 1.4f, dotR * 1.4f);
    }
}

void GlitchLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                             juce::Button& button,
                                             const juce::Colour&,
                                             bool isHighlighted,
                                             bool isDown)
{
    const auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);
    const bool isRandomize = button.getProperties().contains("isRandomize");
    const juce::Colour accent = isRandomize ? Palette::coral : Palette::cyan;

    juce::Colour fill = Palette::cardBg.brighter(isHighlighted ? 0.14f : 0.04f);
    if (isDown)
        fill = accent.withAlpha(0.32f);
    else if (isHighlighted && isRandomize)
        fill = accent.withAlpha(0.18f);

    g.setColour(fill);
    g.fillRoundedRectangle(bounds, 7.0f);

    g.setColour(isDown ? accent : accent.withAlpha(isHighlighted ? 0.90f : 0.55f));
    g.drawRoundedRectangle(bounds, 7.0f, isHighlighted ? 1.6f : 1.2f);
}

void GlitchLookAndFeel::drawButtonText(juce::Graphics& g,
                                       juce::TextButton& button,
                                       bool isHighlighted,
                                       bool isDown)
{
    const auto bounds = button.getLocalBounds().toFloat();
    const bool isRandomize = button.getProperties().contains("isRandomize");

    if (isRandomize)
    {
        // Draw compact shuffle/dice icon on left of text
        const float iconSize = 13.0f;
        const float ix = bounds.getX() + 14.0f;
        const float iy = bounds.getCentreY() - iconSize * 0.5f;
        g.setColour(isDown ? juce::Colours::white : Palette::coral.brighter(isHighlighted ? 0.3f : 0.0f));
        g.drawRoundedRectangle(ix, iy, iconSize, iconSize, 2.5f, 1.4f);
        g.fillEllipse(ix + 2.6f, iy + 2.6f, 2.3f, 2.3f);
        g.fillEllipse(ix + iconSize - 4.9f, iy + iconSize - 4.9f, 2.3f, 2.3f);
        g.fillEllipse(ix + iconSize * 0.5f - 1.15f, iy + iconSize * 0.5f - 1.15f, 2.3f, 2.3f);

        g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        g.setColour(isDown ? juce::Colours::white : Palette::textPrimary);
        g.drawText(button.getButtonText(),
                   bounds.withTrimmedLeft(22.0f),
                   juce::Justification::centred, false);
        return;
    }

    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.setColour(Palette::textPrimary);
    g.drawText(button.getButtonText(), bounds, juce::Justification::centred, false);
}

void GlitchLookAndFeel::drawToggleButton(juce::Graphics& g,
                                         juce::ToggleButton& button,
                                         bool isHighlighted,
                                         bool)
{
    const auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);
    const bool on = button.getToggleState();
    const juce::Colour accent = Palette::cyan;

    g.setColour(on ? accent.withAlpha(isHighlighted ? 0.25f : 0.16f) : Palette::cardBg);
    g.fillRoundedRectangle(bounds, 7.0f);

    g.setColour(on ? accent.withAlpha(0.85f) : Palette::cardBorder.brighter(isHighlighted ? 0.25f : 0.0f));
    g.drawRoundedRectangle(bounds, 7.0f, 1.3f);

    // LED indicator dot
    const float ledR = 4.0f;
    const float ledX = bounds.getX() + 13.0f;
    const float ledY = bounds.getCentreY();
    if (on)
    {
        g.setColour(accent.withAlpha(0.35f));
        g.fillEllipse(ledX - ledR * 1.9f, ledY - ledR * 1.9f, ledR * 3.8f, ledR * 3.8f);
        g.setColour(accent);
    }
    else
    {
        g.setColour(Palette::textMuted.withAlpha(0.45f));
    }
    g.fillEllipse(ledX - ledR, ledY - ledR, ledR * 2.0f, ledR * 2.0f);

    g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
    g.setColour(on ? Palette::textPrimary : Palette::textMuted);
    g.drawText(button.getButtonText(),
               bounds.withTrimmedLeft(22.0f).withTrimmedRight(6.0f),
               juce::Justification::centred, false);
}

//==============================================================================
void GatePatternVisualizer::updateState(const glitchfx::dsp::GatePattern& newPattern,
                                        int playheadStep,
                                        float effectiveGate,
                                        float liveGateGain)
{
    pattern = newPattern;
    currentStep = juce::jlimit(0, glitchfx::dsp::GatePattern::kNumSteps - 1, playheadStep);
    effGate = juce::jlimit(0.0f, 1.0f, effectiveGate);
    gateGain = juce::jlimit(0.0f, 1.0f, liveGateGain);
    repaint();
}

void GatePatternVisualizer::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(Palette::bgDark.brighter(0.04f));
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(Palette::cardBorder);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);

    const auto area = bounds.reduced(8.0f, 8.0f);
    constexpr int kSteps = glitchfx::dsp::GatePattern::kNumSteps;
    const float gap = 3.0f;
    const float stepW = (area.getWidth() - gap * (kSteps - 1)) / static_cast<float>(kSteps);

    for (int i = 0; i < kSteps; ++i)
    {
        const float sx = area.getX() + i * (stepW + gap);
        const float sy = area.getY();
        const float sh = area.getHeight();
        const auto cell = juce::Rectangle<float>(sx, sy, stepW, sh);

        // Beat divider highlight every 4 steps
        const bool isBeat = (i % 4 == 0);
        g.setColour(isBeat ? Palette::trackDark.brighter(0.12f) : Palette::trackDark.withAlpha(0.75f));
        g.fillRoundedRectangle(cell, 3.0f);

        const float openGain = glitchfx::dsp::GatePattern::computeStepGain(
            pattern.stepThreshold[static_cast<size_t>(i)], effGate);

        // Filled bar height proportional to active gate gain for this step
        const float barH = std::max(3.0f, (sh - 4.0f) * openGain);
        const auto barRect = juce::Rectangle<float>(sx + 1.5f, sy + sh - barH - 2.0f, stepW - 3.0f, barH);

        if (openGain > 0.05f)
        {
            const juce::Colour col = (i == currentStep) ? Palette::amber.brighter(0.35f) : Palette::amber;
            g.setColour(col.withAlpha(0.35f + 0.65f * openGain));
            g.fillRoundedRectangle(barRect, 2.0f);
        }
        else
        {
            // Muted step dropout indicator
            g.setColour(Palette::coral.withAlpha(0.28f));
            g.drawLine(sx + 3.0f, sy + sh * 0.5f, sx + stepW - 3.0f, sy + sh * 0.5f, 1.5f);
        }

        // Playhead column outline
        if (i == currentStep)
        {
            g.setColour(juce::Colours::white.withAlpha(0.75f));
            g.drawRoundedRectangle(cell.reduced(0.5f), 3.0f, 1.5f);
        }
    }

    juce::ignoreUnused(gateGain);
}

//==============================================================================
void SlicePatternVisualizer::updateState(const glitchfx::dsp::SlicePattern& newPattern,
                                         int activeSliceCount,
                                         int playheadSlice,
                                         float glitchMacro)
{
    pattern = newPattern;
    numSlices = juce::jlimit(2, glitchfx::dsp::SlicePattern::kMaxSlices, activeSliceCount);
    currentSlice = juce::jlimit(0, numSlices - 1, playheadSlice);
    macro = juce::jlimit(0.0f, 1.0f, glitchMacro);
    repaint();
}

void SlicePatternVisualizer::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(Palette::bgDark.brighter(0.04f));
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(Palette::cardBorder);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);

    const auto area = bounds.reduced(8.0f, 8.0f);
    const float gap = (numSlices >= 32) ? 1.5f : (numSlices >= 16 ? 2.5f : 3.5f);
    const float slotW = (area.getWidth() - gap * (numSlices - 1)) / static_cast<float>(numSlices);

    for (int i = 0; i < numSlices; ++i)
    {
        const float sx = area.getX() + i * (slotW + gap);
        const auto cell = juce::Rectangle<float>(sx, area.getY(), slotW, area.getHeight());

        const int src = static_cast<int>(pattern.sourceSlice[static_cast<size_t>(i)]) % numSlices;
        const bool isFrozen = (pattern.frozen[static_cast<size_t>(i)] != 0);
        const bool isReordered = (src != i);

        // Height reflects which source slice index is mapped here
        const float normSrc = (numSlices > 1) ? static_cast<float>(src) / static_cast<float>(numSlices - 1) : 0.5f;
        const float hue = 0.52f + normSrc * 0.28f; // cyan -> violet gradient across slices
        juce::Colour baseCol = isFrozen ? Palette::cyan : juce::Colour::fromHSV(hue, 0.72f, 0.92f, 1.0f);
        if (!isReordered && !isFrozen)
            baseCol = Palette::emerald;

        const float alpha = 0.25f + 0.65f * (0.35f + 0.65f * macro);
        g.setColour(Palette::trackDark.withAlpha(0.7f));
        g.fillRoundedRectangle(cell, numSlices >= 32 ? 1.5f : 3.0f);

        const float barH = std::max(8.0f, (cell.getHeight() - 4.0f) * (0.32f + 0.68f * normSrc));
        const auto fillRect = juce::Rectangle<float>(cell.getX() + 1.0f, cell.getBottom() - barH - 2.0f,
                                                     std::max(1.0f, cell.getWidth() - 2.0f), barH);
        g.setColour(baseCol.withAlpha(alpha));
        g.fillRoundedRectangle(fillRect, numSlices >= 32 ? 1.0f : 2.0f);

        // Top stripe denotes frozen micro-loop slice
        if (isFrozen)
        {
            g.setColour(juce::Colours::white.withAlpha(0.9f));
            g.fillRect(cell.getX() + 1.0f, cell.getY() + 2.0f, std::max(1.0f, cell.getWidth() - 2.0f), 3.0f);
        }

        // Source slice label when wide enough
        if (numSlices <= 16)
        {
            g.setColour(Palette::textPrimary.withAlpha(0.92f));
            g.setFont(juce::Font(juce::FontOptions(numSlices <= 8 ? 11.0f : 8.5f, juce::Font::bold)));
            g.drawText(juce::String(src + 1), cell, juce::Justification::centred, false);
        }

        if (i == currentSlice)
        {
            g.setColour(juce::Colours::white.withAlpha(0.85f));
            g.drawRoundedRectangle(cell.reduced(0.5f), numSlices >= 32 ? 1.5f : 3.0f, 1.5f);
        }
    }
}

} // namespace glitchfx::ui
