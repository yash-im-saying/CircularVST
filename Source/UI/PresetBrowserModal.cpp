#include "PresetBrowserModal.h"
#include "../State/FactoryLibrary.h"

namespace circular::ui
{

PresetBrowserModal::PresetBrowserModal(CircularProcessor& processor)
    : processor_(processor)
{
    searchBox_.setTextToShowWhenEmpty("Search name, tag, author, folder...", colors::kMutedBrass);
    searchBox_.onTextChange = [this]() { refreshList(); };
    addAndMakeVisible(searchBox_);

    categoryBox_.addItemList({
        "All", "Dark Ambient Keys", "Pads", "Leads", "Basses", "Bells",
        "Brass & Winds", "Keys", "Piano", "Electric Piano", "Rhodes",
        "Choir", "Organ", "Dark Textures", "Soundscapes", "Plucks", "Init"
    }, 1);
    categoryBox_.setSelectedId(1, juce::dontSendNotification);
    categoryBox_.onChange = [this]() { refreshList(); };
    addAndMakeVisible(categoryBox_);

    listBox_.setModel(this);
    listBox_.setRowHeight(24);
    listBox_.setColour(juce::ListBox::backgroundColourId, colors::kOledBg);
    addAndMakeVisible(listBox_);

    saveNameBox_.setTextToShowWhenEmpty("Preset Name...", colors::kMutedBrass);
    saveFolderBox_.setTextToShowWhenEmpty("Subfolder (optional)", colors::kMutedBrass);
    addAndMakeVisible(saveNameBox_);
    addAndMakeVisible(saveFolderBox_);

    saveBtn_.setButtonText("SAVE .CIRC");
    saveBtn_.onClick = [this]()
    {
        const auto name = saveNameBox_.getText().trim();
        if (name.isEmpty())
            return;
        state::PresetMetadata meta;
        meta.name = name.toStdString();
        meta.author = "User";
        const auto cat = categoryBox_.getText();
        meta.category = (cat == "All" || cat.isEmpty()) ? "Init" : cat.toStdString();
        processor_.getPresetManager().saveUserPreset(saveFolderBox_.getText().trim(), name, meta);
        refreshList();
        if (onPresetChanged_)
            onPresetChanged_();
    };
    addAndMakeVisible(saveBtn_);

    newFolderBtn_.setButtonText("+ FOLDER");
    newFolderBtn_.onClick = [this]()
    {
        const auto rel = saveFolderBox_.getText().trim();
        if (rel.isNotEmpty())
            processor_.getPresetManager().createUserFolder(rel);
    };
    addAndMakeVisible(newFolderBtn_);

    importBtn_.setButtonText("IMPORT");
    importBtn_.onClick = [this]()
    {
        fileChooser_ = std::make_shared<juce::FileChooser>(
            "Import .circ Preset",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
            "*.circ");
        juce::Component::SafePointer<PresetBrowserModal> safeThis(this);
        fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [safeThis](const juce::FileChooser& fc)
        {
            if (safeThis == nullptr)
                return;
            const auto f = fc.getResult();
            if (f.existsAsFile())
            {
                safeThis->processor_.getPresetManager().importPresetFile(f, safeThis->saveFolderBox_.getText().trim());
                safeThis->refreshList();
            }
        });
    };
    addAndMakeVisible(importBtn_);

    exportBtn_.setButtonText("EXPORT");
    exportBtn_.onClick = [this]()
    {
        const int sel = listBox_.getSelectedRow();
        if (sel < 0 || sel >= static_cast<int>(entries_.size()))
            return;
        const auto srcFile = entries_[static_cast<size_t>(sel)].file;
        fileChooser_ = std::make_shared<juce::FileChooser>(
            "Export .circ Preset",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(srcFile.getFileName()),
            "*.circ");
        juce::Component::SafePointer<PresetBrowserModal> safeThis(this);
        fileChooser_->launchAsync(juce::FileBrowserComponent::saveMode,
                                  [safeThis, srcFile](const juce::FileChooser& fc)
        {
            if (safeThis == nullptr)
                return;
            const auto dst = fc.getResult();
            if (dst != juce::File())
                safeThis->processor_.getPresetManager().exportPresetFile(srcFile, dst);
        });
    };
    addAndMakeVisible(exportBtn_);

    deleteBtn_.setButtonText("DELETE");
    deleteBtn_.onClick = [this]()
    {
        const int sel = listBox_.getSelectedRow();
        if (sel < 0 || sel >= static_cast<int>(entries_.size()))
            return;
        const auto& e = entries_[static_cast<size_t>(sel)];
        if (!e.isFactory)
        {
            processor_.getPresetManager().deletePreset(e.file);
            refreshList();
        }
    };
    addAndMakeVisible(deleteBtn_);

