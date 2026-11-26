#include "MainSynthTab.h"
#include "../Core/ParameterInterface.h"

namespace circular::ui
{

SingleEnvStrip::SingleEnvStrip(CircularProcessor& processor,
                               const juce::String& envKey,
                               const juce::String& title,
                               int telemetryIdx,
                               juce::Colour accent)
    : title_(title)
    , accent_(accent)
    , curveView_(processor, envKey, telemetryIdx)
{
    auto& apvts = processor.getAPVTS();
    atk_ = std::make_unique<HardwareKnob>(apvts, param_ids::envParam(envKey.toRawUTF8(), "attack_ms"), "ATK", accent_);
    dec_ = std::make_unique<HardwareKnob>(apvts, param_ids::envParam(envKey.toRawUTF8(), "decay_ms"), "DEC", accent_);
    sus_ = std::make_unique<HardwareKnob>(apvts, param_ids::envParam(envKey.toRawUTF8(), "sustain"), "SUS", accent_);
    rel_ = std::make_unique<HardwareKnob>(apvts, param_ids::envParam(envKey.toRawUTF8(), "release_ms"), "REL", accent_);
    crv_ = std::make_unique<HardwareKnob>(apvts, param_ids::envParam(envKey.toRawUTF8(), "curve"), "CRV", accent_);

    addAndMakeVisible(curveView_);
    addAndMakeVisible(*atk_);
    addAndMakeVisible(*dec_);
    addAndMakeVisible(*sus_);
    addAndMakeVisible(*rel_);
    addAndMakeVisible(*crv_);
}

void SingleEnvStrip::paint(juce::Graphics& g)
{
    CircularLookAndFeel::paintModulePanel(g, getLocalBounds().toFloat(), title_, accent_);
}

void SingleEnvStrip::resized()
{
    auto b = getLocalBounds().reduced(6);
    b.removeFromTop(18);
    auto scopeArea = b.removeFromLeft(std::max(90, b.getWidth() / 3));
    curveView_.setBounds(scopeArea.reduced(2));

    const int kw = b.getWidth() / 5;
    atk_->setBounds(b.removeFromLeft(kw).reduced(2));
    dec_->setBounds(b.removeFromLeft(kw).reduced(2));
    sus_->setBounds(b.removeFromLeft(kw).reduced(2));
    rel_->setBounds(b.removeFromLeft(kw).reduced(2));
    crv_->setBounds(b.reduced(2));
}

// =============================================================================
FilterSlotPanel::FilterSlotPanel(CircularProcessor& processor, int oscIdx0Based, int slotIdx0Based)
    : oscIdx_(oscIdx0Based)
    , slotIdx_(slotIdx0Based)
    , title_("FILTER " + juce::String(oscIdx_ + 1) + (slotIdx_ == 0 ? "A" : "B"))
    , responseView_(processor, oscIdx0Based, slotIdx0Based)
{
    auto& apvts = processor.getAPVTS();
    const char slotChar = (slotIdx_ == 0) ? 'a' : 'b';
    const int idx1 = oscIdx_ + 1;

    bypassBtn_.setName("BYPASS");
    bypassBtn_.setButtonText("BYP");
    addAndMakeVisible(bypassBtn_);
    bypassAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, param_ids::filterParam(idx1, slotChar, "bypass"), bypassBtn_);

    topoBox_.addItemList({
        "LP 12 SVF", "LP 24 Ladder", "HP 12 SVF", "HP 24 SVF",
        "BP 12 SVF", "Notch", "Peak", "Allpass", "Comb", "Formant Vowel"
    }, 1);
    addAndMakeVisible(topoBox_);
    topoAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        apvts, param_ids::filterParam(idx1, slotChar, "topology"), topoBox_);

    addAndMakeVisible(responseView_);

    const auto col = colors::kOxbloodAccent;
    cutoff_ = std::make_unique<HardwareKnob>(apvts, param_ids::filterParam(idx1, slotChar, "cutoff_hz"), "CUT", col);
    res_ = std::make_unique<HardwareKnob>(apvts, param_ids::filterParam(idx1, slotChar, "resonance"), "RES", col);
    drive_ = std::make_unique<HardwareKnob>(apvts, param_ids::filterParam(idx1, slotChar, "drive"), "DRV", col);
    keyTrack_ = std::make_unique<HardwareKnob>(apvts, param_ids::filterParam(idx1, slotChar, "key_track"), "KEY", col);
    envAmt_ = std::make_unique<HardwareKnob>(apvts, param_ids::filterParam(idx1, slotChar, "env_amt"), "ENV", col);
    mix_ = std::make_unique<HardwareKnob>(apvts, param_ids::filterParam(idx1, slotChar, "mix"), "MIX", col);

    addAndMakeVisible(*cutoff_);
    addAndMakeVisible(*res_);
    addAndMakeVisible(*drive_);
    addAndMakeVisible(*keyTrack_);
    addAndMakeVisible(*envAmt_);
    addAndMakeVisible(*mix_);
}

