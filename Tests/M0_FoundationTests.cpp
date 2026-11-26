#include <catch2/catch_test_macros.hpp>

#include "Core/ParameterInterface.h"
#include "Core/TelemetryBridge.h"
#include "Core/Types.h"
#include "Plugin/CircularProcessor.h"

#include <set>

TEST_CASE("M0: Core constants and invariants", "[m0][core]")
{
    REQUIRE(circular::kMaxVoices == 64);
    REQUIRE(circular::kDefaultVoices == 16);
    REQUIRE(circular::kNumOscillators == 3);
    REQUIRE(circular::kTotalFilterSlotsPerVoice == 6);
    REQUIRE(circular::kNumFxModules == 8);
}

TEST_CASE("M0: ParameterInterface defines unique, non-empty parameter IDs", "[m0][params]")
{
    const auto ids = circular::ParameterInterface::getAllParameterIds();
    REQUIRE(ids.size() > 100);

    std::set<juce::String> uniqueIds;
    for (const auto& id : ids)
    {
        REQUIRE(id.isNotEmpty());
        REQUIRE(uniqueIds.insert(id).second);
    }

    REQUIRE(uniqueIds.contains(circular::param_ids::kVoiceCount));
    REQUIRE(uniqueIds.contains(circular::param_ids::kCalPitchDrift));
    REQUIRE(uniqueIds.contains("osc1.waveform"));
    REQUIRE(uniqueIds.contains("flt3b.topology"));
    REQUIRE(uniqueIds.contains("fx.bitcrush.bits"));
}

TEST_CASE("M0: CircularProcessor prepareToPlay, odd block processBlock, and DAW state recall", "[m0][processor]")
{
    circular::CircularProcessor processor;

    const double sampleRates[] = {44100.0, 48000.0, 96000.0, 192000.0};
    const int blockSizes[] = {17, 64, 256, 1024, 4096};

    for (double sr : sampleRates)
    {
        for (int bs : blockSizes)
        {
            processor.prepareToPlay(sr, bs);

            juce::AudioBuffer<float> audio(2, bs);
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 0);

            processor.processBlock(audio, midi);

            for (int ch = 0; ch < audio.getNumChannels(); ++ch)
            {
                const float* ptr = audio.getReadPointer(ch);
                for (int i = 0; i < bs; ++i)
                    REQUIRE(std::isfinite(ptr[i]));
            }

            REQUIRE(processor.getTelemetry().lastSampleRate.load() == sr);
            REQUIRE(processor.getTelemetry().lastBlockSize.load() == bs);
        }
    }

    // Mutate APVTS parameter and verify getStateInformation/setStateInformation round-trip
    auto* voiceParam = processor.getAPVTS().getParameter(circular::param_ids::kVoiceCount);
    REQUIRE(voiceParam != nullptr);
    voiceParam->setValueNotifyingHost(voiceParam->convertTo0to1(32.0f));

    juce::MemoryBlock stateBlob;
    processor.getStateInformation(stateBlob);
    REQUIRE(stateBlob.getSize() > 0);

    voiceParam->setValueNotifyingHost(voiceParam->convertTo0to1(8.0f));
    REQUIRE(static_cast<int>(processor.getAPVTS().getRawParameterValue(circular::param_ids::kVoiceCount)->load()) == 8);

    processor.setStateInformation(stateBlob.getData(), static_cast<int>(stateBlob.getSize()));
    REQUIRE(static_cast<int>(processor.getAPVTS().getRawParameterValue(circular::param_ids::kVoiceCount)->load()) == 32);

    processor.releaseResources();
}
