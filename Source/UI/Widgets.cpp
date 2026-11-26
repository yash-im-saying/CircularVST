#include "Widgets.h"
#include "../Core/ParameterInterface.h"
#include "../DSP/EffectsChain.h"
#include "../DSP/FilterEngine.h"

#include <cmath>

namespace circular::ui
{

namespace
{

constexpr float kPiF = 3.14159265f;

float loadParamVal(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float def) noexcept
{
    if (const auto* raw = apvts.getRawParameterValue(id))
        return raw->load(std::memory_order_relaxed);
    return def;
}

} // namespace

HardwareKnob::HardwareKnob(juce::AudioProcessorValueTreeState& apvts,
                           const juce::String& paramId,
                           const juce::String& shortLabel,
                           juce::Colour accentColour)
    : labelText_(shortLabel)
    , accent_(accentColour)
{
    slider_.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider_.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 52, 13);
    slider_.setColour(juce::Slider::rotarySliderFillColourId, accent_);
    slider_.setColour(juce::Slider::textBoxTextColourId, colors::kIvorySilk);
    slider_.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider_.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    slider_.setDoubleClickReturnValue(true, apvts.getParameter(paramId) ? apvts.getParameter(paramId)->convertFrom0to1(apvts.getParameter(paramId)->getDefaultValue()) : 0.0f);
    addAndMakeVisible(slider_);

    nameLabel_.setText(labelText_, juce::dontSendNotification);
    nameLabel_.setJustificationType(juce::Justification::centred);
    nameLabel_.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    nameLabel_.setColour(juce::Label::textColourId, colors::kWarmStone);
    addAndMakeVisible(nameLabel_);

    if (apvts.getParameter(paramId) != nullptr)
        attachment_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramId, slider_);
}

void HardwareKnob::resized()
{
    auto b = getLocalBounds();
    nameLabel_.setBounds(b.removeFromTop(14));
    slider_.setBounds(b);
}

void HardwareKnob::paint(juce::Graphics&)
{
}

// =============================================================================
WavetableWaveformView::WavetableWaveformView(CircularProcessor& processor, int oscIndex0Based)
    : processor_(processor)
    , oscIdx_(oscIndex0Based)
{
}

void WavetableWaveformView::paint(juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(colors::kOledBg);
    g.fillRoundedRectangle(b, 3.5f);
    g.setColour(colors::kBevelBorder);
    g.drawRoundedRectangle(b, 3.5f, 1.0f);

    const float cy = b.getCentreY();
    g.setColour(colors::kMutedBrass.withAlpha(0.22f));
    g.drawLine(b.getX() + 4.0f, cy, b.getRight() - 4.0f, cy, 0.8f);

    auto& apvts = processor_.getAPVTS();
    const int idx1 = oscIdx_ + 1;
    const auto wave = static_cast<OscWaveform>(static_cast<int>(loadParamVal(apvts, param_ids::oscParam(idx1, "waveform"), 1.0f)));
    const float shapePos = loadParamVal(apvts, param_ids::oscParam(idx1, "shape_pos"), 0.5f);
    const bool bypassed = loadParamVal(apvts, param_ids::oscParam(idx1, "bypass"), 0.0f) >= 0.5f;

    juce::Path p;
    const int pts = std::max(32, static_cast<int>(b.getWidth()) - 8);
    const auto tbl = processor_.getAudioEngine().getWavetableBank().getSlotTable(oscIdx_);

    for (int i = 0; i <= pts; ++i)
    {
        const float ph = static_cast<float>(i) / static_cast<float>(pts);
        float y = 0.0f;
        switch (wave)
        {
            case OscWaveform::Sine:
                y = std::sin(2.0f * kPiF * ph);
                break;
            case OscWaveform::Saw:
                y = 2.0f * ph - 1.0f;
                break;
            case OscWaveform::Triangle:
                y = 4.0f * std::abs(ph - std::floor(ph + 0.75f) + 0.25f) - 1.0f;
                break;
            case OscWaveform::SquarePWM:
            {
                const float pw = std::clamp(shapePos, 0.05f, 0.95f);
                y = (ph < pw) ? 1.0f : -1.0f;
                break;
            }
            case OscWaveform::Wavetable:
            {
                if (tbl != nullptr && tbl->numFrames > 0)
                {
                    const int frame = std::clamp(static_cast<int>(shapePos * static_cast<float>(tbl->numFrames - 1)), 0, tbl->numFrames - 1);
                    const float* fPtr = tbl->getFrameMipPtr(frame, 0);
                    const int sIdx = std::clamp(static_cast<int>(ph * static_cast<float>(kWavetableFrameSize - 1)), 0, kWavetableFrameSize - 1);
                    y = fPtr[sIdx];
                }
                break;
            }
        }

        const float px = b.getX() + 4.0f + ph * (b.getWidth() - 8.0f);
        const float py = cy - std::clamp(y, -1.1f, 1.1f) * (b.getHeight() * 0.34f);
        if (i == 0)
            p.startNewSubPath(px, py);
        else
            p.lineTo(px, py);
    }

    const juce::Colour lineCol = bypassed ? colors::kMutedBrass.withAlpha(0.45f) : colors::kAmberGlow;
    g.setColour(lineCol);
    g.strokePath(p, juce::PathStrokeType(1.6f));

    if (wave == OscWaveform::Wavetable && tbl != nullptr)
    {
        g.setColour(colors::kWarmStone);
        g.setFont(juce::FontOptions(9.5f));
        g.drawText(juce::String(tbl->name) + " [WT]",
                   b.reduced(5.0f, 2.0f).removeFromBottom(13.0f).toNearestInt(),
                   juce::Justification::centredRight,
                   true);
    }
}

