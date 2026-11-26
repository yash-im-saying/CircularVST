#include "NakedViewComponent.h"
#include "../Core/ParameterInterface.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>

namespace circular::ui
{

namespace
{

constexpr float kCanvasW = 1220.0f;
constexpr float kCanvasH = 540.0f;
const juce::Rectangle<float> kPcbRect{48.0f, 34.0f, 1124.0f, 472.0f};

struct ZoneInfo
{
    juce::Rectangle<float> bounds;
    const char* name;
    const char* detail;
};

const std::array<ZoneInfo, 6> kBoardZones{{
    {{62.0f, 64.0f, 146.0f, 412.0f}, "PSU & REGULATION", "+15V / -15V / +5V Linear Rails + 4400uF Bulk Filter"},
    {{218.0f, 64.0f, 274.0f, 214.0f}, "VCO / WT CORE", "3x Analog CEM3340 VCOs + 2048-Sample Mipmap Engine"},
    {{502.0f, 64.0f, 318.0f, 214.0f}, "6x VCF MATRIX", "Dual Series ZDF SVF & 24dB Ladder Per Oscillator"},
    {{830.0f, 64.0f, 326.0f, 214.0f}, "SUM & MASTER FX", "Class-A Discrete Sum + 8-Slot Stereo FX + Bit/SR"},
    {{218.0f, 288.0f, 464.0f, 198.0f}, "MCU / ENV / CAL", "6x ADSR + 4x Poly LFO + 16-Bit DAC + VR1-VR6 Trimpots"},
    {{692.0f, 288.0f, 464.0f, 198.0f}, "64-VOICE LED ARRAY", "Real-Time Polyphonic Allocation & Steal Telemetry"}
}};

void strokeChamferTrace(juce::Graphics& g,
                        std::initializer_list<juce::Point<float>> pts,
                        float width,
                        juce::Colour col)
{
    if (pts.size() < 2)
        return;
    juce::Path p;
    auto it = pts.begin();
    p.startNewSubPath(*it++);
    while (it != pts.end())
        p.lineTo(*it++);
    g.setColour(col);
    g.strokePath(p, juce::PathStrokeType(width, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));
}

void drawVia(juce::Graphics& g, float cx, float cy, float outerR = 3.1f)
{
    g.setColour(juce::Colour(0xFFC89B42));
    g.fillEllipse(cx - outerR, cy - outerR, outerR * 2.0f, outerR * 2.0f);
    g.setColour(juce::Colour(0xFF0A1410));
    const float holeR = outerR * 0.44f;
    g.fillEllipse(cx - holeR, cy - holeR, holeR * 2.0f, holeR * 2.0f);
}

void drawSilkFiducial(juce::Graphics& g, float cx, float cy)
{
    g.setColour(juce::Colour(0xFFD8D0BC).withAlpha(0.5f));
    g.drawEllipse(cx - 5.5f, cy - 5.5f, 11.0f, 11.0f, 0.8f);
    g.setColour(juce::Colour(0xFFD4A446));
    g.fillEllipse(cx - 2.3f, cy - 2.3f, 4.6f, 4.6f);
}

void drawStandoffScrew(juce::Graphics& g, float cx, float cy)
{
    // Exposed ENIG gold pad + thermal relief radial stitch vias
    g.setColour(juce::Colour(0xFFBE8D34));
    g.fillEllipse(cx - 12.0f, cy - 12.0f, 24.0f, 24.0f);
    g.setColour(juce::Colour(0xFF10221A));
    g.drawEllipse(cx - 10.6f, cy - 10.6f, 21.2f, 21.2f, 0.8f);

    for (int k = 0; k < 8; ++k)
    {
        const float ang = static_cast<float>(k) * (3.14159265f * 0.25f);
        drawVia(g, cx + std::cos(ang) * 9.5f, cy + std::sin(ang) * 9.5f, 1.8f);
    }

    // Screw head cast shadow
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillEllipse(cx - 6.8f + 1.4f, cy - 6.8f + 1.8f, 13.6f, 13.6f);

    // Nickel-plated pan-head machine screw
    juce::ColourGradient metal(juce::Colour(0xFFE8E6DF), cx - 5.0f, cy - 5.0f,
                               juce::Colour(0xFF494844), cx + 6.0f, cy + 6.0f, false);
    g.setGradientFill(metal);
    g.fillEllipse(cx - 6.8f, cy - 6.8f, 13.6f, 13.6f);
    g.setColour(juce::Colour(0xFF2B2A28));
    g.drawEllipse(cx - 6.8f, cy - 6.8f, 13.6f, 13.6f, 0.9f);

    // Phillips cross recess
    g.setColour(juce::Colour(0xFF1F1E1C));
    g.drawLine(cx - 3.8f, cy - 1.4f, cx + 3.8f, cy + 1.4f, 1.8f);
    g.drawLine(cx - 1.4f, cy + 3.8f, cx + 1.4f, cy - 3.8f, 1.8f);
}

void drawRibbonHeader(juce::Graphics& g,
                      juce::Rectangle<float> hdrRect,
                      float chassisTargetY,
                      int numConductorStripes,
                      const juce::String& designator,
                      bool hasRedStripe)
{
    // Draw ribbon cable draping from header up toward chassis slot
    const float cableX = hdrRect.getX() + 6.0f;
    const float cableW = hdrRect.getWidth() - 12.0f;
    const float topY = chassisTargetY;
    const float botY = hdrRect.getY() + 3.0f;

    // Chassis slot opening shadow
    g.setColour(juce::Colour(0xFF050504));
    g.fillRoundedRectangle(cableX - 5.0f, topY - 4.0f, cableW + 10.0f, 8.0f, 3.0f);

    // Ribbon shadow onto PCB
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillRect(cableX + 3.0f, topY + 2.0f, cableW, botY - topY);

    // Ribbon body with subtle cylindrical curve shade
    juce::ColourGradient ribGrad(juce::Colour(0xFF7B7F82), cableX, topY,
                                 juce::Colour(0xFF53575A), cableX, botY, false);
    ribGrad.addColour(0.45, juce::Colour(0xFF91969A));
    g.setGradientFill(ribGrad);
    g.fillRect(cableX, topY, cableW, botY - topY);

    const float step = cableW / static_cast<float>(numConductorStripes);
    for (int i = 0; i < numConductorStripes; ++i)
    {
        const float sx = cableX + static_cast<float>(i) * step;
        if (hasRedStripe && i == 0)
        {
            g.setColour(juce::Colour(0xFFB73A2C));
            g.fillRect(sx, topY, std::max(1.8f, step * 0.85f), botY - topY);
        }
        g.setColour(juce::Colours::black.withAlpha(0.28f));
        g.drawLine(sx, topY, sx, botY, 0.7f);
    }

    // Black IDC shrouded box header on PCB
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.fillRoundedRectangle(hdrRect.translated(2.0f, 2.5f), 2.5f);
    g.setColour(juce::Colour(0xFF1A1A19));
    g.fillRoundedRectangle(hdrRect, 2.0f);
    g.setColour(juce::Colour(0xFF3E3D3A));
    g.drawRoundedRectangle(hdrRect, 2.0f, 1.0f);
    // Latching plastic ears
    g.setColour(juce::Colour(0xFF282725));
    g.fillRect(hdrRect.getX() - 4.0f, hdrRect.getY() + 3.0f, 4.0f, hdrRect.getHeight() - 6.0f);
    g.fillRect(hdrRect.getRight(), hdrRect.getY() + 3.0f, 4.0f, hdrRect.getHeight() - 6.0f);

    g.setColour(colors::kPcbSilk.withAlpha(0.9f));
    g.setFont(juce::FontOptions(8.5f, juce::Font::bold));
    g.drawText(designator, hdrRect.translated(0.0f, hdrRect.getHeight() + 1.0f).withHeight(11.0f).toNearestInt(),
               juce::Justification::centred, false);
}

void drawWireLoom(juce::Graphics& g,
                  juce::Rectangle<float> molexRect,
                  bool fromLeftEdge,
                  const juce::String& label,
                  std::initializer_list<juce::Colour> wireCols)
{
    const int n = static_cast<int>(wireCols.size());
    int idx = 0;
    const float edgeX = fromLeftEdge ? 4.0f : kCanvasW - 4.0f;

    // Chassis grommet
    const float gromX = fromLeftEdge ? 0.0f : kCanvasW - 14.0f;
    g.setColour(juce::Colour(0xFF0A0A09));
    g.fillRoundedRectangle(gromX, molexRect.getY() + 4.0f, 14.0f, molexRect.getHeight() - 8.0f, 3.0f);

    for (auto col : wireCols)
    {
        const float t = (static_cast<float>(idx) + 0.5f) / static_cast<float>(n);
        const float yConn = molexRect.getY() + 5.0f + t * (molexRect.getHeight() - 10.0f);
        const float yGrom = molexRect.getCentreY() + (t - 0.5f) * (molexRect.getHeight() * 0.48f);
        const float startX = fromLeftEdge ? molexRect.getX() + 2.0f : molexRect.getRight() - 2.0f;

        juce::Path wp;
        wp.startNewSubPath(startX, yConn);
        const float midX = 0.5f * (startX + edgeX);
        wp.cubicTo(midX, yConn, midX, yGrom, edgeX, yGrom);

        // Wire shadow
        g.setColour(juce::Colours::black.withAlpha(0.45f));
        g.strokePath(wp, juce::PathStrokeType(4.2f), juce::AffineTransform::translation(0.0f, 2.0f));
        // Wire jacket
        g.setColour(col);
        g.strokePath(wp, juce::PathStrokeType(3.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        // Specular highlight
        g.setColour(juce::Colours::white.withAlpha(0.24f));
        g.strokePath(wp, juce::PathStrokeType(0.9f), juce::AffineTransform::translation(0.0f, -0.7f));
        ++idx;
    }

    // White/ivory nylon Molex housing
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillRoundedRectangle(molexRect.translated(2.0f, 2.5f), 2.5f);
    juce::ColourGradient nylon(juce::Colour(0xFFE7DFCB), molexRect.getX(), molexRect.getY(),
                               juce::Colour(0xFFAFA68E), molexRect.getRight(), molexRect.getBottom(), false);
    g.setGradientFill(nylon);
    g.fillRoundedRectangle(molexRect, 2.0f);
    g.setColour(juce::Colour(0xFF4F4A3E));
    g.drawRoundedRectangle(molexRect, 2.0f, 1.0f);

    // Brass connector pins visible inside
    for (int p = 0; p < n; ++p)
    {
        const float py = molexRect.getY() + 5.0f + ((static_cast<float>(p) + 0.5f) / static_cast<float>(n)) * (molexRect.getHeight() - 10.0f);
        g.setColour(juce::Colour(0xFFD6A445));
        g.fillEllipse(molexRect.getCentreX() - 1.8f, py - 1.8f, 3.6f, 3.6f);
    }

    g.setColour(colors::kPcbSilk.withAlpha(0.88f));
    g.setFont(juce::FontOptions(8.0f, juce::Font::bold));
    g.drawText(label, molexRect.translated(fromLeftEdge ? 14.0f : -36.0f, molexRect.getHeight() + 2.0f).withWidth(46.0f).withHeight(10.0f).toNearestInt(),
               juce::Justification::centred, false);
}

void drawRealisticDipIc(juce::Graphics& g,
                        juce::Rectangle<float> r,
                        const juce::String& chipName,
                        const juce::String& subLabel,
                        int pinsPerSide,
                        bool socketed)
{
    // Cast drop shadow on solder mask
    g.setColour(juce::Colours::black.withAlpha(0.52f));
    g.fillRoundedRectangle(r.expanded(socketed ? 4.0f : 1.0f).translated(2.2f, 3.0f), 3.0f);

    // Solder pads & tinned metallic DIP legs
    const float pinStep = r.getWidth() / static_cast<float>(pinsPerSide + 1);
    for (int i = 1; i <= pinsPerSide; ++i)
    {
        const float px = r.getX() + pinStep * static_cast<float>(i);
        // Oval copper/silver solder pad on PCB
        g.setColour(juce::Colour(0xFFBDB9AE));
        g.fillRoundedRectangle(px - 2.6f, r.getY() - 8.5f, 5.2f, 5.5f, 2.0f);
        g.fillRoundedRectangle(px - 2.6f, r.getBottom() + 3.0f, 5.2f, 5.5f, 2.0f);
        // Specular pin neck
        g.setColour(juce::Colour(0xFFE4E2DC));
        g.fillRect(px - 1.5f, r.getY() - 6.5f, 3.0f, 6.5f);
        g.fillRect(px - 1.5f, r.getBottom(), 3.0f, 6.5f);
    }

    if (socketed)
    {
        const auto sock = r.expanded(3.0f, 2.5f);
        g.setColour(juce::Colour(0xFF10100F));
        g.fillRoundedRectangle(sock, 2.0f);
        g.setColour(juce::Colour(0xFF34322E));
        g.drawRoundedRectangle(sock, 2.0f, 0.9f);
    }

    // Molded matte epoxy IC package with directional studio highlight
    juce::ColourGradient bodyGrad(juce::Colour(0xFF282826), r.getX(), r.getY(),
                                  juce::Colour(0xFF131312), r.getRight(), r.getBottom(), false);
    g.setGradientFill(bodyGrad);
    g.fillRoundedRectangle(r, 2.2f);
    g.setColour(juce::Colour(0xFF41403C));
    g.drawRoundedRectangle(r, 2.2f, 0.9f);

    // Top beveled highlight line
    g.setColour(juce::Colours::white.withAlpha(0.10f));
    g.drawLine(r.getX() + 3.0f, r.getY() + 1.3f, r.getRight() - 3.0f, r.getY() + 1.3f, 1.0f);

    // Circular mold ejector marks & Pin-1 notch
    g.setColour(juce::Colour(0xFF0B0B0A));
    g.fillEllipse(r.getX() - 4.0f, r.getCentreY() - 4.5f, 8.0f, 9.0f);
    g.setColour(juce::Colour(0xFF2E2E2B));
    g.drawEllipse(r.getX() + 7.0f, r.getCentreY() - 3.5f, 7.0f, 7.0f, 0.8f);
    g.drawEllipse(r.getRight() - 14.0f, r.getCentreY() - 3.5f, 7.0f, 7.0f, 0.8f);
    // Pin-1 laser dot
    g.setColour(juce::Colour(0xFFD2CBB8).withAlpha(0.75f));
    g.fillEllipse(r.getX() + 5.0f, r.getBottom() - 8.0f, 3.0f, 3.0f);

    // Laser-etched package marking
    g.setColour(juce::Colour(0xFFC5BFA9));
    g.setFont(juce::FontOptions(8.5f, juce::Font::bold));
    g.drawText(chipName, r.reduced(4.0f, 3.0f).removeFromTop(14.0f).toNearestInt(), juce::Justification::centred, false);
    g.setColour(juce::Colour(0xFF8C8675));
    g.setFont(juce::FontOptions(7.4f));
    g.drawText(subLabel, r.reduced(4.0f, 3.0f).removeFromBottom(13.0f).toNearestInt(), juce::Justification::centred, false);
}

void drawRealisticLqfp(juce::Graphics& g,
                       juce::Rectangle<float> r,
                       const juce::String& partId,
                       const juce::String& sub,
                       int pinsPerEdge)
{
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillRoundedRectangle(r.expanded(4.0f).translated(2.5f, 3.2f), 3.0f);

    // 4-sided fine-pitch gull-wing metallic pins + solder pads
    const float spanW = r.getWidth() - 10.0f;
    const float spanH = r.getHeight() - 10.0f;
    for (int i = 0; i < pinsPerEdge; ++i)
    {
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(pinsPerEdge);
        const float px = r.getX() + 5.0f + t * spanW;
        const float py = r.getY() + 5.0f + t * spanH;

        g.setColour(juce::Colour(0xFFC4C0B6));
        g.fillRect(px - 0.9f, r.getY() - 5.5f, 1.8f, 5.5f);
        g.fillRect(px - 0.9f, r.getBottom(), 1.8f, 5.5f);
        g.fillRect(r.getX() - 5.5f, py - 0.9f, 5.5f, 1.8f);
        g.fillRect(r.getRight(), py - 0.9f, 5.5f, 1.8f);
    }

    juce::ColourGradient ep(juce::Colour(0xFF2A2927), r.getX(), r.getY(),
                            juce::Colour(0xFF141413), r.getRight(), r.getBottom(), false);
    g.setGradientFill(ep);
    g.fillRoundedRectangle(r, 2.0f);
    g.setColour(juce::Colour(0xFF474540));
    g.drawRoundedRectangle(r, 2.0f, 1.0f);

    // Molded bevel inner recess
    g.setColour(juce::Colours::white.withAlpha(0.06f));
    g.drawRoundedRectangle(r.reduced(5.0f), 1.0f, 0.8f);

    // Pin-1 dimple
    g.setColour(juce::Colour(0xFF0D0D0C));
    g.fillEllipse(r.getX() + 6.5f, r.getY() + 6.5f, 5.5f, 5.5f);
    g.setColour(juce::Colour(0xFFD5CEBB).withAlpha(0.65f));
    g.drawEllipse(r.getX() + 6.5f, r.getY() + 6.5f, 5.5f, 5.5f, 0.7f);

    g.setColour(juce::Colour(0xFFCEC7B4));
    g.setFont(juce::FontOptions(8.6f, juce::Font::bold));
    g.drawText(partId, r.reduced(3.0f).withHeight(14.0f).translated(0.0f, r.getHeight() * 0.25f).toNearestInt(),
               juce::Justification::centred, false);
    g.setColour(juce::Colour(0xFF8E8878));
    g.setFont(juce::FontOptions(7.5f));
    g.drawText(sub, r.reduced(3.0f).withHeight(12.0f).translated(0.0f, r.getHeight() * 0.48f).toNearestInt(),
               juce::Justification::centred, false);
}

void drawElectrolyticCap(juce::Graphics& g,
                         float cx,
                         float cy,
                         float r,
                         juce::Colour sleeveCol,
                         const juce::String& label,
                         bool goldTop = false)
{
    // Cast shadow onto PCB
    g.setColour(juce::Colours::black.withAlpha(0.58f));
    g.fillEllipse(cx - r + 2.5f, cy - r + 3.2f, r * 2.0f, r * 2.0f);

    // Outer plastic sleeve rim
    g.setColour(sleeveCol);
    g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);

    // Negative polarity crescent stripe on right side
    g.setColour(goldTop ? juce::Colour(0xFF191815) : juce::Colour(0xFFDAD5C7));
    juce::Path stripe;
    stripe.addPieSegment(cx - r, cy - r, r * 2.0f, r * 2.0f, 1.15f, 2.05f, 0.65f);
    g.fillPath(stripe);

    // Recessed brushed aluminum top can
    const float topR = r * 0.76f;
    juce::ColourGradient aluGrad(goldTop ? juce::Colour(0xFFE7C772) : juce::Colour(0xFFDFDEDA),
                                 cx - topR * 0.6f, cy - topR * 0.6f,
                                 goldTop ? juce::Colour(0xFF8C6B28) : juce::Colour(0xFF7D7E7B),
                                 cx + topR * 0.7f, cy + topR * 0.7f, false);
    g.setGradientFill(aluGrad);
    g.fillEllipse(cx - topR, cy - topR, topR * 2.0f, topR * 2.0f);

    // K-vent / Cross safety scoring lines
    g.setColour(juce::Colours::black.withAlpha(0.32f));
    const float sc = topR * 0.68f;
    g.drawLine(cx - sc, cy, cx + sc, cy, 1.0f);
    g.drawLine(cx, cy - sc, cx, cy + sc, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.45f));
    g.drawEllipse(cx - topR, cy - topR, topR * 2.0f, topR * 2.0f, 0.7f);

    g.setColour(colors::kPcbSilk.withAlpha(0.88f));
    g.setFont(juce::FontOptions(7.4f, juce::Font::bold));
    g.drawText(label, static_cast<int>(cx - 28.0f), static_cast<int>(cy + r + 1.5f), 56, 10, juce::Justification::centred, false);
}

void drawWimaFilmCap(juce::Graphics& g,
                     float cx,
                     float cy,
                     float w,
                     float h,
                     juce::Colour bodyCol,
                     const juce::String& valueTxt,
                     const juce::String& desig)
{
    const juce::Rectangle<float> r(cx - w * 0.5f, cy - h * 0.5f, w, h);
    g.setColour(juce::Colours::black.withAlpha(0.50f));
    g.fillRoundedRectangle(r.translated(1.8f, 2.4f), 1.5f);

    // Leads + pads
    g.setColour(juce::Colour(0xFFC5C0B4));
    g.fillEllipse(r.getX() + 3.0f, r.getCentreY() - 2.0f, 4.0f, 4.0f);
    g.fillEllipse(r.getRight() - 7.0f, r.getCentreY() - 2.0f, 4.0f, 4.0f);

    juce::ColourGradient boxGrad(bodyCol.brighter(0.22f), r.getX(), r.getY(),
                                 bodyCol.darker(0.25f), r.getRight(), r.getBottom(), false);
    g.setGradientFill(boxGrad);
    g.fillRoundedRectangle(r, 1.4f);
    g.setColour(bodyCol.brighter(0.45f).withAlpha(0.6f));
    g.drawLine(r.getX() + 1.5f, r.getY() + 1.0f, r.getRight() - 1.5f, r.getY() + 1.0f, 0.9f);
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.drawRoundedRectangle(r, 1.4f, 0.8f);

    g.setColour(juce::Colours::white.withAlpha(0.88f));
    g.setFont(juce::FontOptions(6.8f, juce::Font::bold));
    g.drawText(valueTxt, r.toNearestInt(), juce::Justification::centred, false);

    g.setColour(colors::kPcbSilk.withAlpha(0.85f));
    g.setFont(juce::FontOptions(7.2f));
    g.drawText(desig, static_cast<int>(cx - 24.0f), static_cast<int>(r.getBottom() + 1.0f), 48, 10, juce::Justification::centred, false);
}

void drawMetalFilmResistor(juce::Graphics& g,
                           float cx,
                           float cy,
                           bool vertical,
                           bool blueBody,
                           const juce::String& desig)
{
    const float bodyLen = 19.0f;
    const float bodyThick = 7.4f;

    // Leads + silver solder fillets
    g.setColour(juce::Colour(0xFFCCC8BE));
    if (vertical)
    {
        g.fillEllipse(cx - 2.4f, cy - 16.5f, 4.8f, 4.8f);
        g.fillEllipse(cx - 2.4f, cy + 11.7f, 4.8f, 4.8f);
        g.drawLine(cx, cy - 14.0f, cx, cy + 14.0f, 1.6f);
    }
    else
    {
        g.fillEllipse(cx - 16.5f, cy - 2.4f, 4.8f, 4.8f);
        g.fillEllipse(cx + 11.7f, cy - 2.4f, 4.8f, 4.8f);
        g.drawLine(cx - 14.0f, cy, cx + 14.0f, cy, 1.6f);
    }

    const juce::Rectangle<float> br = vertical
                                          ? juce::Rectangle<float>(cx - bodyThick * 0.5f, cy - bodyLen * 0.5f, bodyThick, bodyLen)
                                          : juce::Rectangle<float>(cx - bodyLen * 0.5f, cy - bodyThick * 0.5f, bodyLen, bodyThick);

    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillRoundedRectangle(br.translated(1.4f, 1.8f), 2.8f);

    const juce::Colour base = blueBody ? juce::Colour(0xFF2B6B8F) : juce::Colour(0xFFC09C6B);
    juce::ColourGradient resGrad(base.brighter(0.28f), br.getX(), br.getY(),
                                 base.darker(0.32f), vertical ? br.getRight() : br.getX(), vertical ? br.getY() : br.getBottom(), false);
    g.setGradientFill(resGrad);
    g.fillRoundedRectangle(br, 2.8f);

    // 4 precision color bands
    const std::array<juce::Colour, 4> bands{
        juce::Colour(0xFF8C3623), juce::Colour(0xFF1D1D1C), juce::Colour(0xFFC43B27), juce::Colour(0xFFD4A23E)
    };
    const std::array<float, 4> offsets{-5.5f, -2.0f, 1.5f, 5.5f};
    for (int i = 0; i < 4; ++i)
    {
        g.setColour(bands[static_cast<size_t>(i)]);
        if (vertical)
            g.fillRect(br.getX() + 0.4f, cy + offsets[static_cast<size_t>(i)] - 0.8f, br.getWidth() - 0.8f, 1.7f);
        else
            g.fillRect(cx + offsets[static_cast<size_t>(i)] - 0.8f, br.getY() + 0.4f, 1.7f, br.getHeight() - 0.8f);
    }

    // Specular glaze streak
    g.setColour(juce::Colours::white.withAlpha(0.26f));
    if (vertical)
        g.drawLine(br.getX() + 1.8f, br.getY() + 2.0f, br.getX() + 1.8f, br.getBottom() - 2.0f, 1.0f);
    else
        g.drawLine(br.getX() + 2.0f, br.getY() + 1.7f, br.getRight() - 2.0f, br.getY() + 1.7f, 1.0f);

    g.setColour(colors::kPcbSilk.withAlpha(0.84f));
    g.setFont(juce::FontOptions(7.0f));
    if (vertical)
        g.drawText(desig, static_cast<int>(br.getRight() + 2.0f), static_cast<int>(cy - 5.0f), 34, 10, juce::Justification::centredLeft, false);
    else
        g.drawText(desig, static_cast<int>(cx - 22.0f), static_cast<int>(br.getBottom() + 1.0f), 44, 10, juce::Justification::centred, false);
}

void drawPolystyreneCap(juce::Graphics& g, float cx, float cy, const juce::String& desig)
{
    g.setColour(juce::Colour(0xFFC9C5BA));
    g.drawLine(cx - 14.0f, cy, cx + 14.0f, cy, 1.4f);
    const juce::Rectangle<float> r(cx - 9.0f, cy - 4.0f, 18.0f, 8.0f);
    g.setColour(juce::Colours::black.withAlpha(0.4f));
    g.fillRoundedRectangle(r.translated(1.2f, 1.6f), 2.0f);
    // Foil core + glossy translucent shell
    juce::ColourGradient foil(juce::Colour(0xFFDAD9D4), r.getX(), r.getY(),
                              juce::Colour(0xFF7B7C78), r.getX(), r.getBottom(), false);
    g.setGradientFill(foil);
    g.fillRoundedRectangle(r, 2.0f);
    g.setColour(juce::Colours::white.withAlpha(0.45f));
    g.drawRoundedRectangle(r.expanded(0.6f), 2.2f, 0.9f);
    g.setColour(colors::kPcbSilk.withAlpha(0.82f));
    g.setFont(juce::FontOptions(6.8f));
    g.drawText(desig, static_cast<int>(cx - 22.0f), static_cast<int>(cy + 5.0f), 44, 9, juce::Justification::centred, false);
}

void drawSmdPassivesRow(juce::Graphics& g, float startX, float y, int count, float spacing, bool ceramicCap)
{
    for (int i = 0; i < count; ++i)
    {
        const float x = startX + static_cast<float>(i) * spacing;
        const juce::Rectangle<float> r(x - 4.5f, y - 2.4f, 9.0f, 4.8f);
        g.setColour(juce::Colour(0xFFC7C4BA));
        g.fillRect(r.expanded(1.2f, 0.0f));
        g.setColour(ceramicCap ? juce::Colour(0xFFB38B59) : juce::Colour(0xFF1A1918));
        g.fillRect(r.reduced(1.9f, 0.0f));
    }
}

void drawCrystalCan(juce::Graphics& g, float cx, float cy, const juce::String& mhzLabel)
{
    const juce::Rectangle<float> r(cx - 13.0f, cy - 6.5f, 26.0f, 13.0f);
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.fillRoundedRectangle(r.translated(1.5f, 2.0f), 6.0f);

    juce::ColourGradient steel(juce::Colour(0xFFECEBE6), r.getX(), r.getY(),
                               juce::Colour(0xFF7B7C79), r.getX(), r.getBottom(), false);
    steel.addColour(0.35, juce::Colour(0xFFC8C8C2));
    g.setGradientFill(steel);
    g.fillRoundedRectangle(r, 6.0f);
    g.setColour(juce::Colour(0xFF4C4D4A));
    g.drawRoundedRectangle(r, 6.0f, 0.9f);

    g.setColour(juce::Colour(0xFF2A2A28));
    g.setFont(juce::FontOptions(6.5f, juce::Font::bold));
    g.drawText(mhzLabel, r.toNearestInt(), juce::Justification::centred, false);
}

void drawToroidInductor(juce::Graphics& g, float cx, float cy, float r, const juce::String& desig)
{
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillEllipse(cx - r + 2.0f, cy - r + 2.5f, r * 2.0f, r * 2.0f);

    // Dark ferrite core ring
    g.setColour(juce::Colour(0xFF262624));
    g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);

