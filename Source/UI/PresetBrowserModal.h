#pragma once

#include "../Plugin/CircularProcessor.h"
#include "CircularLookAndFeel.h"

#include <juce_gui_extra/juce_gui_extra.h>
#include <vector>

namespace circular::ui
{

/**
 * Hardware-themed modal drawer for .circ preset browsing, search, nested folder creation,
 * saving, importing, and exporting.
 */
class PresetBrowserModal final : public juce::Component,
                                 private juce::ListBoxModel
{
public:
    explicit PresetBrowserModal(CircularProcessor& processor);

    void setOnPresetChanged(std::function<void()> cb) { onPresetChanged_ = std::move(cb); }
    void refreshList();

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    int getNumRows() override;
    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override;
    void selectedRowsChanged(int lastRowSelected) override;

    CircularProcessor& processor_;
    std::function<void()> onPresetChanged_;
    std::vector<state::PresetEntry> entries_;
    std::shared_ptr<juce::FileChooser> fileChooser_;

    juce::TextEditor searchBox_;
    juce::ComboBox categoryBox_;
    juce::ListBox listBox_;

    juce::TextEditor saveNameBox_;
    juce::TextEditor saveFolderBox_;
    juce::TextButton saveBtn_;
    juce::TextButton newFolderBtn_;
    juce::TextButton importBtn_;
    juce::TextButton exportBtn_;
    juce::TextButton deleteBtn_;
    juce::TextButton closeBtn_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PresetBrowserModal)
};

} // namespace circular::ui
