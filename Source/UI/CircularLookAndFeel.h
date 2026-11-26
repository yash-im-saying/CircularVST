#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

namespace circular::ui
{

namespace colors
{
inline const juce::Colour kChassisBg{0xFF151311};
inline const juce::Colour kModuleBayBg{0xFF1D1A17};
inline const juce::Colour kModulePanelBg{0xFF231F1B};
inline const juce::Colour kOledBg{0xFF0E0D0C};
inline const juce::Colour kBevelBorder{0xFF342E28};

inline const juce::Colour kWalnutDark{0xFF2B190E};
inline const juce::Colour kWalnutBase{0xFF4A2E1B};
inline const juce::Colour kWalnutHighlight{0xFF6B442A};

inline const juce::Colour kIvorySilk{0xFFF0E8CF};
inline const juce::Colour kWarmStone{0xFFB5AA93};
inline const juce::Colour kMutedBrass{0xFF8C7E6A};
inline const juce::Colour kAmberGlow{0xFFFFB028};
inline const juce::Colour kAgedBrass{0xFFC88A24};
inline const juce::Colour kOxbloodAccent{0xFFC84B31};
inline const juce::Colour kEmeraldLed{0xFF3E9C66};
inline const juce::Colour kModBlue{0xFF4D94C4};

inline const juce::Colour kPcbPine{0xFF13261E};
inline const juce::Colour kPcbTrace{0xFFB87836};
inline const juce::Colour kPcbSilk{0xFFD8D0BC};
inline const juce::Colour kSchematicBg{0xFF0F1418};
} // namespace colors

/**
 * Vintage Walnut & Brass Console hardware LookAndFeel rendered natively via JUCE 8 Direct2D.
 */
class CircularLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    CircularLookAndFeel();

    void drawRotarySlider(juce::Graphics& g,
                          int x,
                          int y,
                          int width,
                          int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override;

    void drawToggleButton(juce::Graphics& g,
                          juce::ToggleButton& button,
                          bool shouldDrawButtonAsHighlighted,
                          bool shouldDrawButtonAsDown) override;

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

    void drawButtonText(juce::Graphics& g,
                        juce::TextButton& button,
                        bool shouldDrawButtonAsHighlighted,
                        bool shouldDrawButtonAsDown) override;

    void drawComboBox(juce::Graphics& g,
                      int width,
                      int height,
                      bool isButtonDown,
                      int buttonX,
                      int buttonY,
                      int buttonW,
                      int buttonH,
                      juce::ComboBox& box) override;

    void drawPopupMenuBackground(juce::Graphics& g, int width, int height) override;

    static void paintWalnutSideCheek(juce::Graphics& g, juce::Rectangle<float> bounds, bool rightSide);
    static void paintChassisScrew(juce::Graphics& g, float cx, float cy, float radius = 5.5f);
    static void paintModulePanel(juce::Graphics& g,
                                 juce::Rectangle<float> bounds,
                                 const juce::String& title,
                                 juce::Colour accent = colors::kAgedBrass);
};

} // namespace circular::ui