void FilterSlotPanel::paint(juce::Graphics& g)
{
    CircularLookAndFeel::paintModulePanel(g, getLocalBounds().toFloat(), title_, colors::kOxbloodAccent);
}

void FilterSlotPanel::resized()
{
    auto b = getLocalBounds().reduced(5);
    auto hdr = b.removeFromTop(18);
    bypassBtn_.setBounds(hdr.removeFromRight(46));

    auto topControls = b.removeFromTop(40);
    topoBox_.setBounds(topControls.removeFromLeft(112).reduced(2, 8));
    responseView_.setBounds(topControls.reduced(2));

    auto row1 = b.removeFromTop(b.getHeight() / 2);
    const int kw1 = row1.getWidth() / 3;
    cutoff_->setBounds(row1.removeFromLeft(kw1).reduced(1));
    res_->setBounds(row1.removeFromLeft(kw1).reduced(1));
    drive_->setBounds(row1.reduced(1));

    const int kw2 = b.getWidth() / 3;
    keyTrack_->setBounds(b.removeFromLeft(kw2).reduced(1));
    envAmt_->setBounds(b.removeFromLeft(kw2).reduced(1));
    mix_->setBounds(b.reduced(1));
}

// =============================================================================
OscChannelStrip::OscChannelStrip(CircularProcessor& processor, int oscIdx0Based)
    : oscIdx_(oscIdx0Based)
    , title_("OSCILLATOR " + juce::String(oscIdx_ + 1))
    , scopeView_(processor, oscIdx0Based)
{
    auto& apvts = processor.getAPVTS();
    const int idx1 = oscIdx_ + 1;

    bypassBtn_.setName("BYPASS");
    bypassBtn_.setButtonText("BYP");
    addAndMakeVisible(bypassBtn_);
    bypassAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, param_ids::oscParam(idx1, "bypass"), bypassBtn_);

    waveBox_.addItemList({"Sine", "Saw", "Triangle", "Square PWM", "Wavetable"}, 1);
    addAndMakeVisible(waveBox_);
    waveAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        apvts, param_ids::oscParam(idx1, "waveform"), waveBox_);

    addAndMakeVisible(scopeView_);

    octave_ = std::make_unique<HardwareKnob>(apvts, param_ids::oscParam(idx1, "octave"), "OCT");
    semi_ = std::make_unique<HardwareKnob>(apvts, param_ids::oscParam(idx1, "semi"), "SEMI");
    fine_ = std::make_unique<HardwareKnob>(apvts, param_ids::oscParam(idx1, "fine_ct"), "FINE");
    level_ = std::make_unique<HardwareKnob>(apvts, param_ids::oscParam(idx1, "level_db"), "LVL");
    pan_ = std::make_unique<HardwareKnob>(apvts, param_ids::oscParam(idx1, "pan"), "PAN");
    phase_ = std::make_unique<HardwareKnob>(apvts, param_ids::oscParam(idx1, "phase"), "PHS");
    shape_ = std::make_unique<HardwareKnob>(apvts, param_ids::oscParam(idx1, "shape_pos"), "PWM/WT");
    drift_ = std::make_unique<HardwareKnob>(apvts, param_ids::oscParam(idx1, "drift"), "DRIFT");

    for (auto* k : {octave_.get(), semi_.get(), fine_.get(), level_.get(), pan_.get(), phase_.get(), shape_.get(), drift_.get()})
        addAndMakeVisible(*k);

    filterA_ = std::make_unique<FilterSlotPanel>(processor, oscIdx0Based, 0);
    filterB_ = std::make_unique<FilterSlotPanel>(processor, oscIdx0Based, 1);
    addAndMakeVisible(*filterA_);
    addAndMakeVisible(*filterB_);
}

void OscChannelStrip::paint(juce::Graphics& g)
{
    CircularLookAndFeel::paintModulePanel(g, getLocalBounds().toFloat(), title_, colors::kAmberGlow);
}

