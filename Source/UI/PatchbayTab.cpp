#include "PatchbayTab.h"

#include <cmath>

namespace circular::ui
{

namespace
{

constexpr float kPiF = 3.14159265f;

} // namespace

PatchbayTab::PatchbayTab(CircularProcessor& processor)
    : processor_(processor)
{
    buildJackLayout();

    resetAllBtn_.setButtonText("RESET PATCH TO DEFAULT");
    resetAllBtn_.onClick = [this]()
    {
        processor_.getAudioEngine().getRoutingGraph().resetPatchToDefault();
        alertBannerText_.clear();
        repaint();
    };
    addAndMakeVisible(resetAllBtn_);

    zoomInBtn_.setButtonText("+");
    zoomInBtn_.onClick = [this]()
    {
        zoom_ = std::clamp(zoom_ + 0.15f, 0.65f, 1.6f);
        repaint();
    };
    zoomOutBtn_.setButtonText("-");
    zoomOutBtn_.onClick = [this]()
    {
        zoom_ = std::clamp(zoom_ - 0.15f, 0.65f, 1.6f);
        repaint();
    };
    resetViewBtn_.setButtonText("1:1 VIEW");
    resetViewBtn_.onClick = [this]()
    {
        zoom_ = 1.0f;
        panOffset_ = {};
        repaint();
    };
    addAndMakeVisible(zoomOutBtn_);
    addAndMakeVisible(zoomInBtn_);
    addAndMakeVisible(resetViewBtn_);
}

void PatchbayTab::buildJackLayout()
{
    jacks_.clear();

    auto addOut = [&](PortType t, int id, const juce::String& lbl, float x, float y)
    {
        jacks_.push_back({true, t, id, lbl, {x, y}});
    };
    auto addIn = [&](PortType t, int id, const juce::String& lbl, float x, float y)
    {
        jacks_.push_back({false, t, id, lbl, {x, y}});
    };

    // Col 1: Osc Audio Out + CV Mod Sources
    addOut(PortType::Audio, static_cast<int>(AudioOutputPort::Osc1Out), "OSC 1", 155, 88);
    addOut(PortType::Audio, static_cast<int>(AudioOutputPort::Osc2Out), "OSC 2", 155, 138);
    addOut(PortType::Audio, static_cast<int>(AudioOutputPort::Osc3Out), "OSC 3", 155, 188);

    addOut(PortType::CV, static_cast<int>(ModSource::Lfo1), "LFO 1", 72, 272);
    addOut(PortType::CV, static_cast<int>(ModSource::Lfo2), "LFO 2", 155, 272);
    addOut(PortType::CV, static_cast<int>(ModSource::Lfo3), "LFO 3", 72, 316);
    addOut(PortType::CV, static_cast<int>(ModSource::Lfo4), "LFO 4", 155, 316);
    addOut(PortType::CV, static_cast<int>(ModSource::ModEnv1), "M.ENV1", 72, 360);
    addOut(PortType::CV, static_cast<int>(ModSource::ModEnv2), "M.ENV2", 155, 360);
    addOut(PortType::CV, static_cast<int>(ModSource::AmpEnv1), "AMP 1", 72, 404);
    addOut(PortType::CV, static_cast<int>(ModSource::AmpMasterEnv), "AMP M", 155, 404);
    addOut(PortType::CV, static_cast<int>(ModSource::Velocity), "VEL", 72, 448);
    addOut(PortType::CV, static_cast<int>(ModSource::ModWheel), "MODWHL", 155, 448);
    addOut(PortType::CV, static_cast<int>(ModSource::Aftertouch), "AT", 72, 492);
    addOut(PortType::CV, static_cast<int>(ModSource::KeyTrack), "KEY", 155, 492);

    // Col 2: Filter Slot A (Audio In, CV Cutoff In, Audio Out)
    const float ys[3] = {88.0f, 188.0f, 288.0f};
    for (int o = 0; o < 3; ++o)
    {
        addIn(PortType::Audio, static_cast<int>(AudioInputPort::Filter1AIn) + o * 2, "IN", 252, ys[o]);
        addIn(PortType::CV, static_cast<int>(ModDest::Flt1ACutoff) + o * 6, "CUT CV", 312, ys[o] + 24.0f);
        addOut(PortType::Audio, static_cast<int>(AudioOutputPort::Filter1AOut) + o * 2, "OUT", 372, ys[o]);

        addIn(PortType::Audio, static_cast<int>(AudioInputPort::Filter1BIn) + o * 2, "IN", 458, ys[o]);
        addIn(PortType::CV, static_cast<int>(ModDest::Flt1BCutoff) + o * 6, "CUT CV", 518, ys[o] + 24.0f);
        addOut(PortType::Audio, static_cast<int>(AudioOutputPort::Filter1BOut) + o * 2, "OUT", 578, ys[o]);

        addIn(PortType::Audio, static_cast<int>(AudioInputPort::AmpVca1In) + o, "IN", 662, ys[o]);
        addOut(PortType::Audio, static_cast<int>(AudioOutputPort::AmpVca1Out) + o, "OUT", 748, ys[o]);

        addIn(PortType::Audio, static_cast<int>(AudioInputPort::MixerIn1) + o, "CH" + juce::String(o + 1), 835, ys[o]);
    }

    // Feedback Delay (z^-1) Safe Loop Node
    addIn(PortType::Audio, static_cast<int>(AudioInputPort::FeedbackDelayIn), "FB IN", 458, 412);
    addOut(PortType::Audio, static_cast<int>(AudioOutputPort::FeedbackDelayOut), "FB z^-1", 578, 412);

    // Mixer Out + Master Voice Out
    addOut(PortType::Audio, static_cast<int>(AudioOutputPort::VoiceMixerL), "MIX", 905, 188);
    addIn(PortType::Audio, static_cast<int>(AudioInputPort::VoiceOutIn), "MST IN", 995, 188);

    // CV Targets Bay (Bottom-Right)
    addIn(PortType::CV, static_cast<int>(ModDest::AllOscPitch), "ALL PIT", 700, 385);
    addIn(PortType::CV, static_cast<int>(ModDest::Osc1Shape), "O1 SHP", 795, 385);
    addIn(PortType::CV, static_cast<int>(ModDest::AllFltCutoff), "ALL CUT", 890, 385);
    addIn(PortType::CV, static_cast<int>(ModDest::FxBitcrushBits), "BIT DPTH", 995, 385);
    addIn(PortType::CV, static_cast<int>(ModDest::FxBitcrushSampleRate), "BIT SR", 700, 448);
    addIn(PortType::CV, static_cast<int>(ModDest::FxVhsWow), "VHS WOW", 795, 448);
    addIn(PortType::CV, static_cast<int>(ModDest::FxDelayMix), "DLY MIX", 890, 448);
    addIn(PortType::CV, static_cast<int>(ModDest::FxReverbMix), "REV MIX", 995, 448);
}

juce::Point<float> PatchbayTab::toScreen(juce::Point<float> logical) const noexcept
{
    const float sx = std::max(0.55f, static_cast<float>(getWidth()) / 1080.0f) * zoom_;
    const float sy = std::max(0.55f, static_cast<float>(getHeight() - 36) / 530.0f) * zoom_;
    const float s = std::min(sx, sy);
    return {logical.x * s + panOffset_.x, 34.0f + logical.y * s + panOffset_.y};
}

juce::Point<float> PatchbayTab::toLogical(juce::Point<float> screen) const noexcept
{
    const float sx = std::max(0.55f, static_cast<float>(getWidth()) / 1080.0f) * zoom_;
    const float sy = std::max(0.55f, static_cast<float>(getHeight() - 36) / 530.0f) * zoom_;
    const float s = std::min(sx, sy);
    return {(screen.x - panOffset_.x) / s, (screen.y - 34.0f - panOffset_.y) / s};
}

int PatchbayTab::hitTestJack(juce::Point<float> screenPos) const noexcept
{
    for (int i = 0; i < static_cast<int>(jacks_.size()); ++i)
    {
        const auto sp = toScreen(jacks_[static_cast<size_t>(i)].logicalPos);
        if (sp.getDistanceFrom(screenPos) <= 13.5f)
            return i;
    }
    return -1;
}

void PatchbayTab::drawCatenary(juce::Graphics& g,
                               juce::Point<float> a,
                               juce::Point<float> b,
                               juce::Colour col,
                               float thickness,
                               float alpha,
                               bool dashed) const
{
    const float dist = a.getDistanceFrom(b);
    const float sag = std::min(82.0f, 16.0f + dist * 0.16f);

    juce::Path path;
    constexpr int kSegs = 24;
    for (int i = 0; i <= kSegs; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(kSegs);
        const float x = a.x + (b.x - a.x) * t;
        const float y = a.y + (b.y - a.y) * t + sag * std::sin(kPiF * t);
        if (i == 0)
            path.startNewSubPath(x, y);
        else
            path.lineTo(x, y);
    }

    if (!dashed)
    {
        g.setColour(juce::Colours::black.withAlpha(0.45f * alpha));
        juce::Path shadow = path;
        shadow.applyTransform(juce::AffineTransform::translation(0.0f, 4.0f));
        g.strokePath(shadow, juce::PathStrokeType(thickness + 1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    g.setColour(col.withAlpha(alpha));
    if (dashed)
    {
        const float dashes[2] = {5.0f, 4.0f};
        juce::Path dashedPath;
        juce::PathStrokeType(thickness).createDashedStroke(dashedPath, path, dashes, 2);
        g.fillPath(dashedPath);
    }
    else
    {
        g.strokePath(path, juce::PathStrokeType(thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

void PatchbayTab::paint(juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour(colors::kOledBg);
    g.fillRoundedRectangle(b.reduced(4, 2), 5.0f);

    // Top control strip background
    auto topBar = b.reduced(4, 2).removeFromTop(30.0f);
    g.setColour(colors::kModuleBayBg);
    g.fillRoundedRectangle(topBar, 4.0f);

    // Subtle Patchbay Grid & Legend
    g.setColour(colors::kEmeraldLed);
    g.fillEllipse(topBar.getX() + 10.0f, topBar.getCentreY() - 4.0f, 8.0f, 8.0f);
    g.setColour(colors::kWarmStone);
    g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    g.drawText("INHERIT", juce::Rectangle<float>(topBar.getX() + 22.0f, topBar.getY(), 54.0f, topBar.getHeight()).toNearestInt(), juce::Justification::centredLeft);

    g.setColour(colors::kAmberGlow);
    g.fillEllipse(topBar.getX() + 78.0f, topBar.getCentreY() - 4.0f, 8.0f, 8.0f);
    g.setColour(colors::kWarmStone);
    g.drawText("CUSTOM", juce::Rectangle<float>(topBar.getX() + 90.0f, topBar.getY(), 54.0f, topBar.getHeight()).toNearestInt(), juce::Justification::centredLeft);

    g.setColour(colors::kOxbloodAccent);
    g.fillEllipse(topBar.getX() + 148.0f, topBar.getCentreY() - 4.0f, 8.0f, 8.0f);
    g.setColour(colors::kWarmStone);
    g.drawText("DISCONNECTED (R-Click Jack)", juce::Rectangle<float>(topBar.getX() + 160.0f, topBar.getY(), 190.0f, topBar.getHeight()).toNearestInt(), juce::Justification::centredLeft);

    // Module backdrop boxes inside logical coordinates
    auto drawLogicalBox = [&](float x, float y, float w, float h, const juce::String& title, juce::Colour acc)
    {
        const auto p0 = toScreen({x, y});
        const auto p1 = toScreen({x + w, y + h});
        CircularLookAndFeel::paintModulePanel(g, juce::Rectangle<float>(p0.x, p0.y, p1.x - p0.x, p1.y - p0.y), title, acc);
    };

    drawLogicalBox(28, 42, 160, 178, "OSCILLATORS OUT", colors::kAmberGlow);
    drawLogicalBox(28, 228, 160, 290, "MOD SOURCES (CV)", colors::kModBlue);
    drawLogicalBox(222, 42, 180, 282, "FILTER A BANK", colors::kOxbloodAccent);
    drawLogicalBox(428, 42, 180, 282, "FILTER B BANK", colors::kOxbloodAccent);
    drawLogicalBox(428, 366, 180, 74, "FEEDBACK LOOP (z^-1)", colors::kEmeraldLed);
    drawLogicalBox(634, 42, 144, 282, "AMP VCAs", colors::kAmberGlow);
    drawLogicalBox(805, 42, 128, 282, "VOICE MIXER", colors::kAgedBrass);
    drawLogicalBox(948, 134, 96, 86, "VOICE OUT", colors::kIvorySilk);
    drawLogicalBox(648, 342, 396, 140, "CV DESTINATIONS", colors::kModBlue);

    const auto& graph = processor_.getAudioEngine().getRoutingGraph();

    auto findJackPoint = [&](bool isOut, PortType t, int enumId, juce::Point<float>& outPt) -> bool
    {
        for (const auto& j : jacks_)
        {
            if (j.isOutput == isOut && j.type == t && j.enumId == enumId)
            {
                outPt = toScreen(j.logicalPos);
                return true;
            }
        }
        return false;
    };

    // 1. Draw subtle dashed Default Inheritance paths for active InheritDefault audio inputs
    struct DefaultLink { AudioOutputPort s; AudioInputPort d; };
    static constexpr DefaultLink kDefaultAudioLinks[] = {
        {AudioOutputPort::Osc1Out, AudioInputPort::Filter1AIn},
        {AudioOutputPort::Osc2Out, AudioInputPort::Filter2AIn},
        {AudioOutputPort::Osc3Out, AudioInputPort::Filter3AIn},
        {AudioOutputPort::Filter1AOut, AudioInputPort::Filter1BIn},
        {AudioOutputPort::Filter2AOut, AudioInputPort::Filter2BIn},
        {AudioOutputPort::Filter3AOut, AudioInputPort::Filter3BIn},
        {AudioOutputPort::Filter1BOut, AudioInputPort::AmpVca1In},
        {AudioOutputPort::Filter2BOut, AudioInputPort::AmpVca2In},
        {AudioOutputPort::Filter3BOut, AudioInputPort::AmpVca3In},
        {AudioOutputPort::AmpVca1Out, AudioInputPort::MixerIn1},
        {AudioOutputPort::AmpVca2Out, AudioInputPort::MixerIn2},
        {AudioOutputPort::AmpVca3Out, AudioInputPort::MixerIn3},
        {AudioOutputPort::VoiceMixerL, AudioInputPort::VoiceOutIn}
    };
    for (const auto& dl : kDefaultAudioLinks)
    {
        if (graph.getAudioInputState(dl.d) != InputInheritanceState::InheritDefault)
            continue;
        juce::Point<float> p0, p1;
        if (findJackPoint(true, PortType::Audio, static_cast<int>(dl.s), p0) &&
            findJackPoint(false, PortType::Audio, static_cast<int>(dl.d), p1))
        {
            drawCatenary(g, p0, p1, colors::kEmeraldLed, 1.4f, 0.34f, true);
        }
    }

    // 2. Draw all Jacks with 3-State Inheritance Rings
    for (int i = 0; i < static_cast<int>(jacks_.size()); ++i)
    {
        const auto& j = jacks_[static_cast<size_t>(i)];
        const auto sp = toScreen(j.logicalPos);
        const bool isHover = (i == hoveredJackIdx_);

        juce::Colour ringCol = (j.type == PortType::Audio) ? colors::kAgedBrass : colors::kModBlue;
        if (!j.isOutput)
        {
            const auto st = (j.type == PortType::Audio)
                                ? graph.getAudioInputState(static_cast<AudioInputPort>(j.enumId))
                                : graph.getCvDestState(static_cast<ModDest>(j.enumId));
            ringCol = (st == InputInheritanceState::InheritDefault)
                          ? colors::kEmeraldLed
                          : (st == InputInheritanceState::Custom ? colors::kAmberGlow : colors::kOxbloodAccent);
        }

        const float r = isHover ? 8.5f : 7.0f;
        g.setColour(colors::kOledBg);
        g.fillEllipse(sp.x - r - 1.5f, sp.y - r - 1.5f, (r + 1.5f) * 2.0f, (r + 1.5f) * 2.0f);
        g.setColour(ringCol);
        g.drawEllipse(sp.x - r, sp.y - r, r * 2.0f, r * 2.0f, isHover ? 2.4f : 1.8f);
        g.setColour(juce::Colour(0xFF060606));
        g.fillEllipse(sp.x - 3.2f, sp.y - 3.2f, 6.4f, 6.4f);

        g.setColour(colors::kIvorySilk);
        g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
        g.drawText(j.label,
                   juce::Rectangle<float>(sp.x - 30.0f, sp.y + r + 1.0f, 60.0f, 12.0f).toNearestInt(),
                   juce::Justification::centred);
    }

    // 3. Draw Custom Audio Wires & Unified CV Modulation Wires with anti-spaghetti hover focus
    const auto audioWires = graph.getAudioWires();
    for (const auto& w : audioWires)
    {
        if (!w.enabled)
            continue;
        juce::Point<float> p0, p1;
        if (findJackPoint(true, PortType::Audio, static_cast<int>(w.source), p0) &&
            findJackPoint(false, PortType::Audio, static_cast<int>(w.dest), p1))
        {
            bool related = (hoveredJackIdx_ < 0);
            if (!related)
            {
                const auto& hj = jacks_[static_cast<size_t>(hoveredJackIdx_)];
                related = hj.type == PortType::Audio &&
                          ((hj.isOutput && hj.enumId == static_cast<int>(w.source)) ||
                           (!hj.isOutput && hj.enumId == static_cast<int>(w.dest)));
            }
            drawCatenary(g, p0, p1, colors::kAmberGlow, related ? 2.8f : 1.8f, related ? 0.92f : 0.24f, false);
        }
    }

    const auto modRoutes = graph.getModRoutes();
    for (const auto& r : modRoutes)
    {
        if (!r.enabled)
            continue;
        juce::Point<float> p0, p1;
        if (findJackPoint(true, PortType::CV, static_cast<int>(r.source), p0) &&
            findJackPoint(false, PortType::CV, static_cast<int>(r.dest), p1))
        {
            bool related = (hoveredJackIdx_ < 0);
            if (!related)
            {
                const auto& hj = jacks_[static_cast<size_t>(hoveredJackIdx_)];
                related = hj.type == PortType::CV &&
                          ((hj.isOutput && hj.enumId == static_cast<int>(r.source)) ||
                           (!hj.isOutput && hj.enumId == static_cast<int>(r.dest)));
            }
            drawCatenary(g, p0, p1, colors::kModBlue.brighter(0.2f), related ? 2.4f : 1.6f, related ? 0.90f : 0.24f, false);
        }
    }

    // 4. Active Dragging Wire Preview
    if (draggingFromJackIdx_ >= 0 && draggingFromJackIdx_ < static_cast<int>(jacks_.size()))
    {
        const auto& srcJack = jacks_[static_cast<size_t>(draggingFromJackIdx_)];
        const auto p0 = toScreen(srcJack.logicalPos);
        const auto col = (srcJack.type == PortType::Audio) ? colors::kAmberGlow : colors::kModBlue;
        drawCatenary(g, p0, dragCurrentScreenPos_, col, 3.0f, 0.95f, false);
    }

    // 5. Diagnostic Alert Banner (Cycle / Type Mismatch)
    if (alertBannerText_.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() * 0.001 < alertExpireTimeSec_)
    {
        auto ab = b.reduced(24.0f, 8.0f).removeFromBottom(28.0f);
        g.setColour(colors::kOxbloodAccent.withAlpha(0.92f));
        g.fillRoundedRectangle(ab, 4.0f);
        g.setColour(colors::kIvorySilk);
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        g.drawText(alertBannerText_, ab.toNearestInt(), juce::Justification::centred);
    }
}

void PatchbayTab::resized()
{
    auto topBar = getLocalBounds().reduced(4, 2).removeFromTop(30).reduced(6, 3);
    resetAllBtn_.setBounds(topBar.removeFromRight(170));
    topBar.removeFromRight(6);
    resetViewBtn_.setBounds(topBar.removeFromRight(68));
    topBar.removeFromRight(2);
    zoomInBtn_.setBounds(topBar.removeFromRight(26));
    topBar.removeFromRight(2);
    zoomOutBtn_.setBounds(topBar.removeFromRight(26));
}

void PatchbayTab::mouseMove(const juce::MouseEvent& e)
{
    const int nextHover = hitTestJack(e.position);
    if (nextHover != hoveredJackIdx_)
    {
        hoveredJackIdx_ = nextHover;
        repaint();
    }
}

void PatchbayTab::mouseDown(const juce::MouseEvent& e)
{
    const int idx = hitTestJack(e.position);
    if (e.mods.isPopupMenu() || (idx >= 0 && !jacks_[static_cast<size_t>(idx)].isOutput))
    {
        if (idx >= 0)
        {
            if (e.mods.isPopupMenu())
            {
                showJackContextMenu(idx);
                return;
            }
        }
    }

    if (idx >= 0)
    {
        draggingFromJackIdx_ = idx;
        dragCurrentScreenPos_ = e.position;
        repaint();
    }
    else if (e.mods.isLeftButtonDown() || e.mods.isMiddleButtonDown())
    {
        isPanning_ = true;
        lastPanMouse_ = e.position;
    }
}

void PatchbayTab::mouseDrag(const juce::MouseEvent& e)
{
    if (draggingFromJackIdx_ >= 0)
    {
        dragCurrentScreenPos_ = e.position;
        hoveredJackIdx_ = hitTestJack(e.position);
        repaint();
    }
    else if (isPanning_)
    {
        panOffset_ += (e.position - lastPanMouse_);
        lastPanMouse_ = e.position;
        repaint();
    }
}

void PatchbayTab::mouseUp(const juce::MouseEvent& e)
{
    isPanning_ = false;
    if (draggingFromJackIdx_ < 0)
        return;

    const int targetIdx = hitTestJack(e.position);
    if (targetIdx >= 0 && targetIdx != draggingFromJackIdx_)
    {
        auto a = jacks_[static_cast<size_t>(draggingFromJackIdx_)];
        auto b = jacks_[static_cast<size_t>(targetIdx)];
        if (!a.isOutput && b.isOutput)
            std::swap(a, b);

        auto& graph = processor_.getAudioEngine().getRoutingGraph();
        if (a.type != b.type)
        {
            alertBannerText_ = "Type mismatch: Cannot patch Audio to CV port.";
            alertExpireTimeSec_ = juce::Time::getMillisecondCounterHiRes() * 0.001 + 4.0;
        }
        else if (!a.isOutput || b.isOutput)
        {
            alertBannerText_ = "Connect an Output/Source jack to an Input/Destination jack.";
            alertExpireTimeSec_ = juce::Time::getMillisecondCounterHiRes() * 0.001 + 3.0;
        }
        else if (a.type == PortType::Audio)
        {
            juce::String err;
            if (graph.addAudioWire(static_cast<AudioOutputPort>(a.enumId),
                                   static_cast<AudioInputPort>(b.enumId),
                                   1.0f,
                                   &err) == 0u)
            {
                alertBannerText_ = err.isNotEmpty() ? err : "Zero-delay cycle rejected.";
                alertExpireTimeSec_ = juce::Time::getMillisecondCounterHiRes() * 0.001 + 4.5;
            }
            else
            {
                alertBannerText_.clear();
            }
        }
        else
        {
            graph.addOrUpdateModRoute({
                0u,
                static_cast<ModSource>(a.enumId),
                static_cast<ModDest>(b.enumId),
                0.45f,
                true,
                true
            });
            alertBannerText_.clear();
        }
    }

    draggingFromJackIdx_ = -1;
    repaint();
}

void PatchbayTab::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    zoom_ = std::clamp(zoom_ + wheel.deltaY * 0.12f, 0.65f, 1.6f);
    repaint();
}

void PatchbayTab::showJackContextMenu(int jackIndex)
{
    const auto jack = jacks_[static_cast<size_t>(jackIndex)];
    if (jack.isOutput)
        return;

    juce::PopupMenu menu;
    menu.addSectionHeader(jack.label + " Input Inheritance");
    menu.addItem(1, "Reset to Inherit Default");
    menu.addItem(2, "Disconnect (Mute Input)");

    juce::Component::SafePointer<PatchbayTab> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                       [safeThis, jack](int chosen)
    {
        if (safeThis == nullptr)
            return;
        auto& g = safeThis->processor_.getAudioEngine().getRoutingGraph();
        if (chosen == 1)
        {
            if (jack.type == PortType::Audio)
                g.resetAudioInputToDefault(static_cast<AudioInputPort>(jack.enumId));
            else
                g.resetCvDestToDefault(static_cast<ModDest>(jack.enumId));
        }
        else if (chosen == 2)
        {
            if (jack.type == PortType::Audio)
                g.setAudioInputState(static_cast<AudioInputPort>(jack.enumId), InputInheritanceState::Disconnected);
            else
                g.setCvDestState(static_cast<ModDest>(jack.enumId), InputInheritanceState::Disconnected);
        }
        safeThis->repaint();
    });
}

} // namespace circular::ui