    // Enamel copper windings radially
    for (int k = 0; k < 16; ++k)
    {
        const float a = static_cast<float>(k) * (3.14159265f * 2.0f / 16.0f);
        const float x1 = cx + std::cos(a) * (r * 0.44f);
        const float y1 = cy + std::sin(a) * (r * 0.44f);
        const float x2 = cx + std::cos(a) * (r * 0.98f);
        const float y2 = cy + std::sin(a) * (r * 0.98f);
        g.setColour(juce::Colour(0xFFC56B2B));
        g.drawLine(x1, y1, x2, y2, 2.1f);
        g.setColour(juce::Colour(0xFFEEA35C).withAlpha(0.55f));
        g.drawLine(x1, y1, x2, y2, 0.7f);
    }

    // Center hole revealing dark solder mask
    g.setColour(juce::Colour(0xFF102019));
    g.fillEllipse(cx - r * 0.42f, cy - r * 0.42f, r * 0.84f, r * 0.84f);

    g.setColour(colors::kPcbSilk.withAlpha(0.85f));
    g.setFont(juce::FontOptions(7.2f));
    g.drawText(desig, static_cast<int>(cx - 18.0f), static_cast<int>(cy + r + 1.0f), 36, 10, juce::Justification::centred, false);
}

void drawTo5TransistorCan(juce::Graphics& g, float cx, float cy, const juce::String& desig)
{
    const float r = 7.2f;
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.fillEllipse(cx - r + 1.4f, cy - r + 1.8f, r * 2.0f, r * 2.0f);
    juce::ColourGradient can(juce::Colour(0xFFECEBE4), cx - 4.0f, cy - 4.0f,
                             juce::Colour(0xFF6A6A66), cx + 5.0f, cy + 5.0f, false);
    g.setGradientFill(can);
    g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
    g.setColour(juce::Colour(0xFF3A3A38));
    g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 0.8f);
    g.setColour(colors::kPcbSilk.withAlpha(0.82f));
    g.setFont(juce::FontOptions(6.6f));
    g.drawText(desig, static_cast<int>(cx - 14.0f), static_cast<int>(cy + r + 1.0f), 28, 9, juce::Justification::centred, false);
}

