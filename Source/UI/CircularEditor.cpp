#include "CircularEditor.h"
#include "../Core/ParameterInterface.h"
#include "../State/FactoryLibrary.h"

#include <algorithm>
#include <cmath>

namespace circular::ui
{

CircularEditor::CircularEditor(CircularProcessor& processor)
    : AudioProcessorEditor(&processor)
    , processor_(processor)
    , synthTab_(processor)
    , modFxTab_(processor)
    , patchbayTab_(processor)
    , nakedView_(processor)
    , presetModal_(processor)
{
    setLookAndFeel(&lookAndFeel_);

    prevPresetBtn_.setButtonText("<");
    prevPresetBtn_.onClick = [this]() { stepPreset(-1); };
    nextPresetBtn_.setButtonText(">");
    nextPresetBtn_.onClick = [this]() { stepPreset(1); };

    presetPillBtn_.onClick = [this]() { openPresetBrowser(!presetModal_.isVisible()); };

    saveQuickBtn_.setButtonText("SAVE");
    saveQuickBtn_.onClick = [this]() { openPresetBrowser(true); };

    initQuickBtn_.setButtonText("INIT");
    initQuickBtn_.onClick = [this]()
    {
        processor_.getPresetManager().initDefaultPatch();
        refreshPresetLabel();
        synthTab_.refreshTelemetryDisplays();
        modFxTab_.refreshTelemetryDisplays();
        patchbayTab_.repaint();
    };

    for (auto* b : {&prevPresetBtn_, &presetPillBtn_, &nextPresetBtn_, &saveQuickBtn_, &initQuickBtn_})
        addAndMakeVisible(*b);

    const char* tabTitles[3] = {"SYNTH", "MOD & FX", "PATCHBAY"};
    for (int i = 0; i < 3; ++i)
    {
        tabBtns_[static_cast<size_t>(i)].setButtonText(tabTitles[i]);
        tabBtns_[static_cast<size_t>(i)].onClick = [this, i]()
        {
            setNakedViewActive(false);
            setActiveTab(i);
        };
        addAndMakeVisible(tabBtns_[static_cast<size_t>(i)]);
    }

    nakedToggleBtn_.setButtonText("NAKED PCB");
    nakedToggleBtn_.setClickingTogglesState(true);
    nakedToggleBtn_.onClick = [this]() { setNakedViewActive(nakedToggleBtn_.getToggleState()); };
    addAndMakeVisible(nakedToggleBtn_);

    masterGainKnob_ = std::make_unique<HardwareKnob>(processor_.getAPVTS(), param_ids::kMasterGainDb, "OUT");
    masterGainKnob_->getSlider().setTextBoxStyle(juce::Slider::TextBoxBelow, false, 60, 13);
    masterGainKnob_->getSlider().textFromValueFunction = [](double v) { return juce::String(v, 1) + " dB"; };
    masterGainKnob_->getSlider().updateText();
    addAndMakeVisible(*masterGainKnob_);

    addAndMakeVisible(synthTab_);
    addChildComponent(modFxTab_);
    addChildComponent(patchbayTab_);
    addChildComponent(nakedView_);

    presetModal_.setOnPresetChanged([this]()
    {
        refreshPresetLabel();
        synthTab_.refreshTelemetryDisplays();
        modFxTab_.refreshTelemetryDisplays();
        patchbayTab_.repaint();
    });
    addChildComponent(presetModal_);

    refreshPresetLabel();
    setActiveTab(0);

    setSize(1180, 740);
    setResizable(true, true);
    setResizeLimits(960, 600, 1920, 1200);
    startTimerHz(30);
}

CircularEditor::~CircularEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void CircularEditor::setActiveTab(int tabIndex)
{
    activeTab_ = std::clamp(tabIndex, 0, 2);
    synthTab_.setVisible(!nakedViewActive_ && activeTab_ == 0);
    modFxTab_.setVisible(!nakedViewActive_ && activeTab_ == 1);
    patchbayTab_.setVisible(!nakedViewActive_ && activeTab_ == 2);

    for (int i = 0; i < 3; ++i)
        tabBtns_[static_cast<size_t>(i)].setToggleState(!nakedViewActive_ && (i == activeTab_), juce::dontSendNotification);

    if (modFxTab_.isVisible())
        modFxTab_.refreshTelemetryDisplays();
    repaint();
}

void CircularEditor::setNakedViewActive(bool naked)
{
    nakedViewActive_ = naked;
    nakedToggleBtn_.setToggleState(naked, juce::dontSendNotification);
    nakedView_.setVisible(naked);
    setActiveTab(activeTab_);
}

void CircularEditor::openPresetBrowser(bool open)
{
    if (open)
        presetModal_.refreshList();
    presetModal_.setVisible(open);
    if (open)
        presetModal_.toFront(true);
}

void CircularEditor::stepPreset(int delta)
{
    auto& pm = processor_.getPresetManager();
    if (!pm.hasFactoryDirOverride() && pm.scanPresets({}, {}, true, false).empty())
    {
        state::FactoryLibrary::installToDirectory(
            pm, processor_.getAudioEngine(), processor_.getAPVTS(), pm.getFactoryPresetsDirectory());
    }

    const auto list = pm.scanPresets({}, {}, true, true);
    if (list.empty())
        return;

    const auto curName = juce::String(processor_.getPresetManager().getCurrentMetadata().name);
    int curIdx = -1;
    for (int i = 0; i < static_cast<int>(list.size()); ++i)
    {
        if (list[static_cast<size_t>(i)].name == curName)
        {
            curIdx = i;
            break;
        }
    }
    const int n = static_cast<int>(list.size());
    const int nextIdx = (curIdx < 0) ? 0 : ((curIdx + delta + n) % n);
    processor_.getPresetManager().loadPreset(list[static_cast<size_t>(nextIdx)].file);
    refreshPresetLabel();
    synthTab_.refreshTelemetryDisplays();
    modFxTab_.refreshTelemetryDisplays();
    patchbayTab_.repaint();
}

void CircularEditor::refreshPresetLabel()
{
    const auto& meta = processor_.getPresetManager().getCurrentMetadata();
    const juce::String name = meta.name.empty() ? juce::String("Init") : juce::String(meta.name);
    const juce::String cat = meta.category.empty() ? juce::String("Init") : juce::String(meta.category);
    presetPillBtn_.setButtonText(name + "  [" + cat + "]");
}

void CircularEditor::timerCallback()
{
    const auto& t = processor_.getTelemetry();
    const uint32_t seq = t.sequenceCounter.load(std::memory_order_acquire);
    const float rawL = t.masterPeakLeft.load(std::memory_order_relaxed);
    const float rawR = t.masterPeakRight.load(std::memory_order_relaxed);
    activeVoiceCount_ = t.activeVoiceCount.load(std::memory_order_relaxed);

    meterPeakL_ = std::max(rawL, meterPeakL_ * 0.84f);
    meterPeakR_ = std::max(rawR, meterPeakR_ * 0.84f);

    if (seq != lastSeq_ || meterPeakL_ > 0.005f || meterPeakR_ > 0.005f)
    {
        lastSeq_ = seq;
        if (synthTab_.isVisible())
            synthTab_.refreshTelemetryDisplays();
        else if (modFxTab_.isVisible())
            modFxTab_.refreshTelemetryDisplays();
        else if (nakedView_.isVisible())
            nakedView_.refreshTelemetry();

        repaint(getLocalBounds().removeFromTop(60));
    }
}

void CircularEditor::paint(juce::Graphics& g)
{
    g.fillAll(colors::kChassisBg);

    const float cheekW = 18.0f;
    CircularLookAndFeel::paintWalnutSideCheek(g, {0.0f, 0.0f, cheekW, static_cast<float>(getHeight())}, false);
    CircularLookAndFeel::paintWalnutSideCheek(g, {static_cast<float>(getWidth()) - cheekW, 0.0f, cheekW, static_cast<float>(getHeight())}, true);

    // Subtle chassis corner screws
    CircularLookAndFeel::paintChassisScrew(g, cheekW + 10.0f, 10.0f, 4.2f);
    CircularLookAndFeel::paintChassisScrew(g, static_cast<float>(getWidth()) - cheekW - 10.0f, 10.0f, 4.2f);
    CircularLookAndFeel::paintChassisScrew(g, cheekW + 10.0f, static_cast<float>(getHeight()) - 10.0f, 4.2f);
    CircularLookAndFeel::paintChassisScrew(g, static_cast<float>(getWidth()) - cheekW - 10.0f, static_cast<float>(getHeight()) - 10.0f, 4.2f);

    // Header Bar Steel Plate
    const auto hdrBounds = getLocalBounds().reduced(20, 4).removeFromTop(52).toFloat();
    g.setColour(colors::kModuleBayBg);
    g.fillRoundedRectangle(hdrBounds, 5.0f);
    g.setColour(colors::kBevelBorder);
    g.drawRoundedRectangle(hdrBounds, 5.0f, 1.1f);

    // Aged Brass Plaque
    const auto plaque = juce::Rectangle<float>(hdrBounds.getX() + 10.0f, hdrBounds.getY() + 8.0f, 162.0f, 36.0f);
    juce::ColourGradient brassGrad(colors::kAmberGlow, plaque.getX(), plaque.getY(),
                                   colors::kAgedBrass.darker(0.25f), plaque.getX(), plaque.getBottom(), false);
    g.setGradientFill(brassGrad);
    g.fillRoundedRectangle(plaque, 3.0f);
    g.setColour(colors::kOledBg);
    g.setFont(juce::FontOptions(14.5f, juce::Font::bold));
    g.drawText("CIRCULAR", plaque.reduced(4.0f, 2.0f).removeFromTop(20.0f).toNearestInt(), juce::Justification::centred);
    g.setFont(juce::FontOptions(8.5f, juce::Font::bold));
    g.drawText("POLY ANALOG / REV 1.0", plaque.reduced(4.0f, 2.0f).removeFromBottom(12.0f).toNearestInt(), juce::Justification::centred);

    // Live Voice LED Pill + Stereo Output Peak Meters on Header Right
    const int maxV = static_cast<int>(processor_.getAPVTS().getRawParameterValue(param_ids::kVoiceCount)->load());
    const auto voiceRect = juce::Rectangle<float>(hdrBounds.getRight() - 196.0f, hdrBounds.getY() + 10.0f, 68.0f, 32.0f);
    g.setColour(colors::kOledBg);
    g.fillRoundedRectangle(voiceRect, 3.0f);
    g.setColour(colors::kBevelBorder);
    g.drawRoundedRectangle(voiceRect, 3.0f, 1.0f);
    g.setColour(activeVoiceCount_ > 0 ? colors::kAmberGlow : colors::kWarmStone);
    g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    g.drawText("V: " + juce::String(activeVoiceCount_) + "/" + juce::String(maxV), voiceRect.toNearestInt(), juce::Justification::centred);

    // Stereo LED bar meters
    auto drawMeter = [&](juce::Rectangle<float> r, float lvl)
    {
        g.setColour(colors::kOledBg);
        g.fillRect(r);
        const float norm = std::clamp(lvl, 0.0f, 1.0f);
        const float fillH = r.getHeight() * norm;
        g.setColour(norm > 0.92f ? colors::kOxbloodAccent : colors::kAmberGlow);
        g.fillRect(r.getX(), r.getBottom() - fillH, r.getWidth(), fillH);
    };
    drawMeter({hdrBounds.getRight() - 26.0f, hdrBounds.getY() + 8.0f, 7.0f, 36.0f}, meterPeakL_);
    drawMeter({hdrBounds.getRight() - 16.0f, hdrBounds.getY() + 8.0f, 7.0f, 36.0f}, meterPeakR_);
}

void CircularEditor::resized()
{
    auto b = getLocalBounds().reduced(20, 4);
    auto hdr = b.removeFromTop(52);
    hdr.removeFromLeft(180); // brass plaque space

    // Right side: meters (32) + OUT knob (68) + Voice readout (72)
    hdr.removeFromRight(32);
    masterGainKnob_->setBounds(hdr.removeFromRight(62).reduced(0, 2));
    hdr.removeFromRight(108); // voice LED pill + gap

    // Preset bar on left of remaining header
    auto presetBar = hdr.removeFromLeft(std::min(265, hdr.getWidth() / 2)).reduced(2, 11);
    prevPresetBtn_.setBounds(presetBar.removeFromLeft(24));
    presetBar.removeFromLeft(2);
    initQuickBtn_.setBounds(presetBar.removeFromRight(42));
    presetBar.removeFromRight(2);
    saveQuickBtn_.setBounds(presetBar.removeFromRight(44));
    presetBar.removeFromRight(2);
    nextPresetBtn_.setBounds(presetBar.removeFromRight(24));
    presetBar.removeFromRight(2);
    presetPillBtn_.setBounds(presetBar);

    hdr.removeFromLeft(10);
    auto tabBar = hdr.reduced(2, 10);
    nakedToggleBtn_.setBounds(tabBar.removeFromRight(92));
    tabBar.removeFromRight(10);
    const int tabW = std::min(92, (tabBar.getWidth() - 8) / 3);
    for (int i = 0; i < 3; ++i)
    {
        tabBtns_[static_cast<size_t>(i)].setBounds(tabBar.removeFromLeft(tabW));
        tabBar.removeFromLeft(4);
    }

    b.removeFromTop(4);
    synthTab_.setBounds(b);
    modFxTab_.setBounds(b);
    patchbayTab_.setBounds(b);
    nakedView_.setBounds(b);
    presetModal_.setBounds(getLocalBounds());
}

} // namespace circular::ui
