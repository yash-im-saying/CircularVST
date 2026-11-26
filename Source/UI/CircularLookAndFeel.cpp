#include "CircularLookAndFeel.h"

#include <cmath>

namespace circular::ui
{

CircularLookAndFeel::CircularLookAndFeel()
{
    setColour(juce::ResizableWindow::backgroundColourId, colors::kChassisBg);
    setColour(juce::ComboBox::backgroundColourId, colors::kOledBg);
    setColour(juce::ComboBox::textColourId, colors::kIvorySilk);
    setColour(juce::ComboBox::outlineColourId, colors::kBevelBorder);
    setColour(juce::ComboBox::arrowColourId, colors::kAgedBrass);
    setColour(juce::PopupMenu::backgroundColourId, colors::kModuleBayBg);
    setColour(juce::PopupMenu::textColourId, colors::kIvorySilk);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, colors::kAgedBrass.withAlpha(0.28f));
    setColour(juce::PopupMenu::highlightedTextColourId, colors::kAmberGlow);
    setColour(juce::TextEditor::backgroundColourId, colors::kOledBg);
    setColour(juce::TextEditor::textColourId, colors::kIvorySilk);
    setColour(juce::TextEditor::outlineColourId, colors::kBevelBorder);
    setColour(juce::Label::textColourId, colors::kWarmStone);
    setColour(juce::ScrollBar::thumbColourId, colors::kMutedBrass.withAlpha(0.55f));
}

void CircularLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                           int x,
                                           int y,
                                           int width,
                                           int height,
                                           float sliderPosProportional,
                                           float rotaryStartAngle,
                                           float rotaryEndAngle,
                                           juce::Slider& slider)
{
    const float radius = std::min(static_cast<float>(width), static_cast<float>(height)) * 0.44f;
    const float cx = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
    const float cy = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
    const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

    // Outer recessed dial track & tick marks
    const float trackR = radius + 3.0f;
    juce::Path bgArc;
    bgArc.addCentredArc(cx, cy, trackR, trackR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(colors::kOledBg);
    g.strokePath(bgArc, juce::PathStrokeType(3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Brass / Amber active value arc
    const juce::Colour accent = slider.findColour(juce::Slider::rotarySliderFillColourId).getAlpha() > 0
                                    ? slider.findColour(juce::Slider::rotarySliderFillColourId)
                                    : colors::kAmberGlow;
    if (sliderPosProportional > 0.002f)
    {
        juce::Path valArc;
        valArc.addCentredArc(cx, cy, trackR, trackR, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(slider.isEnabled() ? accent : colors::kMutedBrass);
        g.strokePath(valArc, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Precision tick dots (min, center, max)
    for (int t = 0; t <= 10; ++t)
    {
        const float a = rotaryStartAngle + (static_cast<float>(t) / 10.0f) * (rotaryEndAngle - rotaryStartAngle);
        const float tr = trackR + 3.5f;
        const float px = cx + std::sin(a) * tr;
        const float py = cy - std::cos(a) * tr;
        g.setColour((t == 0 || t == 5 || t == 10) ? colors::kWarmStone.withAlpha(0.75f) : colors::kMutedBrass.withAlpha(0.4f));
        g.fillEllipse(px - 0.9f, py - 0.9f, 1.8f, 1.8f);
    }

    // Cast shadow beneath Bakelite cap
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillEllipse(cx - radius + 1.0f, cy - radius + 2.5f, radius * 2.0f, radius * 2.0f);

    // Brushed metallic outer skirt
    juce::ColourGradient skirtGrad(juce::Colour(0xFF3A342E), cx, cy - radius,
                                   juce::Colour(0xFF14110E), cx, cy + radius, false);
    g.setGradientFill(skirtGrad);
    g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

    g.setColour(colors::kAgedBrass.withAlpha(0.48f));
    g.drawEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, 1.1f);

    // Fluted/knurled inner cap
    const float capR = radius * 0.74f;
    juce::ColourGradient capGrad(juce::Colour(0xFF282420), cx - capR * 0.3f, cy - capR * 0.3f,
                                 juce::Colour(0xFF100E0C), cx + capR * 0.5f, cy + capR * 0.5f, true);
    g.setGradientFill(capGrad);
    g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

    // Subtle brass inner ring
    g.setColour(colors::kMutedBrass.withAlpha(0.32f));
    g.drawEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 0.8f);

    // Milled pointer line
    const float pIn = capR * 0.28f;
    const float pOut = radius * 0.90f;
    const float sinA = std::sin(angle);
    const float cosA = std::cos(angle);
    g.setColour(colors::kIvorySilk);
    g.drawLine(cx + sinA * pIn, cy - cosA * pIn, cx + sinA * pOut, cy - cosA * pOut, 2.2f);
}

void CircularLookAndFeel::drawToggleButton(juce::Graphics& g,
                                           juce::ToggleButton& button,
                                           bool shouldDrawButtonAsHighlighted,
                                           bool shouldDrawButtonAsDown)
{
    juce::ignoreUnused(shouldDrawButtonAsDown);
    const auto bounds = button.getLocalBounds().toFloat().reduced(1.5f);
    const bool on = button.getToggleState();

    const bool isBypassSwitch = button.getName().containsIgnoreCase("BYPASS");
    const juce::Colour activeCol = isBypassSwitch ? colors::kOxbloodAccent : colors::kAmberGlow;

    const float ledSize = std::min(12.0f, bounds.getHeight() * 0.58f);
    const auto ledRect = juce::Rectangle<float>(bounds.getX() + 2.0f,
                                                bounds.getCentreY() - ledSize * 0.5f,
                                                ledSize,
                                                ledSize);

    // Hardware LED bezel
    g.setColour(colors::kOledBg);
    g.fillEllipse(ledRect.expanded(1.5f));
    g.setColour(colors::kBevelBorder);
    g.drawEllipse(ledRect.expanded(1.5f), 1.0f);

    if (on)
    {
        g.setColour(activeCol.withAlpha(0.32f));
        g.fillEllipse(ledRect.expanded(3.0f));
        g.setColour(activeCol);
        g.fillEllipse(ledRect);
        g.setColour(juce::Colours::white.withAlpha(0.55f));
        g.fillEllipse(ledRect.reduced(ledSize * 0.30f).translated(-ledSize * 0.12f, -ledSize * 0.12f));
    }
    else
    {
        g.setColour(juce::Colour(0xFF2B2621));
        g.fillEllipse(ledRect);
    }

    g.setColour(shouldDrawButtonAsHighlighted ? colors::kIvorySilk : colors::kWarmStone);
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    const auto textArea = bounds.withTrimmedLeft(ledSize + 7.0f);
    g.drawText(button.getButtonText(), textArea.toNearestInt(), juce::Justification::centredLeft, true);
}

void CircularLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                               juce::Button& button,
                                               const juce::Colour& backgroundColour,
                                               bool shouldDrawButtonAsHighlighted,
                                               bool shouldDrawButtonAsDown)
{
    auto b = button.getLocalBounds().toFloat().reduced(0.8f);
    const bool toggled = button.getToggleState();

    juce::Colour fill = toggled ? colors::kAgedBrass.withAlpha(0.28f)
                                : (backgroundColour.getAlpha() > 0 ? backgroundColour : colors::kModulePanelBg);
    if (shouldDrawButtonAsHighlighted)
        fill = fill.brighter(0.12f);
    if (shouldDrawButtonAsDown)
        fill = fill.darker(0.15f);

    g.setColour(fill);
    g.fillRoundedRectangle(b, 3.5f);

    g.setColour(toggled ? colors::kAmberGlow : (shouldDrawButtonAsHighlighted ? colors::kAgedBrass : colors::kBevelBorder));
    g.drawRoundedRectangle(b, 3.5f, toggled ? 1.4f : 1.0f);
}

void CircularLookAndFeel::drawButtonText(juce::Graphics& g,
                                         juce::TextButton& button,
                                         bool shouldDrawButtonAsHighlighted,
                                         bool shouldDrawButtonAsDown)
{
    juce::ignoreUnused(shouldDrawButtonAsDown);
    const bool toggled = button.getToggleState();
    g.setColour(toggled ? colors::kAmberGlow
                        : (shouldDrawButtonAsHighlighted ? colors::kIvorySilk : colors::kWarmStone));
    g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
    g.drawText(button.getButtonText(), button.getLocalBounds().reduced(4, 1), juce::Justification::centred, true);
}

void CircularLookAndFeel::drawComboBox(juce::Graphics& g,
                                       int width,
                                       int height,
                                       bool,
                                       int,
                                       int,
                                       int,
                                       int,
                                       juce::ComboBox& box)
{
    const auto b = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);
    g.setColour(colors::kOledBg);
    g.fillRoundedRectangle(b, 3.0f);
    g.setColour(box.hasKeyboardFocus(true) ? colors::kAmberGlow : colors::kBevelBorder);
    g.drawRoundedRectangle(b, 3.0f, 1.0f);

    // Small brass drop triangle
    const float ax = static_cast<float>(width) - 12.0f;
    const float ay = static_cast<float>(height) * 0.5f - 1.5f;
    juce::Path arrow;
    arrow.addTriangle(ax - 3.5f, ay, ax + 3.5f, ay, ax, ay + 4.5f);
    g.setColour(colors::kAgedBrass);
    g.fillPath(arrow);
}

void CircularLookAndFeel::drawPopupMenuBackground(juce::Graphics& g, int width, int height)
{
    g.fillAll(colors::kModuleBayBg);
    g.setColour(colors::kAgedBrass.withAlpha(0.55f));
    g.drawRect(0, 0, width, height, 1);
}

void CircularLookAndFeel::paintWalnutSideCheek(juce::Graphics& g, juce::Rectangle<float> bounds, bool rightSide)
{
    juce::ColourGradient woodGrad(
        colors::kWalnutHighlight,
        rightSide ? bounds.getX() : bounds.getRight(),
        bounds.getY(),
        colors::kWalnutDark,
        rightSide ? bounds.getRight() : bounds.getX(),
        bounds.getBottom(),
        false);
    g.setGradientFill(woodGrad);
    g.fillRect(bounds);

    // Subtle procedural grain streaks
    g.setColour(colors::kWalnutDark.withAlpha(0.45f));
    for (int i = 0; i < 14; ++i)
    {
        const float xOff = bounds.getX() + (static_cast<float>(i) * 1.7f);
        if (xOff >= bounds.getRight())
            break;
        juce::Path grain;
        grain.startNewSubPath(xOff, bounds.getY());
        for (float yy = bounds.getY(); yy <= bounds.getBottom(); yy += 38.0f)
        {
            const float wobble = 1.6f * std::sin(yy * 0.025f + static_cast<float>(i));
            grain.lineTo(std::clamp(xOff + wobble, bounds.getX(), bounds.getRight()), yy);
        }
        g.strokePath(grain, juce::PathStrokeType(0.9f));
    }

    // Inner brass seam trim against steel chassis
    g.setColour(colors::kAgedBrass.withAlpha(0.35f));
    const float edgeX = rightSide ? bounds.getX() : (bounds.getRight() - 1.0f);
    g.drawLine(edgeX, bounds.getY(), edgeX, bounds.getBottom(), 1.2f);
}

void CircularLookAndFeel::paintChassisScrew(juce::Graphics& g, float cx, float cy, float r)
{
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillEllipse(cx - r, cy - r + 0.8f, r * 2.0f, r * 2.0f);
    juce::ColourGradient sg(colors::kMutedBrass.brighter(0.25f), cx - r, cy - r,
                            colors::kWalnutDark, cx + r, cy + r, false);
    g.setGradientFill(sg);
    g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
    g.setColour(colors::kOledBg);
    g.drawLine(cx - r * 0.65f, cy - r * 0.25f, cx + r * 0.65f, cy + r * 0.25f, 1.4f);
}

void CircularLookAndFeel::paintModulePanel(juce::Graphics& g,
                                           juce::Rectangle<float> bounds,
                                           const juce::String& title,
                                           juce::Colour accent)
{
    g.setColour(colors::kModuleBayBg);
    g.fillRoundedRectangle(bounds, 5.0f);
    g.setColour(colors::kBevelBorder);
    g.drawRoundedRectangle(bounds, 5.0f, 1.1f);

    if (title.isNotEmpty())
    {
        auto hdr = bounds.withHeight(20.0f);
        g.setColour(colors::kModulePanelBg);
        g.fillRoundedRectangle(hdr, 4.0f);
        g.setColour(accent);
        g.fillRect(hdr.getX() + 6.0f, hdr.getCentreY() - 5.0f, 2.5f, 10.0f);
        g.setColour(colors::kIvorySilk);
        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText(title, hdr.withTrimmedLeft(14.0f).toNearestInt(), juce::Justification::centredLeft, true);
    }
}

} // namespace circular::ui
