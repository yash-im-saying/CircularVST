#include "ModFxTab.h"
#include "../Core/ParameterInterface.h"

namespace circular::ui
{

namespace
{

const juce::StringArray& getModSourceNames()
{
    static const juce::StringArray names{
        "None", "LFO 1", "LFO 2", "LFO 3", "LFO 4",
        "Mod Env 1", "Mod Env 2", "Amp Env 1", "Amp Env 2", "Amp Env 3",
        "Master Env", "Velocity", "Key Track", "Mod Wheel", "Aftertouch", "Pitch Bend"
    };
    return names;
}

const juce::StringArray& getModDestNames()
{
    static const juce::StringArray names{
        "None",
        "Osc1 Pitch", "Osc1 Shape", "Osc1 Level", "Osc1 Pan",
        "Osc2 Pitch", "Osc2 Shape", "Osc2 Level", "Osc2 Pan",
        "Osc3 Pitch", "Osc3 Shape", "Osc3 Level", "Osc3 Pan",
        "All Osc Pitch",
        "Flt1A Cutoff", "Flt1A Res", "Flt1A Drive",
        "Flt1B Cutoff", "Flt1B Res", "Flt1B Drive",
        "Flt2A Cutoff", "Flt2A Res", "Flt2A Drive",
        "Flt2B Cutoff", "Flt2B Res", "Flt2B Drive",
        "Flt3A Cutoff", "Flt3A Res", "Flt3A Drive",
        "Flt3B Cutoff", "Flt3B Res", "Flt3B Drive",
        "All Flt Cutoff",
        "LFO1 Rate", "LFO2 Rate", "LFO3 Rate", "LFO4 Rate",
        "FX BitDepth", "FX SampleRate", "FX VHS Wow", "FX Delay Mix",
        "FX Reverb Mix", "FX Chorus Depth", "FX Dist Drive", "Master Gain"
    };
    return names;
}

juce::String fxShortName(FxType t)
{
    switch (t)
    {
        case FxType::EQ: return "EQ";
        case FxType::Crunch: return "CRUNCH";
        case FxType::Delay: return "DELAY";
        case FxType::Reverb: return "REVERB";
        case FxType::Distortion: return "DIST";
        case FxType::VHS: return "VHS";
        case FxType::Chorus: return "CHORUS";
        case FxType::BitCrusher: return "BIT/SR";
    }
    return "FX";
}

} // namespace

// =============================================================================
LfoModulePanel::LfoModulePanel(CircularProcessor& processor, int lfoIdx0Based)
    : title_("LFO " + juce::String(lfoIdx0Based + 1))
    , scopeView_(processor, lfoIdx0Based)
{
    auto& apvts = processor.getAPVTS();
    const int idx1 = lfoIdx0Based + 1;

    shapeBox_.addItemList({"Sine", "Tri", "Saw", "RevSaw", "Square", "S&H", "SmoothRnd"}, 1);
    addAndMakeVisible(shapeBox_);
    shapeAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        apvts, param_ids::lfoParam(idx1, "shape"), shapeBox_);

    syncDivBox_.addItemList({"1/32", "1/16", "1/16T", "1/8", "1/8T", "1/8D", "1/4", "1/4T", "1/4D", "1/2", "1/1", "2/1", "4/1"}, 1);
    addAndMakeVisible(syncDivBox_);
    syncDivAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        apvts, param_ids::lfoParam(idx1, "sync_div"), syncDivBox_);

    syncBtn_.setButtonText("SYNC");
    bipolarBtn_.setButtonText("BI");
    retrigBtn_.setButtonText("RTR");
    polyBtn_.setButtonText("POLY");
    for (auto* b : {&syncBtn_, &bipolarBtn_, &retrigBtn_, &polyBtn_})
        addAndMakeVisible(*b);

    syncAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::lfoParam(idx1, "sync_on"), syncBtn_);
    bipolarAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::lfoParam(idx1, "bipolar"), bipolarBtn_);
    retrigAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::lfoParam(idx1, "retrigger"), retrigBtn_);
    polyAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::lfoParam(idx1, "poly_mode"), polyBtn_);

    addAndMakeVisible(scopeView_);

    rate_ = std::make_unique<HardwareKnob>(apvts, param_ids::lfoParam(idx1, "rate_hz"), "RATE", colors::kModBlue);
    phase_ = std::make_unique<HardwareKnob>(apvts, param_ids::lfoParam(idx1, "phase"), "PHS", colors::kModBlue);
    fade_ = std::make_unique<HardwareKnob>(apvts, param_ids::lfoParam(idx1, "fade_ms"), "FADE", colors::kModBlue);
    addAndMakeVisible(*rate_);
    addAndMakeVisible(*phase_);
    addAndMakeVisible(*fade_);
}