void drawPowerHeatsinkAndRegulators(juce::Graphics& g, juce::Rectangle<float> hsRect)
{
    // Extruded black anodized finned aluminum heatsink
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillRoundedRectangle(hsRect.translated(2.5f, 3.5f), 2.5f);

    g.setColour(juce::Colour(0xFF171716));
    g.fillRoundedRectangle(hsRect, 2.0f);

    const int fins = 11;
    const float finW = hsRect.getWidth() / static_cast<float>(fins);
    for (int f = 0; f < fins; ++f)
    {
        const float fx = hsRect.getX() + static_cast<float>(f) * finW;
        g.setColour(juce::Colour(0xFF2B2B29));
        g.fillRect(fx + 1.0f, hsRect.getY() + 2.0f, std::max(1.5f, finW - 3.2f), hsRect.getHeight() - 4.0f);
        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.drawLine(fx + 1.2f, hsRect.getY() + 2.0f, fx + 1.2f, hsRect.getBottom() - 2.0f, 0.8f);
    }
    g.setColour(juce::Colour(0xFF42423F));
    g.drawRoundedRectangle(hsRect, 2.0f, 1.0f);

    // 3 TO-220 Linear Voltage Regulators bolted to bottom edge of heatsink
    const std::array<const char*, 3> regNames{"7815", "7915", "7805"};
    for (int r = 0; r < 3; ++r)
    {
        const float rx = hsRect.getX() + 18.0f + static_cast<float>(r) * 32.0f;
        const float ry = hsRect.getBottom() - 10.0f;
        // Metal mounting tab + screw
        g.setColour(juce::Colour(0xFFB5B4AE));
        g.fillRect(rx - 7.0f, ry - 6.0f, 14.0f, 6.0f);
        g.setColour(juce::Colour(0xFF282826));
        g.fillEllipse(rx - 2.0f, ry - 5.0f, 4.0f, 4.0f);
        // Epoxy body + 3 tinned legs into PCB
        g.setColour(juce::Colour(0xFF1B1B1A));
        g.fillRect(rx - 7.5f, ry, 15.0f, 13.0f);
        g.setColour(juce::Colour(0xFFD5D2C8));
        for (int pin = -1; pin <= 1; ++pin)
        {
            g.fillRect(rx + static_cast<float>(pin) * 4.2f - 0.8f, ry + 13.0f, 1.6f, 6.0f);
            g.fillEllipse(rx + static_cast<float>(pin) * 4.2f - 1.6f, ry + 17.5f, 3.2f, 3.2f);
        }
        g.setColour(colors::kPcbSilk.withAlpha(0.85f));
        g.setFont(juce::FontOptions(6.5f, juce::Font::bold));
        g.drawText(regNames[static_cast<size_t>(r)], static_cast<int>(rx - 14.0f), static_cast<int>(ry + 22.0f), 28, 9, juce::Justification::centred, false);
    }
}