    closeBtn_.setButtonText("CLOSE");
    closeBtn_.onClick = [this]() { setVisible(false); };
    addAndMakeVisible(closeBtn_);

    refreshList();
}

void PresetBrowserModal::refreshList()
{
    auto& pm = processor_.getPresetManager();
    if (!pm.hasFactoryDirOverride() && pm.scanPresets({}, {}, true, false).empty())
    {
        state::FactoryLibrary::installToDirectory(
            pm, processor_.getAudioEngine(), processor_.getAPVTS(), pm.getFactoryPresetsDirectory());
    }

    const auto cat = categoryBox_.getText();
    const juce::String catFilter = (cat == "All") ? juce::String() : cat;
    entries_ = pm.scanPresets(searchBox_.getText(), catFilter, true, true);
    listBox_.updateContent();
    repaint();
}

int PresetBrowserModal::getNumRows()
{
    return static_cast<int>(entries_.size());
}

void PresetBrowserModal::paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected)
{
    if (rowNumber < 0 || rowNumber >= static_cast<int>(entries_.size()))
        return;

    const auto& e = entries_[static_cast<size_t>(rowNumber)];
    g.fillAll(rowIsSelected ? colors::kAgedBrass.withAlpha(0.25f) : (rowNumber % 2 == 0 ? colors::kOledBg : colors::kChassisBg));

    g.setColour(e.isFactory ? colors::kAgedBrass : colors::kEmeraldLed);
    g.fillRoundedRectangle(6.0f, 5.0f, 44.0f, static_cast<float>(height) - 10.0f, 2.5f);
    g.setColour(colors::kOledBg);
    g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
    g.drawText(e.isFactory ? "FACT" : "USER", 6, 5, 44, height - 10, juce::Justification::centred);

    g.setColour(rowIsSelected ? colors::kAmberGlow : colors::kIvorySilk);
    g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    g.drawText(e.name, 58, 0, width / 2 - 60, height, juce::Justification::centredLeft, true);

    g.setColour(colors::kWarmStone);
    g.setFont(juce::FontOptions(11.0f));
    const juce::String rightMeta = e.category + (e.folderRelativePath.isNotEmpty() ? ("  [" + e.folderRelativePath + "]") : "");
    g.drawText(rightMeta, width / 2, 0, width / 2 - 12, height, juce::Justification::centredRight, true);
}

void PresetBrowserModal::selectedRowsChanged(int lastRowSelected)
{
    if (lastRowSelected >= 0 && lastRowSelected < static_cast<int>(entries_.size()))
    {
        processor_.getPresetManager().loadPreset(entries_[static_cast<size_t>(lastRowSelected)].file);
        if (onPresetChanged_)
            onPresetChanged_();
    }
}

void PresetBrowserModal::listBoxItemDoubleClicked(int row, const juce::MouseEvent&)
{
    selectedRowsChanged(row);
    setVisible(false);
}

void PresetBrowserModal::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black.withAlpha(0.65f));
    const auto card = getLocalBounds().reduced(70, 44).toFloat();
    CircularLookAndFeel::paintModulePanel(g, card, "CIRCULAR PRESET VAULT (.CIRC)", colors::kAmberGlow);
}

void PresetBrowserModal::resized()
{
    auto card = getLocalBounds().reduced(70, 44).reduced(10);
    auto hdr = card.removeFromTop(22);
    closeBtn_.setBounds(hdr.removeFromRight(68));

    card.removeFromTop(6);
    auto filters = card.removeFromTop(26);
    categoryBox_.setBounds(filters.removeFromRight(180));
    filters.removeFromRight(6);
    searchBox_.setBounds(filters);

    card.removeFromTop(6);
    auto bottom = card.removeFromBottom(56);
    auto rowSave = bottom.removeFromTop(26);
    deleteBtn_.setBounds(rowSave.removeFromRight(66));
    rowSave.removeFromRight(4);
    exportBtn_.setBounds(rowSave.removeFromRight(66));
    rowSave.removeFromRight(4);
    importBtn_.setBounds(rowSave.removeFromRight(66));
    rowSave.removeFromRight(6);
    saveBtn_.setBounds(rowSave.removeFromRight(92));
    rowSave.removeFromRight(6);
    newFolderBtn_.setBounds(rowSave.removeFromRight(80));
    rowSave.removeFromRight(6);
    saveFolderBox_.setBounds(rowSave.removeFromRight(160));
    rowSave.removeFromRight(6);
    saveNameBox_.setBounds(rowSave);

    card.removeFromBottom(6);
    listBox_.setBounds(card);
}

} // namespace circular::ui