void LfoModulePanel::paint(juce::Graphics& g)
{
    CircularLookAndFeel::paintModulePanel(g, getLocalBounds().toFloat(), title_, colors::kModBlue);
}

void LfoModulePanel::resized()
{
    auto b = getLocalBounds().reduced(5);
    b.removeFromTop(19);

    auto top = b.removeFromTop(30);
    shapeBox_.setBounds(top.removeFromLeft(88).reduced(1, 3));
    syncDivBox_.setBounds(top.removeFromLeft(64).reduced(1, 3));
    scopeView_.setBounds(top.reduced(2));

    auto mid = b.removeFromTop(20);
    const int bw = mid.getWidth() / 4;
    syncBtn_.setBounds(mid.removeFromLeft(bw));
    bipolarBtn_.setBounds(mid.removeFromLeft(bw));
    retrigBtn_.setBounds(mid.removeFromLeft(bw));
    polyBtn_.setBounds(mid);

    const int kw = b.getWidth() / 3;
    rate_->setBounds(b.removeFromLeft(kw).reduced(1));
    phase_->setBounds(b.removeFromLeft(kw).reduced(1));
    fade_->setBounds(b.reduced(1));
}

// =============================================================================
struct ModMatrixPanel::RowWidgets
{
    uint32_t routeId{0};
    juce::ToggleButton enabledBtn;
    juce::ComboBox srcBox;
    juce::ComboBox dstBox;
    juce::Slider depthSlider;
    juce::ToggleButton bipolarBtn;
    juce::TextButton removeBtn;
};

ModMatrixPanel::~ModMatrixPanel() = default;

ModMatrixPanel::ModMatrixPanel(CircularProcessor& processor)
    : processor_(processor)
{
    addBtn_.setButtonText("+ ROUTE");
    addBtn_.onClick = [this]()
    {
        processor_.getAudioEngine().getRoutingGraph().addOrUpdateModRoute({
            0u,
            ModSource::Lfo1,
            ModDest::Flt1ACutoff,
            0.35f,
            true,
            true
        });
        rebuildRowsFromGraph();
    };
    addAndMakeVisible(addBtn_);

    clearBtn_.setButtonText("RESET MOD");
    clearBtn_.onClick = [this]()
    {
        auto& g = processor_.getAudioEngine().getRoutingGraph();
        for (const auto& r : g.getModRoutes())
            g.removeModRoute(r.id);
        rebuildRowsFromGraph();
    };
    addAndMakeVisible(clearBtn_);

    viewport_.setViewedComponent(&rowsContainer_, false);
    viewport_.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport_);

    rebuildRowsFromGraph();
}

void ModMatrixPanel::paint(juce::Graphics& g)
{
    CircularLookAndFeel::paintModulePanel(g, getLocalBounds().toFloat(), "MODULATION MATRIX (UNIFIED W/ PATCHBAY)", colors::kModBlue);
}