void OscChannelStrip::resized()
{
    auto b = getLocalBounds().reduced(5);
    auto hdr = b.removeFromTop(18);
    bypassBtn_.setBounds(hdr.removeFromRight(46));

    // Left ~44%: Oscillator controls + Scope
    auto oscArea = b.removeFromLeft(static_cast<int>(b.getWidth() * 0.43f));
    auto topOsc = oscArea.removeFromTop(38);
    waveBox_.setBounds(topOsc.removeFromLeft(110).reduced(2, 6));
    scopeView_.setBounds(topOsc.reduced(2));

    auto r1 = oscArea.removeFromTop(oscArea.getHeight() / 2);
    const int kw1 = r1.getWidth() / 4;
    octave_->setBounds(r1.removeFromLeft(kw1).reduced(1));
    semi_->setBounds(r1.removeFromLeft(kw1).reduced(1));
    fine_->setBounds(r1.removeFromLeft(kw1).reduced(1));
    level_->setBounds(r1.reduced(1));

    const int kw2 = oscArea.getWidth() / 4;
    pan_->setBounds(oscArea.removeFromLeft(kw2).reduced(1));
    phase_->setBounds(oscArea.removeFromLeft(kw2).reduced(1));
    shape_->setBounds(oscArea.removeFromLeft(kw2).reduced(1));
    drift_->setBounds(oscArea.reduced(1));

    // Right ~57%: Dual sequential Filter A -> Filter B
    b.removeFromLeft(6);
    const int fltW = (b.getWidth() - 6) / 2;
    filterA_->setBounds(b.removeFromLeft(fltW));
    b.removeFromLeft(6);
    filterB_->setBounds(b);
}

void OscChannelStrip::refreshDisplays()
{
    scopeView_.repaint();
    filterA_->refreshDisplay();
    filterB_->refreshDisplay();
}

// =============================================================================
MainSynthTab::MainSynthTab(CircularProcessor& processor)
    : processor_(processor)
{
    auto& apvts = processor_.getAPVTS();

    voiceCount_ = std::make_unique<HardwareKnob>(apvts, param_ids::kVoiceCount, "VOICES");
    addAndMakeVisible(*voiceCount_);

    playModeBox_.addItemList({"Poly", "Mono", "Legato"}, 1);
    addAndMakeVisible(playModeBox_);
    playModeAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        apvts, param_ids::kPlayMode, playModeBox_);

    notePrioBox_.addItemList({"Last Note", "Low Note", "High Note"}, 1);
    addAndMakeVisible(notePrioBox_);
    notePrioAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        apvts, param_ids::kNotePriority, notePrioBox_);

    glide_ = std::make_unique<HardwareKnob>(apvts, param_ids::kGlideMs, "GLIDE");
    addAndMakeVisible(*glide_);

    ampEnvModeBox_.addItemList({"Mode A: 3x Per-Osc Amp ADSR", "Mode B: 1x Master Amp ADSR"}, 1);
    addAndMakeVisible(ampEnvModeBox_);

    for (int o = 0; o < kNumOscillators; ++o)
    {
        oscChannels_[static_cast<size_t>(o)] = std::make_unique<OscChannelStrip>(processor_, o);
        addAndMakeVisible(*oscChannels_[static_cast<size_t>(o)]);

        const juce::String key = "osc" + juce::String(o + 1);
        perOscEnvStrips_[static_cast<size_t>(o)] = std::make_unique<SingleEnvStrip>(
            processor_, key, "AMP ENV " + juce::String(o + 1) + " (PER-OSC)", o, colors::kAmberGlow);
        addChildComponent(*perOscEnvStrips_[static_cast<size_t>(o)]);

        auto& btn = perOscSelectBtns_[static_cast<size_t>(o)];
        btn.setButtonText("OSC " + juce::String(o + 1));
        btn.setClickingTogglesState(false);
        btn.onClick = [this, o]()
        {
            selectedPerOscEnv_ = o;
            syncEnvModeVisibility();
        };
        addAndMakeVisible(btn);
    }

    masterEnvStrip_ = std::make_unique<SingleEnvStrip>(
        processor_, "master", "MASTER AMP ENV (SHARED)", kNumOscillators, colors::kAgedBrass);
    addChildComponent(*masterEnvStrip_);

    for (int m = 0; m < kNumModEnvs; ++m)
    {
        const juce::String key = "mod" + juce::String(m + 1);
        const juce::String title = (m == 0) ? "MOD ENV 1 (FLT DEFAULT)" : "MOD ENV 2 (FREE)";
        modEnvStrips_[static_cast<size_t>(m)] = std::make_unique<SingleEnvStrip>(
            processor_, key, title, kNumOscillators + 1 + m, colors::kModBlue);
        addChildComponent(*modEnvStrips_[static_cast<size_t>(m)]);

        auto& btn = modEnvSelectBtns_[static_cast<size_t>(m)];
        btn.setButtonText("MOD " + juce::String(m + 1));
        btn.onClick = [this, m]()
        {
            selectedModEnv_ = m;
            syncEnvModeVisibility();
        };
        addAndMakeVisible(btn);
    }

    ampEnvModeBox_.onChange = [this]() { syncEnvModeVisibility(); };
    ampModeAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        apvts, param_ids::kAmpEnvMode, ampEnvModeBox_);

    syncEnvModeVisibility();
}