void WavetableWaveformView::mouseUp(const juce::MouseEvent& e)
{
    if (e.mouseWasClicked())
        showTableMenu();
}

void WavetableWaveformView::showTableMenu()
{
    juce::PopupMenu menu;
    auto& bank = processor_.getAudioEngine().getWavetableBank();
    const auto cur = bank.getSlotTable(oscIdx_);

    menu.addSectionHeader("Factory Wavetables");
    const int n = bank.getNumFactoryTables();
    for (int i = 0; i < n; ++i)
    {
        const auto tbl = bank.getFactoryTable(i);
        const bool ticked = (cur != nullptr && tbl != nullptr && cur->sha256Hex == tbl->sha256Hex);
        menu.addItem(100 + i, tbl->name, true, ticked);
    }
    menu.addSeparator();
    menu.addItem(1, "Import Custom .wav Wavetable...");

    juce::Component::SafePointer<WavetableWaveformView> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                       [safeThis](int chosen)
    {
        if (safeThis == nullptr)
            return;
        auto& b = safeThis->processor_.getAudioEngine().getWavetableBank();
        if (chosen >= 100)
        {
            const int idx = chosen - 100;
            if (auto tbl = b.getFactoryTable(idx))
            {
                b.setSlotTable(safeThis->oscIdx_, tbl);
                if (auto* wp = safeThis->processor_.getAPVTS().getParameter(param_ids::oscParam(safeThis->oscIdx_ + 1, "waveform")))
                    wp->setValueNotifyingHost(wp->convertTo0to1(static_cast<float>(OscWaveform::Wavetable)));
                safeThis->repaint();
            }
        }
        else if (chosen == 1)
        {
            safeThis->fileChooser_ = std::make_shared<juce::FileChooser>(
                "Import 2048-Sample Multi-Frame .wav Wavetable",
                juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
                "*.wav");
            safeThis->fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                                [safeThis](const juce::FileChooser& fc)
            {
                if (safeThis == nullptr)
                    return;
                const auto f = fc.getResult();
                if (f.existsAsFile())
                {
                    std::string err;
                    if (auto loaded = safeThis->processor_.getAudioEngine().getWavetableBank().loadFromWavFile(f, &err))
                    {
                        safeThis->processor_.getAudioEngine().getWavetableBank().setSlotTable(safeThis->oscIdx_, loaded);
                        if (auto* wp = safeThis->processor_.getAPVTS().getParameter(param_ids::oscParam(safeThis->oscIdx_ + 1, "waveform")))
                            wp->setValueNotifyingHost(wp->convertTo0to1(static_cast<float>(OscWaveform::Wavetable)));
                        safeThis->repaint();
                    }
                }
            });
        }
    });
}

// =============================================================================
FilterResponseView::FilterResponseView(CircularProcessor& processor, int oscIndex0Based, int slotIndex0Based)
    : processor_(processor)
    , oscIdx_(oscIndex0Based)
    , slotIdx_(slotIndex0Based)
    , prefix_("flt" + juce::String(oscIdx_ + 1) + (slotIdx_ == 0 ? "a" : "b"))
{
}