void ModMatrixPanel::resized()
{
    auto b = getLocalBounds().reduced(6);
    auto hdr = b.removeFromTop(20);
    clearBtn_.setBounds(hdr.removeFromRight(84));
    hdr.removeFromRight(4);
    addBtn_.setBounds(hdr.removeFromRight(76));

    b.removeFromTop(4);
    viewport_.setBounds(b);
    const int rowH = 26;
    rowsContainer_.setSize(std::max(100, b.getWidth() - 12), std::max(b.getHeight(), static_cast<int>(rows_.size()) * rowH));
    for (size_t i = 0; i < rows_.size(); ++i)
    {
        auto rowB = juce::Rectangle<int>(0, static_cast<int>(i) * rowH, rowsContainer_.getWidth(), rowH).reduced(1, 2);
        auto& rw = *rows_[i];
        rw.enabledBtn.setBounds(rowB.removeFromLeft(24));
        rw.srcBox.setBounds(rowB.removeFromLeft(96).reduced(1, 0));
        rw.dstBox.setBounds(rowB.removeFromLeft(116).reduced(1, 0));
        rw.removeBtn.setBounds(rowB.removeFromRight(24));
        rw.bipolarBtn.setBounds(rowB.removeFromRight(36));
        rw.depthSlider.setBounds(rowB.reduced(2, 0));
    }
}

void ModMatrixPanel::rebuildRowsFromGraph()
{
    auto& graph = processor_.getAudioEngine().getRoutingGraph();
    lastSeenVersion_ = graph.getActiveVersion();
    const auto routes = graph.getModRoutes();

    rowsContainer_.removeAllChildren();
    rows_.clear();

    for (const auto& r : routes)
    {
        auto rw = std::make_unique<RowWidgets>();
        rw->routeId = r.id;

        rw->enabledBtn.setToggleState(r.enabled, juce::dontSendNotification);
        rw->srcBox.addItemList(getModSourceNames(), 1);
        rw->srcBox.setSelectedId(static_cast<int>(r.source) + 1, juce::dontSendNotification);
        rw->dstBox.addItemList(getModDestNames(), 1);
        rw->dstBox.setSelectedId(static_cast<int>(r.dest) + 1, juce::dontSendNotification);

        rw->depthSlider.setSliderStyle(juce::Slider::LinearHorizontal);
        rw->depthSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 40, 18);
        rw->depthSlider.setRange(-1.0, 1.0, 0.01);
        rw->depthSlider.setValue(r.depth, juce::dontSendNotification);

        rw->bipolarBtn.setButtonText("BI");
        rw->bipolarBtn.setToggleState(r.bipolar, juce::dontSendNotification);

        rw->removeBtn.setButtonText("X");

        RowWidgets* ptr = rw.get();
        auto commit = [this, ptr]()
        {
            dsp::ModRoute updated;
            updated.id = ptr->routeId;
            updated.source = static_cast<ModSource>(std::max(0, ptr->srcBox.getSelectedId() - 1));
            updated.dest = static_cast<ModDest>(std::max(0, ptr->dstBox.getSelectedId() - 1));
            updated.depth = static_cast<float>(ptr->depthSlider.getValue());
            updated.bipolar = ptr->bipolarBtn.getToggleState();
            updated.enabled = ptr->enabledBtn.getToggleState();
            processor_.getAudioEngine().getRoutingGraph().addOrUpdateModRoute(updated);
            lastSeenVersion_ = processor_.getAudioEngine().getRoutingGraph().getActiveVersion();
        };

        rw->enabledBtn.onClick = commit;
        rw->srcBox.onChange = commit;
        rw->dstBox.onChange = commit;
        rw->depthSlider.onValueChange = commit;
        rw->bipolarBtn.onClick = commit;
        rw->removeBtn.onClick = [this, id = r.id]()
        {
            processor_.getAudioEngine().getRoutingGraph().removeModRoute(id);
            rebuildRowsFromGraph();
        };

        rowsContainer_.addAndMakeVisible(rw->enabledBtn);
        rowsContainer_.addAndMakeVisible(rw->srcBox);
        rowsContainer_.addAndMakeVisible(rw->dstBox);
        rowsContainer_.addAndMakeVisible(rw->depthSlider);
        rowsContainer_.addAndMakeVisible(rw->bipolarBtn);
        rowsContainer_.addAndMakeVisible(rw->removeBtn);
        rows_.push_back(std::move(rw));
    }

    resized();
}

