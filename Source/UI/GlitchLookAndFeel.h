#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../DSP/GlitchDSPChain.h"

#include <array>

namespace glitchfx::ui
{

struct Palette
{
    static inline const juce::Colour bgDark      { 0xFF0B0E14 };
    static inline const juce::Colour bgMid       { 0xFF121722 };
    static inline const juce::Colour cardBg      { 0xFF161C28 };
    static inline const juce::Colour subCardBg   { 0xFF101520 };
    static inline const juce::Colour cardBorder  { 0xFF263044 };
    static inline const juce::Colour trackDark   { 0xFF1F2738 };
    static inline const juce::Colour textPrimary { 0xFFF1F5F9 };
    static inline const juce::Colour textMuted   { 0xFF8B9AB5 };
    static inline const juce::Colour cyan        { 0xFF00E5FF };
    static inline const juce::Colour violet      { 0xFFB56BFF };
    static inline const juce::Colour coral       { 0xFFFF6B35 };
    static inline const juce::Colour amber       { 0xFFFFB703 };
    static inline const juce::Colour emerald     { 0xFF2EC4B6 };
};

/**
 * Custom JUCE LookAndFeel_V4 delivering a sleek modern dark EDM macro-console style.
 * Supports:
 *   - "accentColour" property on sliders and toggle buttons
 *   - "isMacro" property on the centerpiece GLITCH dial
 *   - "isBipolar" property on center-zero knobs (PITCH)
 *   - "isPowerPill" property on compact per-module ON/OFF toggle switches
 */
class GlitchLookAndFeel : public juce::LookAndFeel_V4
{
public:
    GlitchLookAndFeel();

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override;

    void drawLinearSlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPos,
                          float minSliderPos,
                          float maxSliderPos,
                          juce::Slider::SliderStyle style,
                          juce::Slider& slider) override;

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

    void drawButtonText(juce::Graphics& g,
                        juce::TextButton& button,
                        bool shouldDrawButtonAsHighlighted,
                        bool shouldDrawButtonAsDown) override;

    void drawToggleButton(juce::Graphics& g,
                          juce::ToggleButton& button,
                          bool shouldDrawButtonAsHighlighted,
                          bool shouldDrawButtonAsDown) override;
};

/**
 * Drag-and-drop sample waveform & live track input display with animated grain playheads.
 */
class SampleWaveformDisplay : public juce::Component
{
public:
    static constexpr int kPreviewBins = 256;

    void setSampleData(bool hasSample,
                       const juce::String& name,
                       double durationSec,
                       const std::array<float, kPreviewBins>& peaks);

    void updateLiveState(bool sampleSourceMode,
                         bool textureEnabled,
                         float mainPlayheadNorm,
                         const std::array<float, glitchfx::dsp::TextureEngine::kNumTelemetryPlayheads>& grainPh,
                         const std::array<float, glitchfx::dsp::VisualTelemetry::kLiveWaveBins>& livePeaks,
                         int liveWriteIdx);

    void setDragOver(bool dragOver);

    void paint(juce::Graphics& g) override;

private:
    bool sampleLoaded = false;
    bool sampleMode = false;
    bool texEnabled = true;
    bool isDragOver = false;
    juce::String sampleName;
    double sampleDuration = 0.0;
    float playheadNorm = -1.0f;

    std::array<float, kPreviewBins> samplePeaks{};
    std::array<float, glitchfx::dsp::TextureEngine::kNumTelemetryPlayheads> grainPlayheads{};
    std::array<float, glitchfx::dsp::VisualTelemetry::kLiveWaveBins> liveWave{};
    int liveWriteBin = 0;
};

/**
 * Compact 16-step rhythmic gate visualizer with live playhead, effective dropout preview,
 * and bypassed dimming state.
 */
class GatePatternVisualizer : public juce::Component
{
public:
    void updateState(const glitchfx::dsp::GatePattern& newPattern,
                     int playheadStep,
                     float effectiveGate,
                     float liveGateGain,
                     bool isEnabled);

    void paint(juce::Graphics& g) override;

private:
    glitchfx::dsp::GatePattern pattern = glitchfx::dsp::GatePattern::makeDefault();
    int currentStep = 0;
    float effGate = 0.0f;
    float gateGain = 1.0f;
    bool enabled = false;
};

/**
 * Compact slice reorder & freeze visualizer adapting dynamically to 2, 4, 8, 16, or 32 slices,
 * with bypassed dimming state.
 */
class SlicePatternVisualizer : public juce::Component
{
public:
    void updateState(const glitchfx::dsp::SlicePattern& newPattern,
                     int activeSliceCount,
                     int playheadSlice,
                     float glitchMacro,
                     bool isEnabled);

    void paint(juce::Graphics& g) override;

private:
    glitchfx::dsp::SlicePattern pattern = glitchfx::dsp::SlicePattern::makeDefault();
    int numSlices = 8;
    int currentSlice = 0;
    float macro = 0.5f;
    bool enabled = false;
};

} // namespace glitchfx::ui