void drawBournsTrimpotStatic(juce::Graphics& g, float cx, float cy, const juce::String& label)
{
    const juce::Rectangle<float> box(cx - 11.0f, cy - 11.0f, 22.0f, 22.0f);
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.fillRoundedRectangle(box.translated(1.5f, 2.0f), 2.0f);

    juce::ColourGradient blueCermet(juce::Colour(0xFF2875B0), box.getX(), box.getY(),
                                    juce::Colour(0xFF124168), box.getRight(), box.getBottom(), false);
    g.setGradientFill(blueCermet);
    g.fillRoundedRectangle(box, 1.8f);
    g.setColour(juce::Colour(0xFF4CA0DF).withAlpha(0.55f));
    g.drawRoundedRectangle(box, 1.8f, 0.9f);

    // Gold/brass screw housing circle
    g.setColour(juce::Colour(0xFFD0A34A));
    g.fillEllipse(cx - 5.2f, cy - 5.2f, 10.4f, 10.4f);

    g.setColour(colors::kPcbSilk.withAlpha(0.88f));
    g.setFont(juce::FontOptions(7.2f, juce::Font::bold));
    g.drawText(label, static_cast<int>(cx - 18.0f), static_cast<int>(box.getBottom() + 2.0f), 36, 10, juce::Justification::centred, false);
}

void drawTestPointLoop(juce::Graphics& g, float cx, float cy, const juce::String& label)
{
    g.setColour(juce::Colour(0xFFD6A343));
    g.fillEllipse(cx - 5.5f, cy - 5.5f, 11.0f, 11.0f);
    g.setColour(juce::Colour(0xFF10221A));
    g.fillEllipse(cx - 2.6f, cy - 2.6f, 5.2f, 5.2f);
    g.setColour(colors::kPcbSilk.withAlpha(0.9f));
    g.setFont(juce::FontOptions(7.2f, juce::Font::bold));
    g.drawText(label, static_cast<int>(cx - 20.0f), static_cast<int>(cy + 6.5f), 40, 10, juce::Justification::centred, false);
}

void drawBoardLedBase(juce::Graphics& g, float cx, float cy, float level01, juce::Colour glowCol, const juce::String& lbl)
{
    // 0603 SMD LED silver solder pads + package body
    g.setColour(juce::Colour(0xFFC9C5BB));
    g.fillRoundedRectangle(cx - 5.2f, cy - 2.6f, 10.4f, 5.2f, 0.9f);
    g.setColour(juce::Colour(0xFF282825));
    g.fillRect(cx - 3.0f, cy - 2.4f, 6.0f, 4.8f);

    const float act = std::clamp(level01, 0.0f, 1.0f);
    if (act > 0.03f)
    {
        g.setColour(glowCol.withAlpha(act * 0.34f));
        g.fillEllipse(cx - 9.0f, cy - 9.0f, 18.0f, 18.0f);
        g.setColour(glowCol.withAlpha(0.35f + act * 0.65f));
        g.fillEllipse(cx - 3.2f, cy - 3.2f, 6.4f, 6.4f);
        g.setColour(juce::Colours::white.withAlpha(act * 0.85f));
        g.fillEllipse(cx - 1.4f, cy - 1.4f, 2.8f, 2.8f);
    }
    else
    {
        g.setColour(glowCol.withAlpha(0.18f));
        g.fillEllipse(cx - 2.4f, cy - 2.4f, 4.8f, 4.8f);
    }

    if (lbl.isNotEmpty())
    {
        g.setColour(colors::kPcbSilk.withAlpha(0.84f));
        g.setFont(juce::FontOptions(6.8f, juce::Font::bold));
        g.drawText(lbl, static_cast<int>(cx - 18.0f), static_cast<int>(cy + 4.0f), 36, 9, juce::Justification::centred, false);
    }
}

void drawActiveTracePulse(juce::Graphics& g,
                          std::initializer_list<juce::Point<float>> pts,
                          float activity01,
                          float pulsePhase,
                          juce::Colour glowCol)
{
    const float act = std::clamp(activity01, 0.0f, 1.0f);
    if (act <= 0.015f || pts.size() < 2)
        return;

    juce::Path path;
    auto it = pts.begin();
    path.startNewSubPath(*it++);
    while (it != pts.end())
        path.lineTo(*it++);

    g.setColour(glowCol.withAlpha(act * 0.24f));
    g.strokePath(path, juce::PathStrokeType(5.5f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));
    g.setColour(glowCol.withAlpha(0.28f + act * 0.68f));
    g.strokePath(path, juce::PathStrokeType(2.0f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));

    const float len = path.getLength();
    if (len > 4.0f)
    {
        const float t1 = std::fmod(pulsePhase, 1.0f) * len;
        const auto p1 = path.getPointAlongPath(t1);
        g.setColour(juce::Colours::white.withAlpha(act * 0.88f));
        g.fillEllipse(p1.x - 2.3f, p1.y - 2.3f, 4.6f, 4.6f);
    }
}

} // namespace

NakedViewComponent::NakedViewComponent(CircularProcessor& processor)
    : processor_(processor)
{
    pcbModeBtn_.setButtonText("PCB BOARD VIEW");
    pcbModeBtn_.onClick = [this]() { setDisplayMode(DisplayMode::PcbBoard); };
    schematicModeBtn_.setButtonText("BLUEPRINT SCHEMATIC");
    schematicModeBtn_.onClick = [this]() { setDisplayMode(DisplayMode::BlueprintSchematic); };
    resetCalBtn_.setButtonText("FACTORY CALIBRATION");
    resetCalBtn_.onClick = [this]()
    {
        auto& apvts = processor_.getAPVTS();
        for (const char* id : {
                 param_ids::kCalPitchDrift,
                 param_ids::kCalFilterTol,
                 param_ids::kCalPanSpread,
                 param_ids::kCalComponentAge,
                 param_ids::kCalNoiseFloor,
                 param_ids::kCalRailBias})
        {
            if (auto* p = apvts.getParameter(id))
                p->setValueNotifyingHost(p->getDefaultValue());
        }
        repaint();
    };

    addAndMakeVisible(pcbModeBtn_);
    addAndMakeVisible(schematicModeBtn_);
    addAndMakeVisible(resetCalBtn_);

    auto& apvts = processor_.getAPVTS();
    const struct
    {
        const char* id;
        const char* lbl;
        bool signedVal;
    } kCalSpecs[6] = {
        {param_ids::kCalPitchDrift, "VR1 PITCH DRIFT", false},
        {param_ids::kCalFilterTol, "VR2 FLT TOLERANCE", false},
        {param_ids::kCalPanSpread, "VR3 PAN SPREAD", false},
        {param_ids::kCalComponentAge, "VR4 COMP AGING", false},
        {param_ids::kCalNoiseFloor, "VR5 NOISE FLOOR", false},
        {param_ids::kCalRailBias, "VR6 RAIL BIAS", true}};

    for (int i = 0; i < 6; ++i)
    {
        auto knob = std::make_unique<HardwareKnob>(
            apvts, kCalSpecs[i].id, kCalSpecs[i].lbl, colors::kAgedBrass);
        auto& sl = knob->getSlider();
        sl.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 72, 13);
        const bool signedFormat = kCalSpecs[i].signedVal;
        sl.textFromValueFunction = [signedFormat](double v)
        {
            if (signedFormat && v > 0.005)
                return "+" + juce::String(v, 2);
            return juce::String(v, 2);
        };
        sl.updateText();
        sl.onValueChange = [this]()
        {
            if (displayMode_ == DisplayMode::PcbBoard)
                repaint(getServiceBayBounds().toNearestInt());
        };
        trimpots_[static_cast<size_t>(i)] = std::move(knob);
        addAndMakeVisible(*trimpots_[static_cast<size_t>(i)]);
    }

    setDisplayMode(DisplayMode::PcbBoard);
}

void NakedViewComponent::setDisplayMode(DisplayMode mode)
{
    displayMode_ = mode;
    pcbModeBtn_.setToggleState(mode == DisplayMode::PcbBoard, juce::dontSendNotification);
    schematicModeBtn_.setToggleState(mode == DisplayMode::BlueprintSchematic, juce::dontSendNotification);
    cachedScale_ = 0.0f; // force clean rebuild for new mode
    repaint();
}

void NakedViewComponent::refreshTelemetry()
{
    pulsePhase_ = std::fmod(pulsePhase_ + 0.045f, 1.0f);
    repaint(getServiceBayBounds().toNearestInt());
}

juce::Rectangle<float> NakedViewComponent::getServiceBayBounds() const noexcept
{
    const auto outer = getLocalBounds().toFloat().reduced(4.0f, 3.0f);
    return outer.withTrimmedTop(34.0f).withTrimmedBottom(92.0f);
}

juce::AffineTransform NakedViewComponent::computeBoardTransform(juce::Rectangle<float> bayBounds) const noexcept
{
    const auto avail = bayBounds.reduced(12.0f, 8.0f);
    if (avail.getWidth() <= 1.0f || avail.getHeight() <= 1.0f)
        return {};
    const float scale = std::min(avail.getWidth() / kCanvasW, avail.getHeight() / kCanvasH);
    const float drawW = kCanvasW * scale;
    const float drawH = kCanvasH * scale;
    const float ox = avail.getX() + (avail.getWidth() - drawW) * 0.5f;
    const float oy = avail.getY() + (avail.getHeight() - drawH) * 0.5f;
    return juce::AffineTransform::scale(scale).translated(ox, oy);
}

