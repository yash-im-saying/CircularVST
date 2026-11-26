#pragma once

#include "../Plugin/CircularProcessor.h"
#include "CircularLookAndFeel.h"

#include <juce_gui_extra/juce_gui_extra.h>
#include <vector>

namespace circular::ui
{

/**
 * Tab 3: Inheritance-Based Modular Wire Patchbay.
 * Implements visual Audio vs CV jack groups, 3-state Input Inheritance badges
 * (InheritDefault, Custom, Disconnected), catenary cable physics with hover focus,
 * zero-delay cycle / type-mismatch alert banner, zoom/pan, and one-click reset.
 */
class PatchbayTab final : public juce::Component
{
public:
    explicit PatchbayTab(CircularProcessor& processor);

    void paint(juce::Graphics& g) override;
    void resized() override;

    void mouseMove(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

private:
    struct JackSpec
    {
        bool isOutput{false};
        PortType type{PortType::Audio};
        int enumId{0};
        juce::String label;
        juce::Point<float> logicalPos;
    };

    void buildJackLayout();
    [[nodiscard]] juce::Point<float> toScreen(juce::Point<float> logical) const noexcept;
    [[nodiscard]] juce::Point<float> toLogical(juce::Point<float> screen) const noexcept;
    [[nodiscard]] int hitTestJack(juce::Point<float> screenPos) const noexcept;
    void showJackContextMenu(int jackIndex);
    void drawCatenary(juce::Graphics& g,
                      juce::Point<float> a,
                      juce::Point<float> b,
                      juce::Colour col,
                      float thickness,
                      float alpha,
                      bool dashed) const;

    CircularProcessor& processor_;
    std::vector<JackSpec> jacks_;

    float zoom_{1.0f};
    juce::Point<float> panOffset_{0.0f, 0.0f};
    bool isPanning_{false};
    juce::Point<float> lastPanMouse_;

    int hoveredJackIdx_{-1};
    int draggingFromJackIdx_{-1};
    juce::Point<float> dragCurrentScreenPos_;

    juce::String alertBannerText_;
    double alertExpireTimeSec_{0.0};

    juce::TextButton resetAllBtn_;
    juce::TextButton zoomInBtn_;
    juce::TextButton zoomOutBtn_;
    juce::TextButton resetViewBtn_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PatchbayTab)
};

} // namespace circular::ui