// =============================================================================
ModFxTab::FxModuleCard::FxModuleCard(const juce::String& title, juce::Colour accent)
    : title_(title)
    , accent_(accent)
{
    bypassBtn_.setName("BYPASS");
    bypassBtn_.setButtonText("BYP");
    addAndMakeVisible(bypassBtn_);
}

void ModFxTab::FxModuleCard::paint(juce::Graphics& g)
{
    CircularLookAndFeel::paintModulePanel(g, getLocalBounds().toFloat(), title_, accent_);
}

void ModFxTab::FxModuleCard::resized()
{
    auto b = getLocalBounds().reduced(5);
    auto hdr = b.removeFromTop(18);
    bypassBtn_.setBounds(hdr.removeFromRight(46));

    if (eqView_ != nullptr)
        eqView_->setBounds(b.removeFromTop(26).reduced(2, 1));

    if (!combos_.empty() || !toggles_.empty())
    {
        auto topCtrl = b.removeFromTop(22);
        for (auto& cb : combos_)
            cb->setBounds(topCtrl.removeFromLeft(90).reduced(1));
        for (auto& tg : toggles_)
            tg->setBounds(topCtrl.removeFromLeft(56));
    }

    const int n = static_cast<int>(knobs_.size());
    if (n <= 0)
        return;

    const int cols = (n <= 4) ? n : ((n + 1) / 2);
    if (n <= 4)
    {
        const int w = b.getWidth() / cols;
        for (int i = 0; i < n; ++i)
            knobs_[static_cast<size_t>(i)]->setBounds(b.removeFromLeft(w).reduced(1));
    }
    else
    {
        auto r1 = b.removeFromTop(b.getHeight() / 2);
        const int w1 = r1.getWidth() / cols;
        for (int i = 0; i < cols; ++i)
            knobs_[static_cast<size_t>(i)]->setBounds(r1.removeFromLeft(w1).reduced(1));

        const int rem = n - cols;
        const int w2 = b.getWidth() / std::max(1, rem);
        for (int i = cols; i < n; ++i)
            knobs_[static_cast<size_t>(i)]->setBounds(b.removeFromLeft(w2).reduced(1));
    }
}

