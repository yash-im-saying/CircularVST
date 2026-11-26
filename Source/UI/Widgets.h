#pragma once

#include "../Plugin/CircularProcessor.h"
#include "CircularLookAndFeel.h"

#include <juce_gui_extra/juce_gui_extra.h>
#include <memory>

namespace circular::ui
{

/**
 * Hardware rotary knob bound cleanly to APVTS with engraved label and live readout.
 */
class HardwareKnob final : public juce::Component
{
public:
    HardwareKnob(juce::AudioProcessorValueTreeState& apvts,
                 const juce::String& paramId,
                 const juce::String& shortLabel,
                 juce::Colour accentColour = colors::kAmberGlow);

    void resized() override;
    void paint(juce::Graphics& g) override;

    [[nodiscard]] juce::Slider& getSlider() noexcept { return slider_; }

private:
    juce::String labelText_;
    juce::Colour accent_;
    juce::Slider slider_;
    juce::Label nameLabel_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareKnob)
};

/**
 * Live OLED oscillator / wavetable scope with .wav file loader and factory table selector.
 */
class WavetableWaveformView final : public juce::Component
{
public:
    WavetableWaveformView(CircularProcessor& processor, int oscIndex0Based);

    void paint(juce::Graphics& g) override;
    void mouseUp(const juce::MouseEvent& e) override;

private:
    void showTableMenu();

    CircularProcessor& processor_;
    int oscIdx_{0};
    std::shared_ptr<juce::FileChooser> fileChooser_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WavetableWaveformView)
};

/**
 * Interactive log-frequency filter response display using FilterEngine::evaluateMagnitudeResponse().
 * Drag horizontally/vertically to scrub cutoff & resonance live.
 */
class FilterResponseView final : public juce::Component
{
public:
    FilterResponseView(CircularProcessor& processor, int oscIndex0Based, int slotIndex0Based);

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;

private:
    void applyPointerEdit(juce::Point<float> pos);

    CircularProcessor& processor_;
    int oscIdx_{0};
    int slotIdx_{0};
    juce::String prefix_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FilterResponseView)
};

/**
 * Interactive ADSR envelope curve OLED display with live activity dot.
 */
class EnvelopeCurveView final : public juce::Component
{
public:
    EnvelopeCurveView(CircularProcessor& processor, const juce::String& envKey, int telemetryIdx);

    void setEnvKey(const juce::String& newKey, int newTelemetryIdx);
    void paint(juce::Graphics& g) override;

private:
    CircularProcessor& processor_;
    juce::String envKey_;
    int telemetryIdx_{0};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EnvelopeCurveView)
};

/**
 * Live LFO oscilloscope curve reading live LFO shape & telemetry value.
 */
class LfoScopeView final : public juce::Component
{
public:
    LfoScopeView(CircularProcessor& processor, int lfoIndex0Based);

    void paint(juce::Graphics& g) override;

private:
    CircularProcessor& processor_;
    int lfoIdx_{0};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LfoScopeView)
};

/**
 * Live Parametric EQ curve driven by EffectsChain::evaluateEqMagnitudeResponse().
 */
class EqResponseView final : public juce::Component
{
public:
    explicit EqResponseView(CircularProcessor& processor);

    void paint(juce::Graphics& g) override;

private:
    CircularProcessor& processor_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EqResponseView)
};

} // namespace circular::ui