int NakedViewComponent::hitTestZone(juce::Point<float> boardPt) const noexcept
{
    for (int i = 0; i < static_cast<int>(kBoardZones.size()); ++i)
    {
        if (kBoardZones[static_cast<size_t>(i)].bounds.contains(boardPt))
            return i;
    }
    return -1;
}

void NakedViewComponent::mouseMove(const juce::MouseEvent& e)
{
    const auto bay = getServiceBayBounds();
    if (!bay.contains(e.position))
    {
        if (hoveredZone_ != -1)
        {
            hoveredZone_ = -1;
            repaint(bay.toNearestInt());
        }
        return;
    }

    const auto inv = computeBoardTransform(bay).inverted();
    const auto pt = e.position.transformedBy(inv);
    const int newZone = (displayMode_ == DisplayMode::PcbBoard) ? hitTestZone(pt) : -1;
    if (newZone != hoveredZone_)
    {
        hoveredZone_ = newZone;
        repaint(bay.toNearestInt());
    }
}

void NakedViewComponent::mouseExit(const juce::MouseEvent&)
{
    if (hoveredZone_ != -1)
    {
        hoveredZone_ = -1;
        repaint(getServiceBayBounds().toNearestInt());
    }
}

void NakedViewComponent::rebuildStaticCacheIfNeeded(juce::Rectangle<float> bayBounds, float pixelScale)
{
    const int targetW = std::max(1, static_cast<int>(std::ceil(bayBounds.getWidth() * pixelScale)));
    const int targetH = std::max(1, static_cast<int>(std::ceil(bayBounds.getHeight() * pixelScale)));
    const float safeScale = std::clamp(pixelScale, 1.0f, 3.0f);

    if (!cachedStaticBoard_.isNull()
        && cachedW_ == targetW
        && cachedH_ == targetH
        && std::abs(cachedScale_ - safeScale) < 0.01f
        && cachedMode_ == displayMode_)
    {
        return;
    }

    cachedW_ = targetW;
    cachedH_ = targetH;
    cachedScale_ = safeScale;
    cachedMode_ = displayMode_;
    cachedStaticBoard_ = juce::Image(juce::Image::ARGB, targetW, targetH, true);

    juce::Graphics g(cachedStaticBoard_);
    g.addTransform(juce::AffineTransform::scale(safeScale));

    const auto localBay = bayBounds.withZeroOrigin();
    paintChassisBay(g, localBay);

    const auto xf = computeBoardTransform(localBay);
    g.saveState();
    g.addTransform(xf);
    if (displayMode_ == DisplayMode::PcbBoard)
        paintStaticPcbBoard(g);
    else
        paintStaticSchematic(g);
    g.restoreState();
}

void NakedViewComponent::paint(juce::Graphics& g)
{
    const auto outer = getLocalBounds().toFloat().reduced(4.0f, 3.0f);
    const auto bayBounds = getServiceBayBounds();
    const float pixelScale = std::clamp(g.getInternalContext().getPhysicalPixelScaleFactor(), 1.0f, 3.0f);

    if (bayBounds.getWidth() > 4.0f && bayBounds.getHeight() > 4.0f)
    {
        rebuildStaticCacheIfNeeded(bayBounds, pixelScale);
        g.drawImage(cachedStaticBoard_, bayBounds, juce::RectanglePlacement::stretchToFit);

        const auto toView = computeBoardTransform(bayBounds);
        g.saveState();
        g.reduceClipRegion(bayBounds.toNearestInt());
        if (displayMode_ == DisplayMode::PcbBoard)
            paintDynamicPcbTelemetry(g, toView, bayBounds);
        else
            paintDynamicSchematicTelemetry(g, toView);
        g.restoreState();
    }

    // Top service-bay bar
    const auto topBar = outer.withHeight(30.0f);
    g.setColour(colors::kModuleBayBg);
    g.fillRoundedRectangle(topBar, 4.0f);
    g.setColour(colors::kBevelBorder);
    g.drawRoundedRectangle(topBar, 4.0f, 1.0f);

    g.setColour(colors::kAmberGlow);
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.drawText("CIRCULAR REV 1.0  //  OPEN-CHASSIS HARDWARE SERVICE BAY",
               topBar.withTrimmedLeft(10.0f).toNearestInt(),
               juce::Justification::centredLeft,
               true);

    // Bottom calibration trimpot strip with clean margin above bottom chassis bezel
    const auto calBay = outer.withTop(outer.getBottom() - 88.0f);
    CircularLookAndFeel::paintModulePanel(g, calBay, "ANALOG HARDWARE CALIBRATION TRIMPOTS (VR1 - VR6)", colors::kAgedBrass);
}

void NakedViewComponent::paintChassisBay(juce::Graphics& g, juce::Rectangle<float> bay) const
{
    // Recessed brushed gunmetal chassis cavity beneath the motherboard
    juce::ColourGradient cavity(juce::Colour(0xFF0A0A09), bay.getX(), bay.getY(),
                                juce::Colour(0xFF131210), bay.getRight(), bay.getBottom(), false);
    g.setGradientFill(cavity);
    g.fillRoundedRectangle(bay, 5.0f);

    // Subtle horizontal brushed-aluminum grain inside chassis tray
    g.setColour(juce::Colours::white.withAlpha(0.018f));
    for (float y = bay.getY() + 6.0f; y < bay.getBottom() - 6.0f; y += 5.0f)
        g.drawLine(bay.getX() + 4.0f, y, bay.getRight() - 4.0f, y, 0.8f);

    // Top & bottom folded steel mounting flanges
    g.setColour(juce::Colour(0xFF1B1917));
    g.fillRect(bay.getX() + 2.0f, bay.getY() + 2.0f, bay.getWidth() - 4.0f, 8.0f);
    g.fillRect(bay.getX() + 2.0f, bay.getBottom() - 10.0f, bay.getWidth() - 4.0f, 8.0f);

    // Inner ambient cavity shadow around edges
    g.setColour(juce::Colours::black.withAlpha(0.65f));
    g.drawRoundedRectangle(bay.reduced(1.5f), 4.5f, 3.0f);
    g.setColour(colors::kBevelBorder);
    g.drawRoundedRectangle(bay, 5.0f, 1.2f);
}