ModFxTab::ModFxTab(CircularProcessor& processor)
    : processor_(processor)
{
    auto& apvts = processor_.getAPVTS();

    for (int l = 0; l < kNumMasterLfos; ++l)
    {
        lfoPanels_[static_cast<size_t>(l)] = std::make_unique<LfoModulePanel>(processor_, l);
        addAndMakeVisible(*lfoPanels_[static_cast<size_t>(l)]);
    }

    matrixPanel_ = std::make_unique<ModMatrixPanel>(processor_);
    addAndMakeVisible(*matrixPanel_);

    for (int i = 0; i < kNumFxModules; ++i)
    {
        auto& btn = orderSlotBtns_[static_cast<size_t>(i)];
        btn.onClick = [this, i]()
        {
            focusedOrderSlot_ = i;
            rebuildOrderBar();
        };
        addAndMakeVisible(btn);
    }

    moveLeftBtn_.setButtonText("< MOVE");
    moveLeftBtn_.onClick = [this]() { moveOrderSlot(focusedOrderSlot_, -1); };
    moveRightBtn_.setButtonText("MOVE >");
    moveRightBtn_.onClick = [this]() { moveOrderSlot(focusedOrderSlot_, 1); };
    resetOrderBtn_.setButtonText("DEF ORDER");
    resetOrderBtn_.onClick = [this]()
    {
        processor_.getAudioEngine().getEffectsChain().resetOrderToDefault();
        rebuildOrderBar();
    };
    addAndMakeVisible(moveLeftBtn_);
    addAndMakeVisible(moveRightBtn_);
    addAndMakeVisible(resetOrderBtn_);

    auto addKnobTo = [&](FxModuleCard& card, const char* fxKey, const char* suf, const char* lbl, juce::Colour col)
    {
        auto k = std::make_unique<HardwareKnob>(apvts, param_ids::fxParam(fxKey, suf), lbl, col);
        card.addAndMakeVisible(*k);
        card.knobs_.push_back(std::move(k));
    };
    auto addComboTo = [&](FxModuleCard& card, const char* fxKey, const char* suf, const juce::StringArray& items)
    {
        auto cb = std::make_unique<juce::ComboBox>();
        cb->addItemList(items, 1);
        card.addAndMakeVisible(*cb);
        auto att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, param_ids::fxParam(fxKey, suf), *cb);
        card.combos_.push_back(std::move(cb));
        card.comboAtts_.push_back(std::move(att));
    };
    auto addToggleTo = [&](FxModuleCard& card, const char* fxKey, const char* suf, const char* lbl)
    {
        auto tg = std::make_unique<juce::ToggleButton>(lbl);
        card.addAndMakeVisible(*tg);
        auto att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::fxParam(fxKey, suf), *tg);
        card.toggles_.push_back(std::move(tg));
        card.toggleAtts_.push_back(std::move(att));
    };

    // 0: EQ
    {
        auto c = std::make_unique<FxModuleCard>("1. PARAMETRIC EQ", colors::kAgedBrass);
        c->bypassAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::fxParam("eq", "bypass"), c->bypassBtn_);
        c->eqView_ = std::make_unique<EqResponseView>(processor_);
        c->addAndMakeVisible(*c->eqView_);
        for (auto [id, lbl] : std::initializer_list<std::pair<const char*, const char*>>{{"hp_hz", "HP"}, {"low_db", "LOW"}, {"mid_hz", "FRQ"}, {"mid_db", "MID"}, {"high_db", "HI"}, {"lp_hz", "LP"}, {"mix", "MIX"}})
            addKnobTo(*c, "eq", id, lbl, colors::kAgedBrass);
        fxCards_[0] = std::move(c);
    }
    // 1: Crunch
    {
        auto c = std::make_unique<FxModuleCard>("2. ANALOG CRUNCH", colors::kOxbloodAccent);
        c->bypassAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::fxParam("crunch", "bypass"), c->bypassBtn_);
        for (auto [id, lbl] : std::initializer_list<std::pair<const char*, const char*>>{{"grit", "GRIT"}, {"bias", "BIAS"}, {"tone", "TONE"}, {"mix", "MIX"}})
            addKnobTo(*c, "crunch", id, lbl, colors::kOxbloodAccent);
        fxCards_[1] = std::move(c);
    }
    // 2: Delay
    {
        auto c = std::make_unique<FxModuleCard>("3. BBD / TAPE DELAY", colors::kAmberGlow);
        c->bypassAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::fxParam("delay", "bypass"), c->bypassBtn_);
        addComboTo(*c, "delay", "sync_div", {"1/32", "1/16", "1/16T", "1/8", "1/8T", "1/8D", "1/4", "1/4T", "1/4D", "1/2", "1/1", "2/1", "4/1"});
        addToggleTo(*c, "delay", "sync_on", "SYNC");
        for (auto [id, lbl] : std::initializer_list<std::pair<const char*, const char*>>{{"time_ms", "TIME"}, {"feedback", "FBK"}, {"dark_hz", "DARK"}, {"mod", "MOD"}, {"width", "WDTH"}, {"mix", "MIX"}})
            addKnobTo(*c, "delay", id, lbl, colors::kAmberGlow);
        fxCards_[2] = std::move(c);
    }
    // 3: Reverb
    {
        auto c = std::make_unique<FxModuleCard>("4. DARK AMBIENT REVERB", colors::kModBlue);
        c->bypassAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::fxParam("reverb", "bypass"), c->bypassBtn_);
        addComboTo(*c, "reverb", "space", {"Room", "Hall", "Plate"});
        for (auto [id, lbl] : std::initializer_list<std::pair<const char*, const char*>>{{"predelay_ms", "PRE"}, {"decay", "DECAY"}, {"damp_hz", "DAMP"}, {"width", "WDTH"}, {"mix", "MIX"}})
            addKnobTo(*c, "reverb", id, lbl, colors::kModBlue);
        fxCards_[3] = std::move(c);
    }
    // 4: Distortion
    {
        auto c = std::make_unique<FxModuleCard>("5. MULTI DISTORTION", colors::kOxbloodAccent);
        c->bypassAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::fxParam("dist", "bypass"), c->bypassBtn_);
        addComboTo(*c, "dist", "mode", {"Overdrive", "Triode", "Fuzz", "Wavefold"});
        for (auto [id, lbl] : std::initializer_list<std::pair<const char*, const char*>>{{"drive", "DRV"}, {"pre_tilt", "TILT"}, {"post_tone", "TONE"}, {"mix", "MIX"}})
            addKnobTo(*c, "dist", id, lbl, colors::kOxbloodAccent);
        fxCards_[4] = std::move(c);
    }
    // 5: VHS
    {
        auto c = std::make_unique<FxModuleCard>("6. VHS TAPE LO-FI", colors::kAgedBrass);
        c->bypassAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::fxParam("vhs", "bypass"), c->bypassBtn_);
        for (auto [id, lbl] : std::initializer_list<std::pair<const char*, const char*>>{{"wow", "WOW"}, {"flutter", "FLUT"}, {"sat", "SAT"}, {"noise", "HISS"}, {"dropout", "DROP"}, {"softness", "SOFT"}, {"mix", "MIX"}})
            addKnobTo(*c, "vhs", id, lbl, colors::kAgedBrass);
        fxCards_[5] = std::move(c);
    }
    // 6: Chorus
    {
        auto c = std::make_unique<FxModuleCard>("7. BBD ENSEMBLE CHORUS", colors::kEmeraldLed);
        c->bypassAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::fxParam("chorus", "bypass"), c->bypassBtn_);
        for (auto [id, lbl] : std::initializer_list<std::pair<const char*, const char*>>{{"rate_hz", "RATE"}, {"depth", "DPTH"}, {"feedback", "FBK"}, {"voices", "VOX"}, {"width", "WDTH"}, {"mix", "MIX"}})
            addKnobTo(*c, "chorus", id, lbl, colors::kEmeraldLed);
        fxCards_[6] = std::move(c);
    }
    // 7: Signature Bit/SR Degrader
    {
        auto c = std::make_unique<FxModuleCard>("8. BIT / SR DEGRADER", colors::kAmberGlow);
        c->bypassAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::fxParam("bitcrush", "bypass"), c->bypassBtn_);
        for (auto [id, lbl] : std::initializer_list<std::pair<const char*, const char*>>{{"bits", "BITS"}, {"sample_rate_hz", "SR"}, {"pre_warm_hz", "PRE"}, {"post_warm_hz", "POST"}, {"dither", "DITH"}, {"mix", "MIX"}})
            addKnobTo(*c, "bitcrush", id, lbl, colors::kAmberGlow);
        fxCards_[7] = std::move(c);
    }

    for (auto& c : fxCards_)
        addAndMakeVisible(*c);

    rebuildOrderBar();
}

