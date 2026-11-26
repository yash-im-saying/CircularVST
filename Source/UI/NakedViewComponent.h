#pragma once

#include "../Plugin/CircularProcessor.h"
#include "CircularLookAndFeel.h"
#include "Widgets.h"

#include <array>
#include <juce_gui_extra/juce_gui_extra.h>
#include <memory>

namespace circular::ui
{

/**
 * Hardware Naked / Circuit View panel ("Under the Hood"):
 * - PCB Board Mode: Hyper-realistic multi-layer analog/digital motherboard seated inside
 *   an open dark-gunmetal service bay with extruded heatsinks, radial/WIMA/polystyrene
 *   capacitors, 1% metal-film resistors, socketed DIP VCO/VCF ASICs, fine-pitch LQFP
 *   MCU/DSP chips, ribbon & Molex wiring harnesses, rotating Bourns trimpots, and 64
 *   individual 0603 SMD LEDs driven by lock-free audio telemetry.
 * - Blueprint Schematic Mode: Aspect-fitted dark-slate engineering diagram (#0F1418)
 *   with ANSI op-amp/filter/VCA symbols and live test-point (TP1..TP6) voltage readouts.
 * - Aspect-preserving canonical board viewport ensures 100% of the entire PCB assembly
 *   remains cleanly visible at every editor window size with zero clipping.
 */
class NakedViewComponent final : public juce::Component
{
public:
    enum class DisplayMode
    {
        PcbBoard = 0,
        BlueprintSchematic = 1
    };

    explicit NakedViewComponent(CircularProcessor& processor);

    void setDisplayMode(DisplayMode mode);
    [[nodiscard]] DisplayMode getDisplayMode() const noexcept { return displayMode_; }

    [[nodiscard]] juce::Rectangle<float> getServiceBayBounds() const noexcept;
    [[nodiscard]] juce::AffineTransform computeBoardTransform(juce::Rectangle<float> bayBounds) const noexcept;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void refreshTelemetry();

private:
    void rebuildStaticCacheIfNeeded(juce::Rectangle<float> bayBounds, float pixelScale);
    void paintChassisBay(juce::Graphics& g, juce::Rectangle<float> bayBounds) const;
    void paintStaticPcbBoard(juce::Graphics& g) const;
    void paintDynamicPcbTelemetry(juce::Graphics& g,
                                  const juce::AffineTransform& toView,
                                  juce::Rectangle<float> bayBounds) const;
    void paintStaticSchematic(juce::Graphics& g) const;
    void paintDynamicSchematicTelemetry(juce::Graphics& g, const juce::AffineTransform& toView) const;
    int hitTestZone(juce::Point<float> boardPt) const noexcept;

    CircularProcessor& processor_;
    DisplayMode displayMode_{DisplayMode::PcbBoard};
    float pulsePhase_{0.0f};
    int hoveredZone_{-1};

    juce::Image cachedStaticBoard_;
    int cachedW_{0};
    int cachedH_{0};
    float cachedScale_{0.0f};
    DisplayMode cachedMode_{DisplayMode::PcbBoard};

    juce::TextButton pcbModeBtn_;
    juce::TextButton schematicModeBtn_;
    juce::TextButton resetCalBtn_;

    std::array<std::unique_ptr<HardwareKnob>, 6> trimpots_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NakedViewComponent)
};

} // namespace circular::ui