void MainSynthTab::syncEnvModeVisibility()
{
    if (masterEnvStrip_ == nullptr)
        return;

    bool isMasterMode = false;
    if (const auto* raw = processor_.getAPVTS().getRawParameterValue(param_ids::kAmpEnvMode))
        isMasterMode = raw->load(std::memory_order_relaxed) >= 0.5f;

    masterEnvStrip_->setVisible(isMasterMode);
    for (int o = 0; o < kNumOscillators; ++o)
    {
        const bool showThis = !isMasterMode && (o == selectedPerOscEnv_);
        perOscEnvStrips_[static_cast<size_t>(o)]->setVisible(showThis);
        perOscSelectBtns_[static_cast<size_t>(o)].setVisible(!isMasterMode);
        perOscSelectBtns_[static_cast<size_t>(o)].setToggleState(o == selectedPerOscEnv_, juce::dontSendNotification);
    }

    for (int m = 0; m < kNumModEnvs; ++m)
    {
        modEnvStrips_[static_cast<size_t>(m)]->setVisible(m == selectedModEnv_);
        modEnvSelectBtns_[static_cast<size_t>(m)].setToggleState(m == selectedModEnv_, juce::dontSendNotification);
    }
    repaint();
}

void MainSynthTab::paint(juce::Graphics& g)
{
    const auto topBar = getLocalBounds().reduced(4, 2).removeFromTop(52).toFloat();
    g.setColour(colors::kModuleBayBg);
    g.fillRoundedRectangle(topBar, 5.0f);
    g.setColour(colors::kBevelBorder);
    g.drawRoundedRectangle(topBar, 5.0f, 1.0f);
}

void MainSynthTab::resized()
{
    auto b = getLocalBounds().reduced(4, 2);

    auto topBar = b.removeFromTop(52).reduced(6, 4);
    voiceCount_->setBounds(topBar.removeFromLeft(66));
    topBar.removeFromLeft(6);
    playModeBox_.setBounds(topBar.removeFromLeft(96).reduced(0, 10));
    topBar.removeFromLeft(6);
    notePrioBox_.setBounds(topBar.removeFromLeft(108).reduced(0, 10));
    topBar.removeFromLeft(6);
    glide_->setBounds(topBar.removeFromLeft(66));
    topBar.removeFromLeft(14);
    ampEnvModeBox_.setBounds(topBar.removeFromRight(235).reduced(0, 10));

    b.removeFromTop(4);

    // Bottom Envelope Bay
    auto envBay = b.removeFromBottom(128);
    auto ampArea = envBay.removeFromLeft(static_cast<int>(envBay.getWidth() * 0.54f));
    auto modArea = envBay.withTrimmedLeft(6);

    auto ampSelCol = ampArea.removeFromLeft(56);
    for (int o = 0; o < kNumOscillators; ++o)
        perOscSelectBtns_[static_cast<size_t>(o)].setBounds(ampSelCol.removeFromTop(30).reduced(2));
    masterEnvStrip_->setBounds(ampArea);
    for (int o = 0; o < kNumOscillators; ++o)
        perOscEnvStrips_[static_cast<size_t>(o)]->setBounds(ampArea);

    auto modSelCol = modArea.removeFromLeft(56);
    for (int m = 0; m < kNumModEnvs; ++m)
        modEnvSelectBtns_[static_cast<size_t>(m)].setBounds(modSelCol.removeFromTop(30).reduced(2));
    for (int m = 0; m < kNumModEnvs; ++m)
        modEnvStrips_[static_cast<size_t>(m)]->setBounds(modArea);

    b.removeFromBottom(4);

    // Middle: 3 Osc + Dual Filter channels stacked cleanly
    const int chH = (b.getHeight() - 8) / kNumOscillators;
    for (int o = 0; o < kNumOscillators; ++o)
    {
        oscChannels_[static_cast<size_t>(o)]->setBounds(b.removeFromTop(chH));
        b.removeFromTop(4);
    }
}

void MainSynthTab::refreshTelemetryDisplays()
{
    syncEnvModeVisibility();
    for (auto& ch : oscChannels_)
        ch->refreshDisplays();
    for (auto& s : perOscEnvStrips_)
        if (s->isVisible()) s->refreshDisplay();
    if (masterEnvStrip_->isVisible())
        masterEnvStrip_->refreshDisplay();
    for (auto& s : modEnvStrips_)
        if (s->isVisible()) s->refreshDisplay();
}

} // namespace circular::ui