void ModFxTab::rebuildOrderBar()
{
    const auto ord = processor_.getAudioEngine().getEffectsChain().getOrder();
    for (int i = 0; i < kNumFxModules; ++i)
    {
        orderSlotBtns_[static_cast<size_t>(i)].setButtonText(juce::String(i + 1) + ". " + fxShortName(ord[static_cast<size_t>(i)]));
        orderSlotBtns_[static_cast<size_t>(i)].setToggleState(i == focusedOrderSlot_, juce::dontSendNotification);
    }
    resized();
}

void ModFxTab::moveOrderSlot(int slotIdx, int delta)
{
    const int targetIdx = slotIdx + delta;
    if (slotIdx < 0 || slotIdx >= kNumFxModules || targetIdx < 0 || targetIdx >= kNumFxModules)
        return;

    auto& chain = processor_.getAudioEngine().getEffectsChain();
    auto ord = chain.getOrder();
    std::swap(ord[static_cast<size_t>(slotIdx)], ord[static_cast<size_t>(targetIdx)]);
    if (chain.setOrder(ord))
    {
        focusedOrderSlot_ = targetIdx;
        rebuildOrderBar();
    }
}

void ModFxTab::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().reduced(4, 2);
    const int topH = static_cast<int>(b.getHeight() * 0.43f);
    b.removeFromTop(topH + 4);
    auto orderBar = b.removeFromTop(28).toFloat();
    g.setColour(colors::kModuleBayBg);
    g.fillRoundedRectangle(orderBar, 4.0f);
    g.setColour(colors::kBevelBorder);
    g.drawRoundedRectangle(orderBar, 4.0f, 1.0f);
}