void FilterResponseView::paint(juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(colors::kOledBg);
    g.fillRoundedRectangle(b, 3.5f);
    g.setColour(colors::kBevelBorder);
    g.drawRoundedRectangle(b, 3.5f, 1.0f);

    auto& apvts = processor_.getAPVTS();
    const bool bypass = loadParamVal(apvts, prefix_ + ".bypass", 0.0f) >= 0.5f;
    const auto topo = static_cast<FilterTopology>(static_cast<int>(loadParamVal(apvts, prefix_ + ".topology", 1.0f)));
    const float fc = loadParamVal(apvts, prefix_ + ".cutoff_hz", 3200.0f);
    const float res = loadParamVal(apvts, prefix_ + ".resonance", 0.22f);
    const float mix = loadParamVal(apvts, prefix_ + ".mix", 1.0f);
    const double sr = std::max(44100.0, processor_.getAudioEngine().getSampleRate());

    // 0 dB reference grid
    const float y0db = b.getY() + b.getHeight() * 0.42f;
    g.setColour(colors::kMutedBrass.withAlpha(0.20f));
    g.drawLine(b.getX() + 3.0f, y0db, b.getRight() - 3.0f, y0db, 0.8f);

    juce::Path curve;
    const int cols = std::max(24, static_cast<int>(b.getWidth()) - 6);
    for (int i = 0; i <= cols; ++i)
    {
        const float normX = static_cast<float>(i) / static_cast<float>(cols);
        const double freq = 20.0 * std::pow(1000.0, static_cast<double>(normX));
        const float mag = bypass ? 1.0f
                                 : dsp::FilterEngine::evaluateMagnitudeResponse(topo, fc, res, mix, sr, freq);
        const float db = std::clamp(20.0f * std::log10(std::max(mag, 1.0e-3f)), -30.0f, 18.0f);
        const float normY = (18.0f - db) / 48.0f;
        const float px = b.getX() + 3.0f + normX * (b.getWidth() - 6.0f);
        const float py = b.getY() + 3.0f + normY * (b.getHeight() - 6.0f);
        if (i == 0)
            curve.startNewSubPath(px, py);
        else
            curve.lineTo(px, py);
    }

    const juce::Colour accent = bypass ? colors::kMutedBrass.withAlpha(0.45f) : colors::kOxbloodAccent.brighter(0.2f);
    g.setColour(accent);
    g.strokePath(curve, juce::PathStrokeType(1.7f));

    if (!bypass)
    {
        const float xCutNorm = std::clamp(std::log10(std::max(20.0f, fc) / 20.0f) / 3.0f, 0.0f, 1.0f);
        const float cx = b.getX() + 3.0f + xCutNorm * (b.getWidth() - 6.0f);
        const float cy = b.getY() + 3.0f + (1.0f - std::clamp(res, 0.0f, 1.0f)) * (b.getHeight() - 6.0f);
        g.setColour(colors::kAmberGlow);
        g.fillEllipse(cx - 3.0f, cy - 3.0f, 6.0f, 6.0f);
    }
}

void FilterResponseView::mouseDown(const juce::MouseEvent& e)
{
    applyPointerEdit(e.position);
}

void FilterResponseView::mouseDrag(const juce::MouseEvent& e)
{
    applyPointerEdit(e.position);
}

void FilterResponseView::applyPointerEdit(juce::Point<float> pos)
{
    const auto b = getLocalBounds().toFloat().reduced(3.0f);
    if (b.getWidth() <= 4.0f || b.getHeight() <= 4.0f)
        return;

    const float nx = std::clamp((pos.x - b.getX()) / b.getWidth(), 0.0f, 1.0f);
    const float ny = std::clamp(1.0f - (pos.y - b.getY()) / b.getHeight(), 0.0f, 1.0f);
    const float fc = 20.0f * std::pow(1000.0f, nx);

    if (auto* pCut = processor_.getAPVTS().getParameter(prefix_ + ".cutoff_hz"))
        pCut->setValueNotifyingHost(pCut->convertTo0to1(fc));
    if (auto* pRes = processor_.getAPVTS().getParameter(prefix_ + ".resonance"))
        pRes->setValueNotifyingHost(pRes->convertTo0to1(ny));
    repaint();
}

// =============================================================================
EnvelopeCurveView::EnvelopeCurveView(CircularProcessor& processor, const juce::String& envKey, int telemetryIdx)
    : processor_(processor)
    , envKey_(envKey)
    , telemetryIdx_(telemetryIdx)
{
}

void EnvelopeCurveView::setEnvKey(const juce::String& newKey, int newTelemetryIdx)
{
    envKey_ = newKey;
    telemetryIdx_ = newTelemetryIdx;
    repaint();
}

