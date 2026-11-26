#pragma once

#include "../Plugin/CircularProcessor.h"
#include "CircularLookAndFeel.h"
#include "Widgets.h"

#include <array>
#include <juce_gui_extra/juce_gui_extra.h>
#include <memory>
#include <vector>

namespace circular::ui
{

class LfoModulePanel final : public juce::Component
{
public:
    LfoModulePanel(CircularProcessor& processor, int lfoIdx0Based);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void refreshDisplay() { scopeView_.repaint(); }

private:
    juce::String title_;
    juce::ComboBox shapeBox_;
    juce::ComboBox syncDivBox_;
    juce::ToggleButton syncBtn_;
    juce::ToggleButton bipolarBtn_;
    juce::ToggleButton retrigBtn_;
    juce::ToggleButton polyBtn_;
    LfoScopeView scopeView_;
    std::unique_ptr<HardwareKnob> rate_;
    std::unique_ptr<HardwareKnob> phase_;
    std::unique_ptr<HardwareKnob> fade_;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> shapeAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> syncDivAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> syncAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bipolarAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> retrigAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> polyAtt_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LfoModulePanel)
};

class ModMatrixPanel final : public juce::Component
{
public:
    explicit ModMatrixPanel(CircularProcessor& processor);
    ~ModMatrixPanel() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void rebuildRowsFromGraph();
    void syncIfGraphChanged();

private:
    struct RowWidgets;

    CircularProcessor& processor_;
    juce::TextButton addBtn_;
    juce::TextButton clearBtn_;
    juce::Viewport viewport_;
    juce::Component rowsContainer_;
    std::vector<std::unique_ptr<RowWidgets>> rows_;
    uint64_t lastSeenVersion_{0};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ModMatrixPanel)
};

/**
 * Tab 2: Master LFOs 1-4, Unified Modulation Matrix (Single Source of Truth w/ Patchbay),
 * and Reorderable 8-Module Stereo Master FX Rack.
 */
class ModFxTab final : public juce::Component
{
public:
    explicit ModFxTab(CircularProcessor& processor);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void refreshTelemetryDisplays();

private:
    struct FxModuleCard : public juce::Component
    {
        FxModuleCard(const juce::String& title, juce::Colour accent);
        void paint(juce::Graphics& g) override;
        void resized() override;

        juce::String title_;
        juce::Colour accent_;
        juce::ToggleButton bypassBtn_;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt_;
        std::vector<std::unique_ptr<HardwareKnob>> knobs_;
        std::vector<std::unique_ptr<juce::ComboBox>> combos_;
        std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAtts_;
        std::vector<std::unique_ptr<juce::ToggleButton>> toggles_;
        std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> toggleAtts_;
        std::unique_ptr<EqResponseView> eqView_;
    };

    void rebuildOrderBar();
    void moveOrderSlot(int slotIdx, int delta);

    CircularProcessor& processor_;
    std::array<std::unique_ptr<LfoModulePanel>, kNumMasterLfos> lfoPanels_;
    std::unique_ptr<ModMatrixPanel> matrixPanel_;

    // Reorderable FX Chain Strip
    int focusedOrderSlot_{0};
    std::array<juce::TextButton, kNumFxModules> orderSlotBtns_;
    juce::TextButton moveLeftBtn_;
    juce::TextButton moveRightBtn_;
    juce::TextButton resetOrderBtn_;

    std::array<std::unique_ptr<FxModuleCard>, kNumFxModules> fxCards_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ModFxTab)
};

} // namespace circular::ui