void NakedViewComponent::paintStaticPcbBoard(juce::Graphics& g) const
{
    // 1. Braided copper chassis ground strap from left chassis stud to PCB PGND lug
    {
        juce::Path strap;
        strap.startNewSubPath(16.0f, 444.0f);
        strap.cubicTo(24.0f, 466.0f, 48.0f, 468.0f, 64.0f, 462.0f);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.strokePath(strap, juce::PathStrokeType(7.5f), juce::AffineTransform::translation(0.0f, 2.5f));
        g.setColour(juce::Colour(0xFFB5783A));
        g.strokePath(strap, juce::PathStrokeType(5.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(juce::Colour(0xFFE1AA64).withAlpha(0.55f));
        g.strokePath(strap, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        drawStandoffScrew(g, 16.0f, 444.0f);
    }

    // 2. Ribbon & Molex cables behind/around PCB edges
    drawRibbonHeader(g, {268.0f, 26.0f, 210.0f, 18.0f}, 2.0f, 34, "J1 FRONT PANEL BUS", true);
    drawRibbonHeader(g, {834.0f, 26.0f, 146.0f, 18.0f}, 2.0f, 22, "J2 PATCHBAY BUS", true);
    drawWireLoom(g, {46.0f, 136.0f, 24.0f, 68.0f}, true, "J3 PWR IN",
                 {juce::Colour(0xFFD69E2E), juce::Colour(0xFFBD3428), juce::Colour(0xFF242423),
                  juce::Colour(0xFF242423), juce::Colour(0xFF3E7FA8), juce::Colour(0xFFE0D5BE)});
    drawWireLoom(g, {1150.0f, 128.0f, 24.0f, 64.0f}, false, "J4 OUT L/R",
                 {juce::Colour(0xFFC94432), juce::Colour(0xFF282826), juce::Colour(0xFFE0D5BE),
                  juce::Colour(0xFF4284AD), juce::Colour(0xFF282826)});

    // 3. Multi-layer PCB drop shadow onto steel chassis tray
    for (int s = 3; s >= 1; --s)
    {
        g.setColour(juce::Colours::black.withAlpha(0.22f));
        g.fillRoundedRectangle(kPcbRect.translated(static_cast<float>(s) * 2.5f, static_cast<float>(s) * 3.0f), 7.0f);
    }

    // 4. FR-4 Milled Edge & Dark-Pine Solder Mask Body
    juce::ColourGradient maskGrad(juce::Colour(0xFF142D22), kPcbRect.getX(), kPcbRect.getY(),
                                  juce::Colour(0xFF0B1A13), kPcbRect.getRight(), kPcbRect.getBottom(), false);
    g.setGradientFill(maskGrad);
    g.fillRoundedRectangle(kPcbRect, 6.0f);

    // Subtle fiberglass weave micro-texture across board
    g.saveState();
    g.reduceClipRegion(kPcbRect.toNearestInt());
    g.setColour(juce::Colours::white.withAlpha(0.016f));
    for (float gx = kPcbRect.getX(); gx < kPcbRect.getRight(); gx += 8.0f)
        g.drawLine(gx, kPcbRect.getY(), gx, kPcbRect.getBottom(), 0.7f);
    for (float gy = kPcbRect.getY(); gy < kPcbRect.getBottom(); gy += 8.0f)
        g.drawLine(kPcbRect.getX(), gy, kPcbRect.getRight(), gy, 0.7f);

    // Internal Copper Ground Pour Planes beneath solder mask (visible subtle pine elevation + isolation moats)
    for (const auto& z : kBoardZones)
    {
        g.setColour(juce::Colour(0xFF19382A).withAlpha(0.75f));
        g.fillRoundedRectangle(z.bounds.reduced(2.0f), 4.0f);
        g.setColour(juce::Colour(0xFF0A1610));
        g.drawRoundedRectangle(z.bounds.reduced(1.0f), 4.0f, 1.5f);
    }
    g.restoreState();

    // Routed FR-4 golden-tan board edge bevel
    g.setColour(juce::Colour(0xFF7D683F));
    g.drawRoundedRectangle(kPcbRect, 6.0f, 2.0f);
    g.setColour(juce::Colour(0xFFD5B774).withAlpha(0.32f));
    g.drawLine(kPcbRect.getX() + 6.0f, kPcbRect.getY() + 1.0f, kPcbRect.getRight() - 6.0f, kPcbRect.getY() + 1.0f, 1.0f);

    // 5. Gold-plated Standoff Mounting Screws (6 points across perimeter)
    for (auto pt : {juce::Point<float>{66.0f, 52.0f},
                    juce::Point<float>{610.0f, 48.0f},
                    juce::Point<float>{1154.0f, 52.0f},
                    juce::Point<float>{66.0f, 488.0f},
                    juce::Point<float>{610.0f, 492.0f},
                    juce::Point<float>{1154.0f, 488.0f}})
    {
        drawStandoffScrew(g, pt.x, pt.y);
    }

    // Silkscreen Fiducials & Board Assembly Legend
    drawSilkFiducial(g, 92.0f, 44.0f);
    drawSilkFiducial(g, 1130.0f, 474.0f);
    drawSilkFiducial(g, 212.0f, 492.0f);

    g.setColour(colors::kPcbSilk.withAlpha(0.84f));
    g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
    g.drawText("ASSY: CIRCULAR-ANALOG-64V  |  REV 1.0  |  FCC/CE  |  ESD SENSITIVE",
               110, 38, 460, 12, juce::Justification::centredLeft, false);

    // Barcode serial tag near top-right silkscreen
    {
        const juce::Rectangle<float> bc(1012.0f, 38.0f, 112.0f, 13.0f);
        g.setColour(juce::Colour(0xFFE7DFC8).withAlpha(0.88f));
        g.fillRoundedRectangle(bc, 1.2f);
        g.setColour(juce::Colour(0xFF151514));
        for (int b = 0; b < 24; ++b)
        {
            const float bx = bc.getX() + 4.0f + static_cast<float>(b) * 2.4f;
            const float bw = (b % 3 == 0) ? 1.8f : 0.9f;
            g.fillRect(bx, bc.getY() + 2.0f, bw, 9.0f);
        }
        g.setFont(juce::FontOptions(6.5f, juce::Font::bold));
        g.drawText("CR-01084", static_cast<int>(bc.getX() + 62.0f), static_cast<int>(bc.getY() + 2.0f), 48, 9, juce::Justification::centredRight, false);
    }

    // 6. Dense Multi-Layer Masked Copper Trace Buses + Stitch Vias
    const juce::Colour kCopperMasked{0xFF33664C};
    const juce::Colour kCopperPower{0xFF477B5D};
    const juce::Colour kCopperGold{0xFFBA8735};

    // Power Rails from PSU (+15V / -15V / +5V)
    strokeChamferTrace(g, {{172.0f, 152.0f}, {204.0f, 152.0f}, {204.0f, 59.5f}, {1140.0f, 59.5f}}, 3.6f, kCopperPower);
    strokeChamferTrace(g, {{172.0f, 174.0f}, {198.0f, 174.0f}, {198.0f, 278.0f}, {1140.0f, 278.0f}}, 3.2f, kCopperPower);
    strokeChamferTrace(g, {{172.0f, 196.0f}, {192.0f, 196.0f}, {192.0f, 476.0f}, {670.0f, 476.0f}}, 2.8f, kCopperPower);

    // Parallel VCO -> VCF Signal Buses (3 pairs + sub traces)
    for (int lane = 0; lane < 3; ++lane)
    {
        const float y0 = 98.0f + static_cast<float>(lane) * 66.0f;
        for (int sub = -1; sub <= 1; ++sub)
        {
            const float off = static_cast<float>(sub) * 4.5f;
            strokeChamferTrace(g, {{328.0f, y0 + off}, {492.0f, y0 + off}, {506.0f, y0 + off}, {520.0f, y0 + off}}, 1.8f, kCopperMasked);
            strokeChamferTrace(g, {{614.0f, y0 + off}, {660.0f, y0 + off}}, 1.8f, kCopperMasked);
            strokeChamferTrace(g, {{754.0f, y0 + off}, {818.0f, y0 + off}, {836.0f, 128.0f + off}}, 1.7f, kCopperMasked);
        }
        drawVia(g, 496.0f, y0);
        drawVia(g, 637.0f, y0);
        drawVia(g, 816.0f, y0);
    }

    // J1 Front Panel Bus -> MCU & VCO parallel data lines
    for (int i = 0; i < 8; ++i)
    {
        const float jx = 290.0f + static_cast<float>(i) * 19.0f;
        strokeChamferTrace(g, {{jx, 44.0f}, {jx, 68.0f}, {jx - 18.0f, 86.0f}, {jx - 18.0f, 316.0f}}, 1.3f, kCopperMasked);
        if (i % 2 == 0)
            drawVia(g, jx - 18.0f, 282.0f, 2.2f);
    }

    // MCU -> DAC -> VCF & FX CV control bus
    for (int i = 0; i < 6; ++i)
    {
        const float dy = 324.0f + static_cast<float>(i) * 5.2f;
        strokeChamferTrace(g, {{326.0f, dy}, {358.0f, dy}}, 1.3f, kCopperMasked);
        const float tx = 442.0f + static_cast<float>(i) * 8.0f;
        strokeChamferTrace(g, {{434.0f, dy}, {tx, dy}, {tx, 266.0f - static_cast<float>(i) * 4.0f}, {565.0f + static_cast<float>(i) * 32.0f, 266.0f - static_cast<float>(i) * 4.0f}}, 1.5f, kCopperMasked);
    }

    // Summing Bus -> FX DSP -> SRAM -> BIT/SR DAC -> J4 Output
    for (int i = 0; i < 4; ++i)
    {
        const float sy = 96.0f + static_cast<float>(i) * 7.0f;
        strokeChamferTrace(g, {{922.0f, sy}, {960.0f, sy + 6.0f}}, 1.7f, kCopperMasked);
        strokeChamferTrace(g, {{1046.0f, 118.0f + static_cast<float>(i) * 6.0f}, {1062.0f, 134.0f + static_cast<float>(i) * 6.0f}}, 1.4f, kCopperMasked);
        strokeChamferTrace(g, {{1046.0f, 152.0f + static_cast<float>(i) * 4.5f}, {1146.0f, 152.0f + static_cast<float>(i) * 4.5f}}, 1.9f, kCopperGold);
    }
    strokeChamferTrace(g, {{1004.0f, 172.0f}, {1004.0f, 204.0f}}, 2.0f, kCopperMasked);

    // MCU -> 64-Voice LED matrix scan bus
    for (int row = 0; row < 4; ++row)
    {
        const float ry = 352.0f + static_cast<float>(row) * 28.0f;
        strokeChamferTrace(g, {{326.0f, 384.0f + static_cast<float>(row) * 4.0f}, {678.0f, 384.0f + static_cast<float>(row) * 4.0f}, {698.0f, ry}}, 1.3f, kCopperMasked);
    }

    // Perimeter Ground Stitch Via Fence
    for (float vx = 90.0f; vx <= 1130.0f; vx += 36.0f)
    {
        drawVia(g, vx, 53.0f, 1.8f);
        drawVia(g, vx, 488.0f, 1.8f);
    }

    // Silkscreen section boxes + captions printed cleanly over solder mask & masked copper
    for (const auto& z : kBoardZones)
    {
        g.setColour(colors::kPcbSilk.withAlpha(0.32f));
        g.drawRoundedRectangle(z.bounds.reduced(3.0f), 3.0f, 0.8f);
        g.setColour(colors::kPcbSilk.withAlpha(0.86f));
        g.setFont(juce::FontOptions(7.8f, juce::Font::bold));
        g.drawText(z.name, z.bounds.reduced(8.0f, 4.0f).withHeight(11.0f).toNearestInt(), juce::Justification::centredLeft, false);
    }

    // 7. Physical Hardware Components Across All 6 Sections
    // --- Zone 1: PSU ---
    drawPowerHeatsinkAndRegulators(g, {80.0f, 80.0f, 110.0f, 52.0f});
    drawElectrolyticCap(g, 108.0f, 232.0f, 19.5f, juce::Colour(0xFF15284A), "C101 2200u");
    drawElectrolyticCap(g, 170.0f, 232.0f, 18.5f, juce::Colour(0xFF15284A), "C102 2200u");
    drawElectrolyticCap(g, 108.0f, 296.0f, 14.5f, juce::Colour(0xFF1A1B1D), "C103 470u");
    drawElectrolyticCap(g, 168.0f, 296.0f, 14.5f, juce::Colour(0xFF1A1B1D), "C104 470u");
    drawToroidInductor(g, 108.0f, 354.0f, 15.0f, "L1 100uH");
    drawToroidInductor(g, 168.0f, 354.0f, 15.0f, "L2 100uH");
    drawMetalFilmResistor(g, 108.0f, 404.0f, false, false, "R1 10R");
    drawMetalFilmResistor(g, 168.0f, 404.0f, false, false, "R2 10R");
    // PGND lug
    drawStandoffScrew(g, 76.0f, 456.0f);

    // --- Zone 2: VCO / WT CORE ---
    drawRealisticDipIc(g, {236.0f, 82.0f, 92.0f, 40.0f}, "U1 CEM3340-1", "VCO 1 CORE", 8, true);
    drawRealisticDipIc(g, {236.0f, 146.0f, 92.0f, 40.0f}, "U2 CEM3340-2", "VCO 2 CORE", 8, true);
    drawRealisticDipIc(g, {236.0f, 210.0f, 92.0f, 40.0f}, "U3 CEM3340-3", "VCO 3 CORE", 8, true);
    drawRealisticLqfp(g, {376.0f, 78.0f, 68.0f, 64.0f}, "U4 WT-2048", "MIPMAP ROM", 12);
    drawCrystalCan(g, 466.0f, 134.0f, "16.00M");

    drawPolystyreneCap(g, 354.0f, 100.0f, "C1 1nF");
    drawPolystyreneCap(g, 354.0f, 166.0f, "C2 1nF");
    drawPolystyreneCap(g, 354.0f, 232.0f, "C3 1nF");
    drawWimaFilmCap(g, 404.0f, 174.0f, 22.0f, 13.0f, juce::Colour(0xFFB52B22), "22n", "C4");
    drawWimaFilmCap(g, 444.0f, 174.0f, 22.0f, 13.0f, juce::Colour(0xFFB52B22), "22n", "C5");
    drawMetalFilmResistor(g, 404.0f, 212.0f, false, true, "R10 10k");
    drawMetalFilmResistor(g, 448.0f, 212.0f, false, true, "R11 10k");
    drawTo5TransistorCan(g, 404.0f, 248.0f, "Q1");
    drawTo5TransistorCan(g, 434.0f, 248.0f, "Q2");
    drawTo5TransistorCan(g, 464.0f, 248.0f, "Q3");
    drawSmdPassivesRow(g, 376.0f, 152.0f, 5, 13.0f, true);

    // --- Zone 3: 6x VCF MATRIX ---
    for (int row = 0; row < 3; ++row)
    {
        const float y = 80.0f + static_cast<float>(row) * 65.0f;
        drawRealisticDipIc(g, {520.0f, y, 92.0f, 38.0f}, "U" + juce::String(5 + row * 2) + " SSM2044",
                           "FLT " + juce::String(row + 1) + "A", 8, true);
        drawRealisticDipIc(g, {660.0f, y, 92.0f, 38.0f}, "U" + juce::String(6 + row * 2) + " ZDF-SVF",
                           "FLT " + juce::String(row + 1) + "B", 8, false);
        drawWimaFilmCap(g, 637.0f, y + 19.0f, 18.0f, 11.0f, juce::Colour(0xFFB52B22), "47n", "C" + juce::String(11 + row));
        drawMetalFilmResistor(g, 782.0f, y + 34.0f, false, true, "R" + juce::String(20 + row));
        drawSmdPassivesRow(g, 526.0f, y + 49.0f, 4, 22.0f, true);
        drawSmdPassivesRow(g, 666.0f, y + 49.0f, 4, 22.0f, false);
    }

    // --- Zone 4: SUM & MASTER FX ---
    drawRealisticDipIc(g, {844.0f, 80.0f, 82.0f, 38.0f}, "U14 OPA4134", "CLASS-A SUM", 7, false);
    drawRealisticDipIc(g, {844.0f, 146.0f, 82.0f, 38.0f}, "U15 NE5532", "DRV/LINE", 4, false);
    drawElectrolyticCap(g, 858.0f, 218.0f, 13.5f, juce::Colour(0xFF9C7628), "C21 100uF", true);
    drawElectrolyticCap(g, 898.0f, 218.0f, 13.5f, juce::Colour(0xFF9C7628), "C22 100uF", true);
    drawMetalFilmResistor(g, 932.0f, 218.0f, true, true, "R30 4.7k");

    drawRealisticLqfp(g, {962.0f, 84.0f, 84.0f, 84.0f}, "U16 CIRC-FX", "8-SLOT DSP", 16);
    drawCrystalCan(g, 1086.0f, 94.0f, "24.576");
    drawRealisticDipIc(g, {1066.0f, 122.0f, 66.0f, 44.0f}, "U17 SRAM", "64M DLY", 6, false);
    drawRealisticDipIc(g, {966.0f, 204.0f, 80.0f, 40.0f}, "U18 DAC-SR", "BIT / VHS", 8, false);
    drawWimaFilmCap(g, 1084.0f, 216.0f, 22.0f, 13.0f, juce::Colour(0xFFC29028), "100n", "C25");
    drawTo5TransistorCan(g, 1124.0f, 218.0f, "Q4");
    drawSmdPassivesRow(g, 968.0f, 184.0f, 5, 16.0f, true);

    // --- Zone 5: MCU / ENV / CAL ---
    drawRealisticLqfp(g, {244.0f, 314.0f, 82.0f, 82.0f}, "U11 MCU-64V", "ENV / LFO", 15);
    drawCrystalCan(g, 285.0f, 418.0f, "48.00M");
    drawRealisticDipIc(g, {354.0f, 314.0f, 84.0f, 36.0f}, "U12 DAC8568", "16B CV OUT", 6, false);
    drawRealisticDipIc(g, {354.0f, 374.0f, 84.0f, 36.0f}, "U13 CD4051", "S&H MUX", 6, false);
    drawMetalFilmResistor(g, 376.0f, 434.0f, false, true, "R34 2.2k");
    drawWimaFilmCap(g, 416.0f, 434.0f, 20.0f, 12.0f, juce::Colour(0xFFB52B22), "33n", "C31");

    // 6 On-board Bourns trimpots mirroring VR1..VR6
    const std::array<const char*, 6> vrNames{"VR1", "VR2", "VR3", "VR4", "VR5", "VR6"};
    for (int i = 0; i < 6; ++i)
    {
        const float tx = 472.0f + static_cast<float>(i) * 35.0f;
        drawBournsTrimpotStatic(g, tx, 336.0f, vrNames[static_cast<size_t>(i)]);
    }

    // 6 Gold Test Points (TP1..TP6)
    const std::array<const char*, 6> tpNames{"TP1 OSC", "TP2 FLT", "TP3 ENV", "TP4 LFO", "TP5 FX", "TP6 OUT"};
    for (int i = 0; i < 6; ++i)
        drawTestPointLoop(g, 466.0f + static_cast<float>(i) * 38.0f, 456.0f, tpNames[static_cast<size_t>(i)]);

    // --- Zone 6: 64-VOICE MATRIX FRAME ---
    const juce::Rectangle<float> ledBay(708.0f, 314.0f, 432.0f, 152.0f);
    g.setColour(juce::Colour(0xFF0B1511));
    g.fillRoundedRectangle(ledBay, 4.0f);
    g.setColour(colors::kAgedBrass.withAlpha(0.55f));
    g.drawRoundedRectangle(ledBay, 4.0f, 1.0f);

    g.setColour(colors::kPcbSilk.withAlpha(0.75f));
    g.setFont(juce::FontOptions(7.5f, juce::Font::bold));
    const std::array<const char*, 4> rowTags{"V01-16", "V17-32", "V33-48", "V49-64"};
    for (int r = 0; r < 4; ++r)
    {
        const float ry = ledBay.getY() + 18.0f + static_cast<float>(r) * 31.0f;
        g.drawText(rowTags[static_cast<size_t>(r)], 714, static_cast<int>(ry - 5.0f), 42, 11, juce::Justification::centredLeft, false);
    }
}

void NakedViewComponent::paintDynamicPcbTelemetry(juce::Graphics& g,
                                                  const juce::AffineTransform& toView,
                                                  juce::Rectangle<float> bayBounds) const
{
    const auto& tel = processor_.getTelemetry();
    const float osc0 = tel.oscActivity[0].load(std::memory_order_relaxed);
    const float osc1 = tel.oscActivity[1].load(std::memory_order_relaxed);
    const float osc2 = tel.oscActivity[2].load(std::memory_order_relaxed);
    const float oscAct = std::max({osc0, osc1, osc2});

    std::array<float, 6> fltAct{};
    float maxFlt = 0.0f;
    for (size_t i = 0; i < 6; ++i)
    {
        fltAct[i] = tel.filterActivity[i].load(std::memory_order_relaxed);
        maxFlt = std::max(maxFlt, fltAct[i]);
    }

    float envAct = 0.0f;
    for (const auto& e : tel.envActivity)
        envAct = std::max(envAct, e.load(std::memory_order_relaxed));

    std::array<float, 4> lfoAct{};
    float maxLfo = 0.0f;
    for (size_t i = 0; i < 4; ++i)
    {
        lfoAct[i] = std::abs(tel.lfoValues[i].load(std::memory_order_relaxed));
        maxLfo = std::max(maxLfo, lfoAct[i]);
    }

    float fxAct = 0.0f;
    for (const auto& fx : tel.fxActivity)
        fxAct = std::max(fxAct, fx.load(std::memory_order_relaxed));

    const float outAct = std::max(tel.masterPeakLeft.load(std::memory_order_relaxed),
                                  tel.masterPeakRight.load(std::memory_order_relaxed));
    const uint64_t mask = tel.activeVoiceMask.load(std::memory_order_relaxed);
    const uint32_t voiceCnt = tel.activeVoiceCount.load(std::memory_order_relaxed);

    g.saveState();
    g.addTransform(toView);

    // 1. Live signal-current trace glows along routed copper buses
    drawActiveTracePulse(g, {{328.0f, 98.0f}, {520.0f, 98.0f}}, osc0, pulsePhase_, colors::kAmberGlow);
    drawActiveTracePulse(g, {{328.0f, 164.0f}, {520.0f, 164.0f}}, osc1, pulsePhase_, colors::kAmberGlow);
    drawActiveTracePulse(g, {{328.0f, 230.0f}, {520.0f, 230.0f}}, osc2, pulsePhase_, colors::kAmberGlow);

    drawActiveTracePulse(g, {{754.0f, 98.0f}, {818.0f, 98.0f}, {836.0f, 128.0f}}, std::max(fltAct[0], fltAct[1]), pulsePhase_, colors::kOxbloodAccent);
    drawActiveTracePulse(g, {{754.0f, 164.0f}, {818.0f, 164.0f}, {836.0f, 128.0f}}, std::max(fltAct[2], fltAct[3]), pulsePhase_, colors::kOxbloodAccent);
    drawActiveTracePulse(g, {{754.0f, 230.0f}, {818.0f, 230.0f}, {836.0f, 128.0f}}, std::max(fltAct[4], fltAct[5]), pulsePhase_, colors::kOxbloodAccent);

    drawActiveTracePulse(g, {{922.0f, 102.0f}, {962.0f, 112.0f}}, outAct, pulsePhase_, colors::kAmberGlow);
    drawActiveTracePulse(g, {{1046.0f, 158.0f}, {1146.0f, 158.0f}}, std::max(fxAct, outAct), pulsePhase_, colors::kEmeraldLed);

    const float cvAct = std::max(envAct, maxLfo);
    drawActiveTracePulse(g, {{326.0f, 362.0f}, {446.0f, 362.0f}, {446.0f, 266.0f}, {590.0f, 266.0f}}, cvAct, pulsePhase_, colors::kModBlue);
    drawActiveTracePulse(g, {{326.0f, 386.0f}, {698.0f, 386.0f}}, voiceCnt > 0 ? 0.65f : 0.0f, pulsePhase_, colors::kModBlue);

    // 2. Rotating Brass Screw Slots on VR1..VR6 On-Board Trimpots
    const auto& apvts = processor_.getAPVTS();
    const std::array<const char*, 6> calIds{
        param_ids::kCalPitchDrift,
        param_ids::kCalFilterTol,
        param_ids::kCalPanSpread,
        param_ids::kCalComponentAge,
        param_ids::kCalNoiseFloor,
        param_ids::kCalRailBias};
    for (int i = 0; i < 6; ++i)
    {
        float norm01 = 0.2f;
        if (const auto* p = apvts.getParameter(calIds[static_cast<size_t>(i)]))
            norm01 = p->getValue();
        const float ang = -2.2f + norm01 * 4.4f;
        const float tx = 472.0f + static_cast<float>(i) * 35.0f;
        const float ty = 336.0f;
        const float dx = std::cos(ang) * 4.0f;
        const float dy = std::sin(ang) * 4.0f;
        g.setColour(juce::Colour(0xFF282012));
        g.drawLine(tx - dx, ty - dy, tx + dx, ty + dy, 1.7f);
    }

    // 3. Per-Section Live SMD Status Micro-LEDs
    drawBoardLedBase(g, 88.0f, 154.0f, 0.95f, colors::kEmeraldLed, "+15V");
    drawBoardLedBase(g, 88.0f, 180.0f, 0.95f, colors::kEmeraldLed, "-15V");
    drawBoardLedBase(g, 88.0f, 206.0f, 0.90f, colors::kAmberGlow, "+5V");

    drawBoardLedBase(g, 338.0f, 82.0f, osc0, colors::kAmberGlow, "");
    drawBoardLedBase(g, 338.0f, 148.0f, osc1, colors::kAmberGlow, "");
    drawBoardLedBase(g, 338.0f, 214.0f, osc2, colors::kAmberGlow, "");

    for (int r = 0; r < 3; ++r)
    {
        const float ly = 82.0f + static_cast<float>(r) * 66.0f;
        drawBoardLedBase(g, 622.0f, ly, fltAct[static_cast<size_t>(r * 2)], colors::kOxbloodAccent, "");
        drawBoardLedBase(g, 762.0f, ly, fltAct[static_cast<size_t>(r * 2 + 1)], colors::kOxbloodAccent, "");
    }

    for (int l = 0; l < 4; ++l)
        drawBoardLedBase(g, 472.0f + static_cast<float>(l) * 44.0f, 398.0f, lfoAct[static_cast<size_t>(l)], colors::kModBlue, "LFO" + juce::String(l + 1));
    drawBoardLedBase(g, 648.0f, 398.0f, envAct, colors::kAmberGlow, "ENV");

    drawBoardLedBase(g, 1134.0f, 86.0f, fxAct, colors::kEmeraldLed, "FX");
    drawBoardLedBase(g, 1134.0f, 110.0f, outAct > 0.92f ? 1.0f : outAct * 0.45f,
                     outAct > 0.92f ? colors::kOxbloodAccent : colors::kAmberGlow, "OUT");

    // 4. 64-Voice Allocation 0603 SMD LED Matrix (D1..D64)
    const juce::Rectangle<float> ledBay(708.0f, 314.0f, 432.0f, 152.0f);
    for (int v = 0; v < kMaxVoices; ++v)
    {
        const int col = v % 16;
        const int row = v / 16;
        const float cx = ledBay.getX() + 68.0f + static_cast<float>(col) * 22.8f;
        const float cy = ledBay.getY() + 24.0f + static_cast<float>(row) * 31.0f;
        const bool active = ((mask >> v) & 1ull) != 0ull;
        drawBoardLedBase(g, cx, cy, active ? 1.0f : 0.0f, colors::kAmberGlow, {});
    }

    g.setColour(voiceCnt > 0 ? colors::kAmberGlow : colors::kWarmStone);
    g.setFont(juce::FontOptions(7.6f, juce::Font::bold));
    g.drawText("ACTIVE VOICES: " + juce::String(voiceCnt) + " / 64",
               static_cast<int>(ledBay.getRight() - 160.0f),
               static_cast<int>(ledBay.getBottom() - 15.0f),
               150,
               11,
               juce::Justification::centredRight,
               false);

    // 5. Subtle Zone Inspection Highlight on Hover
    if (hoveredZone_ >= 0 && hoveredZone_ < static_cast<int>(kBoardZones.size()))
    {
        const auto& hz = kBoardZones[static_cast<size_t>(hoveredZone_)];
        g.setColour(colors::kAmberGlow.withAlpha(0.32f));
        g.drawRoundedRectangle(hz.bounds.reduced(2.0f), 4.0f, 1.8f);
    }

    g.restoreState();

    // Crisp OLED Diagnostic Pill in Service Bay bottom-left on hover
    if (hoveredZone_ >= 0 && hoveredZone_ < static_cast<int>(kBoardZones.size()))
    {
        const auto& hz = kBoardZones[static_cast<size_t>(hoveredZone_)];
        float metricPct = 0.0f;
        if (hoveredZone_ == 0) metricPct = 100.0f;
        else if (hoveredZone_ == 1) metricPct = oscAct * 100.0f;
        else if (hoveredZone_ == 2) metricPct = maxFlt * 100.0f;
        else if (hoveredZone_ == 3) metricPct = std::max(fxAct, outAct) * 100.0f;
        else if (hoveredZone_ == 4) metricPct = cvAct * 100.0f;
        else if (hoveredZone_ == 5) metricPct = (static_cast<float>(voiceCnt) / 64.0f) * 100.0f;

        const juce::Rectangle<float> pill(bayBounds.getX() + 10.0f, bayBounds.getBottom() - 26.0f, 450.0f, 19.0f);
        g.setColour(colors::kOledBg.withAlpha(0.92f));
        g.fillRoundedRectangle(pill, 3.0f);
        g.setColour(colors::kAgedBrass.withAlpha(0.8f));
        g.drawRoundedRectangle(pill, 3.0f, 1.0f);
        g.setColour(colors::kAmberGlow);
        g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
        g.drawText(juce::String(hz.name) + ": " + hz.detail + " (" + juce::String(static_cast<int>(metricPct)) + "%)",
                   pill.reduced(8.0f, 1.0f).toNearestInt(),
                   juce::Justification::centredLeft,
                   true);
    }
}

void NakedViewComponent::paintStaticSchematic(juce::Graphics& g) const
{
    const juce::Rectangle<float> sheet(26.0f, 18.0f, kCanvasW - 52.0f, kCanvasH - 36.0f);
    g.setColour(colors::kSchematicBg);
    g.fillRoundedRectangle(sheet, 6.0f);
    g.setColour(colors::kModBlue.withAlpha(0.6f));
    g.drawRoundedRectangle(sheet, 6.0f, 1.8f);

    // Fine Engineering Grid
    g.setColour(colors::kModBlue.withAlpha(0.11f));
    for (float x = sheet.getX() + 24.0f; x < sheet.getRight(); x += 28.0f)
        g.drawLine(x, sheet.getY() + 2.0f, x, sheet.getBottom() - 2.0f, 0.8f);
    for (float y = sheet.getY() + 24.0f; y < sheet.getBottom(); y += 28.0f)
        g.drawLine(sheet.getX() + 2.0f, y, sheet.getRight() - 2.0f, y, 0.8f);

    // Title block
    const juce::Rectangle<float> titleBlock(sheet.getRight() - 320.0f, sheet.getBottom() - 56.0f, 306.0f, 44.0f);
    g.setColour(colors::kModBlue.withAlpha(0.45f));
    g.drawRect(titleBlock, 1.2f);
    g.setColour(colors::kIvorySilk);
    g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    g.drawText("CIRCULAR REV 1.0 // ANALOG TOPOLOGY SCHEMATIC", titleBlock.reduced(8.0f, 4.0f).removeFromTop(16.0f).toNearestInt(), juce::Justification::centredLeft, false);
    g.setColour(colors::kWarmStone);
    g.setFont(juce::FontOptions(8.5f));
    g.drawText("DWG NO: CR-SCH-64V  |  RAILS: +/-15VDC, +5VDC", titleBlock.reduced(8.0f, 4.0f).removeFromBottom(14.0f).toNearestInt(), juce::Justification::centredLeft, false);

    // Schematic bus lines
    const float cy1 = 190.0f;
    g.setColour(colors::kModBlue.withAlpha(0.75f));
    g.drawLine(140.0f, cy1, 1060.0f, cy1, 1.8f);
    g.drawLine(320.0f, 368.0f, 320.0f, 224.0f, 1.4f);
    g.drawLine(320.0f, 224.0f, 470.0f, 224.0f, 1.4f);
    g.drawLine(630.0f, 368.0f, 630.0f, 224.0f, 1.4f);
    g.drawLine(630.0f, 224.0f, 750.0f, 224.0f, 1.4f);
}

void NakedViewComponent::paintDynamicSchematicTelemetry(juce::Graphics& g, const juce::AffineTransform& toView) const
{
    const auto& tel = processor_.getTelemetry();
    const float vOsc = std::max({tel.oscActivity[0].load(), tel.oscActivity[1].load(), tel.oscActivity[2].load()}) * 5.0f;
    const float vFlt = tel.filterActivity[0].load() * 5.0f;
    const float vEnv = tel.envActivity[0].load() * 5.0f;
    const float vLfo = tel.lfoValues[0].load() * 5.0f;
    const float vFx = tel.fxActivity[0].load() * 5.0f;
    const float vOut = std::max(tel.masterPeakLeft.load(), tel.masterPeakRight.load()) * 5.0f;

    g.saveState();
    g.addTransform(toView);

    auto drawOpAmp = [&](float cx, float cy, float size, const juce::String& label, const juce::String& tp, float volts)
    {
        juce::Path tri;
        tri.addTriangle(cx - size, cy - size * 0.78f, cx - size, cy + size * 0.78f, cx + size, cy);
        g.setColour(colors::kModBlue.withAlpha(0.18f));
        g.fillPath(tri);
        g.setColour(colors::kIvorySilk);
        g.strokePath(tri, juce::PathStrokeType(1.8f));

        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText(label, static_cast<int>(cx - 65), static_cast<int>(cy + size * 0.90f), 130, 16, juce::Justification::centred, false);
        g.setColour(colors::kAmberGlow);
        g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        g.drawText(tp + ": " + juce::String(volts, 2) + " V",
                   static_cast<int>(cx - 70),
                   static_cast<int>(cy - size * 0.90f - 18.0f),
                   140,
                   15,
                   juce::Justification::centred,
                   false);
    };

    const float cy1 = 190.0f;
    drawOpAmp(190.0f, cy1, 34.0f, "VCO BANK (3x)", "TP1 OSC", vOsc);
    drawOpAmp(470.0f, cy1, 34.0f, "VCF A->B MATRIX", "TP2 FLT", vFlt);
    drawOpAmp(750.0f, cy1, 34.0f, "CLASS-A VCA SUM", "TP3 MIX", vOut);
    drawOpAmp(1010.0f, cy1, 34.0f, "8-SLOT MASTER FX", "TP4 FX/OUT", std::max(vFx, vOut));

    drawOpAmp(320.0f, 388.0f, 28.0f, "ADSR ENVELOPES", "TP5 ENV", vEnv);
    drawOpAmp(630.0f, 388.0f, 28.0f, "POLY LFOs 1-4", "TP6 LFO", vLfo);

    g.restoreState();
}

void NakedViewComponent::resized()
{
    const auto outer = getLocalBounds().reduced(4, 3);
    auto topBar = outer.withHeight(30).reduced(6, 3);
    resetCalBtn_.setBounds(topBar.removeFromRight(148));
    topBar.removeFromRight(8);
    schematicModeBtn_.setBounds(topBar.removeFromRight(154));
    topBar.removeFromRight(4);
    pcbModeBtn_.setBounds(topBar.removeFromRight(130));

    auto calBay = outer.withTop(outer.getBottom() - 88).reduced(8, 3);
    calBay.removeFromTop(18);
    const int tw = calBay.getWidth() / 6;
    for (int i = 0; i < 6; ++i)
        trimpots_[static_cast<size_t>(i)]->setBounds(calBay.removeFromLeft(tw).reduced(4, 0));
}

} // namespace circular::ui