void EnvelopeCurveView::paint(juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(colors::kOledBg);
    g.fillRoundedRectangle(b, 3.5f);
    g.setColour(colors::kBevelBorder);
    g.drawRoundedRectangle(b, 3.5f, 1.0f);

    auto& apvts = processor_.getAPVTS();
    const float atk = loadParamVal(apvts, "env." + envKey_ + ".attack_ms", 12.0f);
    const float dec = loadParamVal(apvts, "env." + envKey_ + ".decay_ms", 650.0f);
    const float sus = loadParamVal(apvts, "env." + envKey_ + ".sustain", 0.78f);
    const float rel = loadParamVal(apvts, "env." + envKey_ + ".release_ms", 520.0f);
    const float crv = loadParamVal(apvts, "env." + envKey_ + ".curve", 0.25f);

    const float w = b.getWidth() - 10.0f;
    const float h = b.getHeight() - 10.0f;
    const float x0 = b.getX() + 5.0f;
    const float yBot = b.getBottom() - 5.0f;

    const float normA = std::clamp(std::sqrt(atk / 10000.0f), 0.04f, 0.28f);
    const float normD = std::clamp(std::sqrt(dec / 10000.0f), 0.05f, 0.28f);
    const float normR = std::clamp(std::sqrt(rel / 15000.0f), 0.05f, 0.28f);
    const float normS = std::max(0.12f, 1.0f - normA - normD - normR);

    const float xA = x0 + normA * w;
    const float xD = xA + normD * w;
    const float xS = xD + normS * w;
    const float xR = xS + normR * w;
    const float yPeak = yBot - h;
    const float ySus = yBot - sus * h;

    auto shapeT = [&](float t) -> float
    {
        const float expo = std::pow(2.0f, -crv * 1.8f);
        return std::pow(std::clamp(t, 0.0f, 1.0f), expo);
    };

    juce::Path path;
    path.startNewSubPath(x0, yBot);
    for (int i = 1; i <= 12; ++i)
    {
        const float t = static_cast<float>(i) / 12.0f;
        path.lineTo(x0 + (xA - x0) * t, yBot - shapeT(t) * h);
    }
    for (int i = 1; i <= 12; ++i)
    {
        const float t = static_cast<float>(i) / 12.0f;
        path.lineTo(xA + (xD - xA) * t, yPeak + shapeT(t) * (ySus - yPeak));
    }
    path.lineTo(xS, ySus);
    for (int i = 1; i <= 12; ++i)
    {
        const float t = static_cast<float>(i) / 12.0f;
        path.lineTo(xS + (xR - xS) * t, ySus + shapeT(t) * (yBot - ySus));
    }

    g.setColour(colors::kAmberGlow);
    g.strokePath(path, juce::PathStrokeType(1.7f));

    // Active telemetry meter bar inside top-right corner
    if (telemetryIdx_ >= 0 && telemetryIdx_ < static_cast<int>(processor_.getTelemetry().envActivity.size()))
    {
        const float act = std::clamp(processor_.getTelemetry().envActivity[static_cast<size_t>(telemetryIdx_)].load(), 0.0f, 1.0f);
        if (act > 0.01f)
        {
            g.setColour(colors::kAmberGlow.withAlpha(act));
            g.fillEllipse(b.getRight() - 10.0f, b.getY() + 4.0f, 5.0f, 5.0f);
        }
    }
}

// =============================================================================
LfoScopeView::LfoScopeView(CircularProcessor& processor, int lfoIndex0Based)
    : processor_(processor)
    , lfoIdx_(lfoIndex0Based)
{
}

