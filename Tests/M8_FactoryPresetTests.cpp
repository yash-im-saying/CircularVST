#include <catch2/catch_test_macros.hpp>

#include "Core/ParameterInterface.h"
#include "Plugin/CircularProcessor.h"
#include "State/FactoryLibrary.h"

#include <cmath>
#include <memory>
#include <set>

TEST_CASE("M8: Curated 55-preset Factory Library covers all 16 categories with clean, bounded audio", "[m8][presets][library]")
{
    const auto specs = circular::state::FactoryLibrary::getAllFactorySpecs();
    REQUIRE(specs.size() >= 52);

    std::set<std::string> categories;
    for (const auto& s : specs)
        categories.insert(s.meta.category);

    for (const char* reqCat : {
             "Bells", "Pads", "Leads", "Basses", "Brass & Winds", "Keys",
             "Dark Ambient Keys", "Piano", "Electric Piano", "Rhodes",
             "Choir", "Organ", "Dark Textures", "Soundscapes", "Plucks", "Init"})
    {
        REQUIRE(categories.contains(reqCat));
    }

    const auto tempFactory = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                 .getChildFile("CircularM8_Factory_" + juce::String(juce::Time::currentTimeMillis()));
    (void)tempFactory.createDirectory();

    {
        auto proc = std::make_unique<circular::CircularProcessor>();
        proc->prepareToPlay(48000.0, 256);
        auto& pm = proc->getPresetManager();
        pm.setFactoryPresetsDirectory(tempFactory);

        REQUIRE(circular::state::FactoryLibrary::installToDirectory(
            pm, proc->getAudioEngine(), proc->getAPVTS(), tempFactory));

        const auto scanned = pm.scanPresets({}, {}, true, false);
        REQUIRE(scanned.size() == specs.size());

        juce::AudioBuffer<float> buf(2, 256);
        for (const auto& entry : scanned)
        {
            juce::String err;
            REQUIRE(pm.loadPreset(entry.file, &err));
            proc->getAudioEngine().reset();

            // Render 300ms chord / lead burst across note-on to verify audible signal, zero NaNs, bounded peak
            double sumSq = 0.0;
            float maxPeak = 0.0f;
            int totalSamples = 0;

            for (int b = 0; b < 56; ++b)
            {
                juce::MidiBuffer midi;
                if (b == 0)
                {
                    midi.addEvent(juce::MidiMessage::noteOn(1, 57, 0.85f), 0);
                    midi.addEvent(juce::MidiMessage::noteOn(1, 64, 0.80f), 0);
                }
                else if (b == 48)
                {
                    midi.addEvent(juce::MidiMessage::allNotesOff(1), 0);
                }
                proc->processBlock(buf, midi);

                for (int c = 0; c < 2; ++c)
                {
                    const float* ptr = buf.getReadPointer(c);
                    for (int i = 0; i < 256; ++i)
                    {
                        REQUIRE(std::isfinite(ptr[i]));
                        maxPeak = std::max(maxPeak, std::abs(ptr[i]));
                        sumSq += static_cast<double>(ptr[i]) * static_cast<double>(ptr[i]);
                        ++totalSamples;
                    }
                }
            }

            const float rms = static_cast<float>(std::sqrt(sumSq / std::max(1, totalSamples)));
            REQUIRE(maxPeak <= 1.25f);
            REQUIRE(rms > 0.002f); // Every preset produces solid audible signal (zero silent broken patches!)
        }
    }

    (void)tempFactory.deleteRecursively();
}