void ModFxTab::resized()
{
    auto b = getLocalBounds().reduced(4, 2);
    const int topH = static_cast<int>(b.getHeight() * 0.43f);
    auto topArea = b.removeFromTop(topH);

    // Top-Left: 2x2 LFO 1..4 grid; Top-Right: Unified Mod Matrix
    auto lfoArea = topArea.removeFromLeft(static_cast<int>(topArea.getWidth() * 0.56f));
    auto matrixArea = topArea.withTrimmedLeft(6);

    const int lfoW = (lfoArea.getWidth() - 4) / 2;
    const int lfoH = (lfoArea.getHeight() - 4) / 2;
    auto lfoRow1 = lfoArea.removeFromTop(lfoH);
    lfoPanels_[0]->setBounds(lfoRow1.removeFromLeft(lfoW));
    lfoRow1.removeFromLeft(4);
    lfoPanels_[1]->setBounds(lfoRow1);

    lfoArea.removeFromTop(4);
    lfoPanels_[2]->setBounds(lfoArea.removeFromLeft(lfoW));
    lfoArea.removeFromLeft(4);
    lfoPanels_[3]->setBounds(lfoArea);

    matrixPanel_->setBounds(matrixArea);

    b.removeFromTop(4);
    auto orderBar = b.removeFromTop(28).reduced(4, 3);
    resetOrderBtn_.setBounds(orderBar.removeFromRight(76));
    orderBar.removeFromRight(4);
    moveRightBtn_.setBounds(orderBar.removeFromRight(62));
    orderBar.removeFromRight(2);
    moveLeftBtn_.setBounds(orderBar.removeFromRight(62));
    orderBar.removeFromRight(8);

    const int slotW = orderBar.getWidth() / kNumFxModules;
    for (int i = 0; i < kNumFxModules; ++i)
        orderSlotBtns_[static_cast<size_t>(i)].setBounds(orderBar.removeFromLeft(slotW).reduced(1, 0));

    b.removeFromTop(4);

    // Lay out the 8 FX module cards cleanly in their active rack order (2 rows x 4 columns)
    const auto ord = processor_.getAudioEngine().getEffectsChain().getOrder();
    const int cardH = (b.getHeight() - 4) / 2;
    auto row1 = b.removeFromTop(cardH);
    b.removeFromTop(4);
    auto row2 = b;

    const int cw1 = (row1.getWidth() - 12) / 4;
    const int cw2 = (row2.getWidth() - 12) / 4;
    for (int c = 0; c < 4; ++c)
    {
        fxCards_[static_cast<size_t>(ord[static_cast<size_t>(c)])]->setBounds(row1.removeFromLeft(cw1));
        row1.removeFromLeft(4);

        fxCards_[static_cast<size_t>(ord[static_cast<size_t>(c + 4)])]->setBounds(row2.removeFromLeft(cw2));
        row2.removeFromLeft(4);
    }
}

void ModMatrixPanel::syncIfGraphChanged()
{
    const uint64_t curVer = processor_.getAudioEngine().getRoutingGraph().getActiveVersion();
    if (curVer != lastSeenVersion_)
        rebuildRowsFromGraph();
}

void ModFxTab::refreshTelemetryDisplays()
{
    for (auto& p : lfoPanels_)
        p->refreshDisplay();
    if (fxCards_[0]->eqView_ != nullptr)
        fxCards_[0]->eqView_->repaint();

    matrixPanel_->syncIfGraphChanged();
}

} // namespace circular::ui