void LfoScopeView::paint(juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(colors::kOledBg);
    g.fillRoundedRectangle(b, 3.5f);
    g.setColour(colors::kBevelBorder);
    g.drawRoundedRectangle(b, 3.5f, 1.0f);

    auto& apvts = processor_.getAPVTS();
    const auto shape = static_cast<LfoShape>(static_cast<int>(loadParamVal(apvts, param_ids::lfoParam(lfoIdx_ + 1, "shape"), 0.0f)));
    const bool bipolar = loadParamVal(apvts, param_ids::lfoParam(lfoIdx_ + 1, "bipolar"), 1.0f) >= 0.5f;

    juce::Path p;
    const int n = 48;
    for (int i = 0; i <= n; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(n);
        float y = 0.0f;
        switch (shape)
        {
            case LfoShape::Sine: y = std::sin(2.0f * kPiF * t); break;
            case LfoShape::Triangle: y = 4.0f * std::abs(t - std::floor(t + 0.75f) + 0.25f) - 1.0f; break;
            case LfoShape::Saw: y = 2.0f * t - 1.0f; break;
            case LfoShape::ReverseSaw: y = 1.0f - 2.0f * t; break;
            case LfoShape::Square: y = (t < 0.5f) ? 1.0f : -1.0f; break;
            case LfoShape::SampleAndHold: y = (static_cast<int>(t * 6.0f) % 2 == 0) ? 0.65f : -0.55f; break;
            case LfoShape::SmoothedRandom: y = 0.7f * std::sin(4.0f * kPiF * t + 0.4f) * std::cos(kPiF * t); break;
        }
        if (!bipolar)
            y = 2.0f * (0.5f * (y + 1.0f)) - 1.0f;

        const float px = b.getX() + 4.0f + t * (b.getWidth() - 8.0f);
        const float py = b.getCentreY() - y * (b.getHeight() * 0.34f);
        if (i == 0)
            p.startNewSubPath(px, py);
        else
            p.lineTo(px, py);
    }
    g.setColour(colors::kModBlue);
    g.strokePath(p, juce::PathStrokeType(1.5f));

    // Live indicator dot showing current LFO value
    const float cur = processor_.getTelemetry().lfoValues[static_cast<size_t>(lfoIdx_)].load();
    const float disp = bipolar ? cur : (cur * 2.0f - 1.0f);
    const float dotY = b.getCentreY() - std::clamp(disp, -1.0f, 1.0f) * (b.getHeight() * 0.34f);
    g.setColour(colors::kAmberGlow);
    g.fillEllipse(b.getRight() - 9.0f, dotY - 2.5f, 5.0f, 5.0f);
}

// =============================================================================
EqResponseView::EqResponseView(CircularProcessor& processor)
    : processor_(processor)
{
}

void EqResponseView::paint(juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(colors::kOledBg);
    g.fillRoundedRectangle(b, 3.5f);
    g.setColour(colors::kBevelBorder);
    g.drawRoundedRectangle(b, 3.5f, 1.0f);

    auto& apvts = processor_.getAPVTS();
    dsp::FxChainParams p;
    p.eqBypass = loadParamVal(apvts, "fx.eq.bypass", 1.0f) >= 0.5f;
    p.eqMix = loadParamVal(apvts, "fx.eq.mix", 1.0f);
    p.eqHpHz = loadParamVal(apvts, "fx.eq.hp_hz", 32.0f);
    p.eqLpHz = loadParamVal(apvts, "fx.eq.lp_hz", 18000.0f);
    p.eqLowDb = loadParamVal(apvts, "fx.eq.low_db", 0.0f);
    p.eqMidHz = loadParamVal(apvts, "fx.eq.mid_hz", 900.0f);
    p.eqMidDb = loadParamVal(apvts, "fx.eq.mid_db", 0.0f);
    p.eqHighDb = loadParamVal(apvts, "fx.eq.high_db", 0.0f);

    const double sr = std::max(44100.0, processor_.getAudioEngine().getSampleRate());
    g.setColour(colors::kMutedBrass.withAlpha(0.25f));
    g.drawLine(b.getX() + 3.0f, b.getCentreY(), b.getRight() - 3.0f, b.getCentreY(), 0.8f);

    juce::Path curve;
    const int n = std::max(24, static_cast<int>(b.getWidth()) - 6);
    for (int i = 0; i <= n; ++i)
    {
        const float nx = static_cast<float>(i) / static_cast<float>(n);
        const double f = 20.0 * std::pow(1000.0, static_cast<double>(nx));
        const float mag = dsp::EffectsChain::evaluateEqMagnitudeResponse(p, sr, f);
        const float db = std::clamp(20.0f * std::log10(std::max(mag, 1.0e-3f)), -18.0f, 18.0f);
        const float px = b.getX() + 3.0f + nx * (b.getWidth() - 6.0f);
        const float py = b.getCentreY() - (db / 18.0f) * (b.getHeight() * 0.38f);
        if (i == 0)
            curve.startNewSubPath(px, py);
        else
            curve.lineTo(px, py);
    }

    g.setColour(p.eqBypass ? colors::kMutedBrass.withAlpha(0.45f) : colors::kAmberGlow);
    g.strokePath(curve, juce::PathStrokeType(1.5f));
}

} // namespace circular::ui
