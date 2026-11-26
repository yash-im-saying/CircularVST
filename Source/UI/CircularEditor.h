#pragma once

#include "../Plugin/CircularProcessor.h"
#include "CircularLookAndFeel.h"
#include "MainSynthTab.h"
#include "ModFxTab.h"
#include "NakedViewComponent.h"
#include "PatchbayTab.h"
#include "PresetBrowserModal.h"
#include "Widgets.h"

#include <array>
#include <juce_gui_extra/juce_gui_extra.h>
#include <memory>

namespace circular::ui
{

/**
 * Top-level Native JUCE 8 Direct2D Hardware Synthesizer UI ("Walnut & Brass Console").
 */
class CircularEditor final : public juce::AudioProcessorEditor,
                             private juce::Timer
{
public:
    explicit CircularEditor(CircularProcessor& processor);
    ~CircularEditor() override;

    void setActiveTab(int tabIndex);
    void setNakedViewActive(bool naked);
    [[nodiscard]] int getActiveTab() const noexcept { return activeTab_; }
    [[nodiscard]] bool isNakedViewActive() const noexcept { return nakedViewActive_; }
    [[nodiscard]] NakedViewComponent& getNakedView() noexcept { return nakedView_; }
    void openPresetBrowser(bool open);

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void stepPreset(int delta);
    void refreshPresetLabel();

    CircularProcessor& processor_;
    CircularLookAndFeel lookAndFeel_;

    int activeTab_{0};
    bool nakedViewActive_{false};
    uint32_t lastSeq_{0};
    float meterPeakL_{0.0f};
    float meterPeakR_{0.0f};
    uint32_t activeVoiceCount_{0};

    // Header Controls
    juce::TextButton prevPresetBtn_;
    juce::TextButton presetPillBtn_;
    juce::TextButton nextPresetBtn_;
    juce::TextButton saveQuickBtn_;
    juce::TextButton initQuickBtn_;

    std::array<juce::TextButton, 3> tabBtns_;
    juce::TextButton nakedToggleBtn_;
    std::unique_ptr<HardwareKnob> masterGainKnob_;

    // Main Content Bays
    MainSynthTab synthTab_;
    ModFxTab modFxTab_;
    PatchbayTab patchbayTab_;
    NakedViewComponent nakedView_;
    PresetBrowserModal presetModal_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CircularEditor)
};

} // namespace circular::ui
