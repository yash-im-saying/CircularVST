#include <catch2/catch_test_macros.hpp>

#include "Core/ParameterInterface.h"
#include "Plugin/CircularProcessor.h"
#include "UI/CircularEditor.h"

#include <memory>

TEST_CASE("M6: CircularEditor Direct2D UI constructs, switches all tabs cleanly, renders frame, and destroys leak-free", "[m6][ui]")
{
    juce::ScopedJuceInitialiser_GUI guiInit;

    auto proc = std::make_unique<circular::CircularProcessor>();
    proc->prepareToPlay(48000.0, 256);

    juce::AudioBuffer<float> buf(2, 256);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.85f), 0);
    proc->processBlock(buf, midi);

    auto rawEd = proc->createEditor();
    REQUIRE(rawEd != nullptr);
    std::unique_ptr<circular::ui::CircularEditor> ed(dynamic_cast<circular::ui::CircularEditor*>(rawEd));
    REQUIRE(ed != nullptr);

    ed->setBounds(0, 0, 1180, 740);
    ed->resized();

    juce::Image backBuffer(juce::Image::RGB, 1180, 740, true);
    for (int tab = 0; tab < 3; ++tab)
    {
        ed->setActiveTab(tab);
        REQUIRE(ed->getActiveTab() == tab);
        juce::Graphics g(backBuffer);
        ed->paintEntireComponent(g, true);
    }

    // Exercise Amp Env Mode toggle non-destructively with active UI attached
    if (auto* modeP = proc->getAPVTS().getParameter(circular::param_ids::kAmpEnvMode))
    {
        modeP->setValueNotifyingHost(1.0f);
        ed->setActiveTab(0);
        juce::Graphics g(backBuffer);
        ed->paintEntireComponent(g, true);
        modeP->setValueNotifyingHost(0.0f);
    }

    // Exercise Unified Mod Matrix / Patchbay route update while editor is open
    proc->getAudioEngine().getRoutingGraph().addOrUpdateModRoute({
        0u, circular::ModSource::Lfo1, circular::ModDest::FxBitcrushBits, 0.4f, true, true
    });
    ed->setActiveTab(1);
    {
        juce::Graphics g(backBuffer);
        ed->paintEntireComponent(g, true);
    }
    ed->setActiveTab(2);
    {
        juce::Graphics g(backBuffer);
        ed->paintEntireComponent(g, true);
    }

    // Open Preset Browser modal & render (isolated from user Documents dir)
    const auto tmpFact = juce::File::getSpecialLocation(juce::File::tempDirectory)
                             .getChildFile("CircularM6_TempFact_" + juce::String(juce::Time::currentTimeMillis()));
    (void)tmpFact.createDirectory();
    proc->getPresetManager().setFactoryPresetsDirectory(tmpFact);

    ed->openPresetBrowser(true);
    {
        juce::Graphics g(backBuffer);
        ed->paintEntireComponent(g, true);
    }
    ed->openPresetBrowser(false);
    (void)tmpFact.deleteRecursively();

    // Naked toggle smoke check
    ed->setNakedViewActive(true);
    REQUIRE(ed->isNakedViewActive());
    {
        juce::Graphics g(backBuffer);
        ed->paintEntireComponent(g, true);
    }

    ed.reset();
    proc.reset();
}
