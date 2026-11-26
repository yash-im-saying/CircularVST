#pragma once

#include "../Plugin/CircularProcessor.h"
#include "CircularLookAndFeel.h"
#include "Widgets.h"

#include <array>
#include <juce_gui_extra/juce_gui_extra.h>
#include <memory>

namespace circular::ui
{

class SingleEnvStrip final : public juce::Component
{
public:
    SingleEnvStrip(CircularProcessor& processor,
                   const juce::String& envKey,
                   const juce::String& title,
                   int telemetryIdx,
                   juce::Colour accent);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void refreshDisplay() { curveView_.repaint(); }

private:
    juce::String title_;
    juce::Colour accent_;
    EnvelopeCurveView curveView_;
    std::unique_ptr<HardwareKnob> atk_;
    std::unique_ptr<HardwareKnob> dec_;
    std::unique_ptr<HardwareKnob> sus_;
    std::unique_ptr<HardwareKnob> rel_;
    std::unique_ptr<HardwareKnob> crv_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SingleEnvStrip)
};

class FilterSlotPanel final : public juce::Component
{
public:
    FilterSlotPanel(CircularProcessor& processor, int oscIdx0Based, int slotIdx0Based);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void refreshDisplay() { responseView_.repaint(); }

private:
    int oscIdx_{0};
    int slotIdx_{0};
    juce::String title_;
    juce::ToggleButton bypassBtn_;
    juce::ComboBox topoBox_;
    FilterResponseView responseView_;
    std::unique_ptr<HardwareKnob> cutoff_;
    std::unique_ptr<HardwareKnob> res_;
    std::unique_ptr<HardwareKnob> drive_;
    std::unique_ptr<HardwareKnob> keyTrack_;
    std::unique_ptr<HardwareKnob> envAmt_;
    std::unique_ptr<HardwareKnob> mix_;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> topoAtt_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FilterSlotPanel)
};

class OscChannelStrip final : public juce::Component
{
public:
    OscChannelStrip(CircularProcessor& processor, int oscIdx0Based);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void refreshDisplays();

private:
    int oscIdx_{0};
    juce::String title_;
    juce::ToggleButton bypassBtn_;
    juce::ComboBox waveBox_;
    WavetableWaveformView scopeView_;
    std::unique_ptr<HardwareKnob> octave_;
    std::unique_ptr<HardwareKnob> semi_;
    std::unique_ptr<HardwareKnob> fine_;
    std::unique_ptr<HardwareKnob> level_;
    std::unique_ptr<HardwareKnob> pan_;
    std::unique_ptr<HardwareKnob> phase_;
    std::unique_ptr<HardwareKnob> shape_;
    std::unique_ptr<HardwareKnob> drift_;

    std::unique_ptr<FilterSlotPanel> filterA_;
    std::unique_ptr<FilterSlotPanel> filterB_;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> waveAtt_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OscChannelStrip)
};

/**
 * Tab 1: Complete Analog Console (Voice Bar, 3x Osc + 6x Sequential Filter A->B,
 * Dual-Mode Non-Destructive Amp Env Console + Mod Env 1/2).
 */
class MainSynthTab final : public juce::Component
{
public:
    explicit MainSynthTab(CircularProcessor& processor);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void refreshTelemetryDisplays();

private:
    void syncEnvModeVisibility();

    CircularProcessor& processor_;

    // Global Voice & Mode Strip
    std::unique_ptr<HardwareKnob> voiceCount_;
    juce::ComboBox playModeBox_;
    juce::ComboBox notePrioBox_;
    std::unique_ptr<HardwareKnob> glide_;
    juce::ComboBox ampEnvModeBox_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> playModeAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> notePrioAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> ampModeAtt_;

    std::array<std::unique_ptr<OscChannelStrip>, kNumOscillators> oscChannels_;

    // Envelope Bay: Mode A (osc1/2/3 selector buttons + strips) vs Mode B (Master strip), plus Mod 1 / Mod 2
    std::array<juce::TextButton, kNumOscillators> perOscSelectBtns_;
    int selectedPerOscEnv_{0};
    std::array<std::unique_ptr<SingleEnvStrip>, kNumOscillators> perOscEnvStrips_;
    std::unique_ptr<SingleEnvStrip> masterEnvStrip_;

    std::array<juce::TextButton, kNumModEnvs> modEnvSelectBtns_;
    int selectedModEnv_{0};
    std::array<std::unique_ptr<SingleEnvStrip>, kNumModEnvs> modEnvStrips_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainSynthTab)
};

} // namespace circular::ui
