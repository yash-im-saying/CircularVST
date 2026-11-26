#include <catch2/catch_test_macros.hpp>

#include "Core/ParameterInterface.h"
#include "Plugin/CircularProcessor.h"
#include "UI/CircularEditor.h"
#include "UI/NakedViewComponent.h"

#include <cmath>
#include <memory>

TEST_CASE("M7: NakedViewComponent renders PCB & Schematic modes cleanly with live telemetry & voice mask", "[m7][ui][naked]")
{
    juce::ScopedJuceInitialiser_GUI guiInit;

    auto proc = std::make_unique<circular::CircularProcessor>();
    proc->prepareToPlay(48000.0, 256);

    // Trigger polyphonic 4-note chord so activeVoiceMask & telemetry glow are nonzero
    juce::AudioBuffer<float> audio(2, 256);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 48, 0.9f), 0);
    midi.addEvent(juce::MidiMessage::noteOn(1, 55, 0.9f), 0);
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
    midi.addEvent(juce::MidiMessage::noteOn(1, 64, 0.9f), 0);
    proc->processBlock(audio, midi);
    REQUIRE(proc->getTelemetry().activeVoiceCount.load() == 4u);
    REQUIRE(proc->getTelemetry().activeVoiceMask.load() != 0ull);

    auto rawEd = proc->createEditor();
    std::unique_ptr<circular::ui::CircularEditor> ed(dynamic_cast<circular::ui::CircularEditor*>(rawEd));
    REQUIRE(ed != nullptr);
    ed->setVisible(true);
    ed->setBounds(0, 0, 1180, 740);
    ed->resized();

    ed->setNakedViewActive(true);
    REQUIRE(ed->isNakedViewActive());

    juce::Image img(juce::Image::RGB, 1180, 740, true);
    {
        juce::Graphics g(img);
        ed->paintEntireComponent(g, true);
    }

    // Exercise Schematic mode directly on Editor's live NakedViewComponent AND scoped standalone
    ed->getNakedView().setDisplayMode(circular::ui::NakedViewComponent::DisplayMode::BlueprintSchematic);
    REQUIRE(ed->getNakedView().getDisplayMode() == circular::ui::NakedViewComponent::DisplayMode::BlueprintSchematic);
    ed->getNakedView().refreshTelemetry();
    {
        juce::Graphics g(img);
        ed->paintEntireComponent(g, true);
    }

    {
        circular::ui::NakedViewComponent nakedStandalone(*proc);
        nakedStandalone.setBounds(0, 0, 1100, 620);
        nakedStandalone.resized();
        nakedStandalone.setDisplayMode(circular::ui::NakedViewComponent::DisplayMode::BlueprintSchematic);
        nakedStandalone.refreshTelemetry();
        juce::Graphics g(img);
        nakedStandalone.paintEntireComponent(g, true);
    }

    // Verify full-board visibility invariant across min (960x600), default (1180x740), and large (1600x900) editor sizes
    ed->getNakedView().setDisplayMode(circular::ui::NakedViewComponent::DisplayMode::PcbBoard);
    for (const auto& sz : {juce::Point<int>{960, 600}, juce::Point<int>{1180, 740}, juce::Point<int>{1600, 900}})
    {
        ed->setBounds(0, 0, sz.x, sz.y);
        ed->resized();
        const auto& nv = ed->getNakedView();
        const auto bay = nv.getServiceBayBounds();
        const auto xf = nv.computeBoardTransform(bay);
        const auto mappedBoard = juce::Rectangle<float>(0.0f, 0.0f, 1220.0f, 540.0f).transformedBy(xf);
        REQUIRE(bay.contains(mappedBoard.reduced(0.5f)));

        juce::Image sizeImg(juce::Image::RGB, sz.x, sz.y, true, juce::SoftwareImageType());
        {
            juce::Graphics sg(sizeImg);
            ed->paintEntireComponent(sg, true);
        }

        if (sz.x == 1180)
        {
            const auto dumpPath = juce::SystemStats::getEnvironmentVariable("CIRCULAR_PCB_PREVIEW_PNG", "");
            if (dumpPath.isNotEmpty())
            {
                juce::File outF(dumpPath);
                (void)outF.getParentDirectory().createDirectory();
                (void)outF.deleteFile();
                juce::FileOutputStream fos(outF);
                if (fos.openedOk())
                {
                    juce::PNGImageFormat png;
                    png.writeImageToStream(sizeImg, fos);
                }
            }
        }
    }

    ed.reset();
    proc.reset();
}

TEST_CASE("M7: Calibration trimpots VR1-VR6 produce real, measurable analog circuit variations", "[m7][calibration]")
{
    auto renderChordsWithCal = [](float drift, float panSpread, float railBias) -> juce::AudioBuffer<float>
    {
        auto proc = std::make_unique<circular::CircularProcessor>();
        proc->prepareToPlay(48000.0, 512);
        auto& apvts = proc->getAPVTS();

        auto setF = [&](const char* id, float v)
        {
            if (auto* p = apvts.getParameter(id))
                p->setValueNotifyingHost(p->convertTo0to1(v));
        };

        setF(circular::param_ids::kCalPitchDrift, drift);
        setF(circular::param_ids::kCalPanSpread, panSpread);
        setF(circular::param_ids::kCalRailBias, railBias);
        setF("osc1.pan", 0.0f);
        setF("osc2.bypass", 1.0f);
        setF("osc3.bypass", 1.0f);
        setF("flt1a.bypass", 1.0f);

        juce::AudioBuffer<float> total(2, 512 * 8);
        juce::AudioBuffer<float> blk(2, 512);
        for (int b = 0; b < 8; ++b)
        {
            juce::MidiBuffer midi;
            if (b == 0)
            {
                midi.addEvent(juce::MidiMessage::noteOn(1, 57, 0.9f), 0);
                midi.addEvent(juce::MidiMessage::noteOn(1, 61, 0.9f), 0);
                midi.addEvent(juce::MidiMessage::noteOn(1, 64, 0.9f), 0);
            }
            proc->processBlock(blk, midi);
            total.copyFrom(0, b * 512, blk, 0, 0, 512);
            total.copyFrom(1, b * 512, blk, 1, 0, 512);
        }
        return total;
    };

    const auto calClean = renderChordsWithCal(0.0f, 0.0f, 0.0f);
    const auto calWideAndWarm = renderChordsWithCal(0.8f, 1.0f, 0.9f);

    double stereoDiffClean = 0.0;
    double stereoDiffWide = 0.0;
    double waveformDiff = 0.0;
    for (int i = 0; i < calClean.getNumSamples(); ++i)
    {
        stereoDiffClean += std::abs(calClean.getSample(0, i) - calClean.getSample(1, i));
        stereoDiffWide += std::abs(calWideAndWarm.getSample(0, i) - calWideAndWarm.getSample(1, i));
        waveformDiff += std::abs(calClean.getSample(0, i) - calWideAndWarm.getSample(0, i));
    }

    REQUIRE(stereoDiffWide > stereoDiffClean * 3.0 + 1.0);
    REQUIRE(waveformDiff > 1.0);
}
