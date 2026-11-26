#include <catch2/catch_test_macros.hpp>

#include "Core/ParameterInterface.h"
#include "Plugin/CircularProcessor.h"

#include <cmath>
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>
#include <vector>

namespace
{

constexpr double kPi = 3.14159265358979323846;

void writeUserWavetableWav(const juce::File& file, int numFrames)
{
    juce::AudioBuffer<float> buf(1, numFrames * circular::kWavetableFrameSize);
    for (int f = 0; f < numFrames; ++f)
    {
        const float ratio = static_cast<float>(f + 1);
        for (int i = 0; i < circular::kWavetableFrameSize; ++i)
        {
            const float ph = static_cast<float>(2.0 * kPi * i / circular::kWavetableFrameSize);
            const float sample = 0.6f * std::sin(ph) + 0.25f * std::sin(ratio * 2.0f * ph) - 0.12f * std::cos(5.0f * ph);
            buf.setSample(0, f * circular::kWavetableFrameSize + i, sample);
        }
    }

    (void)file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    REQUIRE(stream != nullptr);
    const auto opts = juce::AudioFormatWriterOptions{}
                          .withSampleRate(48000.0)
                          .withNumChannels(1)
                          .withBitsPerSample(32)
                          .withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto writer = wav.createWriterFor(stream, opts);
    REQUIRE(writer != nullptr);
    REQUIRE(writer->writeFromAudioSampleBuffer(buf, 0, buf.getNumSamples()));
}

void setChoice(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, int idx)
{
    if (auto* p = apvts.getParameter(id))
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(idx)));
}

void setFloat(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter(id))
        p->setValueNotifyingHost(p->convertTo0to1(v));
}

void setBool(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, bool v)
{
    if (auto* p = apvts.getParameter(id))
        p->setValueNotifyingHost(v ? 1.0f : 0.0f);
}

} // namespace

TEST_CASE("M5: Self-contained DAW state recall with embedded compressed wavetable after external .wav deletion", "[m5][state]")
{
    const auto tempRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("CircularM5_DawTest_" + juce::String(juce::Time::currentTimeMillis()));
    (void)tempRoot.createDirectory();

    const auto wavFile = tempRoot.getChildFile("CustomAmbientOrgan.wav");
    writeUserWavetableWav(wavFile, 4);

    juce::MemoryBlock dawStateBlob;
    juce::AudioBuffer<float> refAudio(2, 512);
    std::string expectedSha;

    {
        auto procA = std::make_unique<circular::CircularProcessor>();
        procA->prepareToPlay(48000.0, 512);
        auto& apvts = procA->getAPVTS();
        auto& bank = procA->getAudioEngine().getWavetableBank();
        auto& graph = procA->getAudioEngine().getRoutingGraph();
        auto& fx = procA->getAudioEngine().getEffectsChain();

        std::string err;
        auto userWt = bank.loadFromWavFile(wavFile, &err);
        REQUIRE(userWt != nullptr);
        REQUIRE_FALSE(userWt->isFactory);
        expectedSha = userWt->sha256Hex;
        bank.setSlotTable(0, userWt);

        setFloat(apvts, circular::param_ids::kCalPitchDrift, 0.0f);
        setFloat(apvts, circular::param_ids::kCalFilterTol, 0.0f);
        setFloat(apvts, circular::param_ids::kCalNoiseFloor, 0.0f);
        setChoice(apvts, "osc1.waveform", static_cast<int>(circular::OscWaveform::Wavetable));
        setFloat(apvts, "osc1.shape_pos", 0.72f);
        setBool(apvts, "osc2.bypass", true);
        setBool(apvts, "osc3.bypass", true);
        setFloat(apvts, "flt1a.cutoff_hz", 1450.0f);

        REQUIRE(graph.addAudioWire(circular::AudioOutputPort::Osc1Out, circular::AudioInputPort::Filter2AIn) > 0u);
        REQUIRE(graph.addOrUpdateModRoute({0u, circular::ModSource::Lfo1, circular::ModDest::Flt2ACutoff, 0.35f, true, true}) > 0u);

        std::array<circular::FxType, circular::kNumFxModules> customFx{
            circular::FxType::BitCrusher,
            circular::FxType::VHS,
            circular::FxType::EQ,
            circular::FxType::Crunch,
            circular::FxType::Delay,
            circular::FxType::Reverb,
            circular::FxType::Distortion,
            circular::FxType::Chorus
        };
        REQUIRE(fx.setOrder(customFx));

        circular::state::PresetMetadata meta;
        meta.name = "SelfContainedSession";
        meta.author = "QA";
        meta.category = "Dark Ambient Keys";
        procA->getPresetManager().setCurrentMetadata(meta);

        procA->getStateInformation(dawStateBlob);
        REQUIRE(dawStateBlob.getSize() > 500);

        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 55, 0.9f), 0);
        procA->processBlock(refAudio, midi);
    }

    // Delete external .wav completely before restoring into a fresh processor instance!
    REQUIRE(wavFile.deleteFile());
    REQUIRE_FALSE(wavFile.existsAsFile());

    {
        auto procB = std::make_unique<circular::CircularProcessor>();
        procB->prepareToPlay(48000.0, 512);
        procB->setStateInformation(dawStateBlob.getData(), static_cast<int>(dawStateBlob.getSize()));

        const auto restoredWt = procB->getAudioEngine().getWavetableBank().getSlotTable(0);
        REQUIRE(restoredWt != nullptr);
        REQUIRE_FALSE(restoredWt->isFactory);
        REQUIRE(restoredWt->sha256Hex == expectedSha);
        REQUIRE(restoredWt->numFrames == 4);

        REQUIRE(procB->getAudioEngine().getRoutingGraph().getAudioWires().size() == 1u);
        REQUIRE(procB->getAudioEngine().getRoutingGraph().getModRoutes().size() == 1u);
        REQUIRE(procB->getAudioEngine().getEffectsChain().getOrder()[0] == circular::FxType::BitCrusher);
        REQUIRE(procB->getPresetManager().getCurrentMetadata().name == "SelfContainedSession");

        juce::AudioBuffer<float> restoredAudio(2, 512);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 55, 0.9f), 0);
        procB->processBlock(restoredAudio, midi);

        float maxDiff = 0.0f;
        float peak = 0.0f;
        for (int c = 0; c < 2; ++c)
        {
            for (int i = 0; i < 512; ++i)
            {
                maxDiff = std::max(maxDiff, std::abs(restoredAudio.getSample(c, i) - refAudio.getSample(c, i)));
                peak = std::max(peak, std::abs(refAudio.getSample(c, i)));
            }
        }
        REQUIRE(peak > 0.05f);
        REQUIRE(maxDiff < 1.0e-5f);
    }

    (void)tempRoot.deleteRecursively();
}

TEST_CASE("M5: PresetManager nested folders, CRUD, search/filter, import/export, and schema resilience", "[m5][presets]")
{
    const auto tempRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("CircularM5_Presets_" + juce::String(juce::Time::currentTimeMillis()));
    const auto userRoot = tempRoot.getChildFile("User");
    const auto factoryRoot = tempRoot.getChildFile("Factory");
    (void)userRoot.createDirectory();
    (void)factoryRoot.createDirectory();

    auto proc = std::make_unique<circular::CircularProcessor>();
    proc->prepareToPlay(48000.0, 256);
    auto& pm = proc->getPresetManager();
    pm.setUserPresetsDirectoryForTest(userRoot);
    pm.setFactoryPresetsDirectory(factoryRoot);

    REQUIRE(pm.createUserFolder("Dark/Basses"));
    REQUIRE(userRoot.getChildFile("Dark").getChildFile("Basses").isDirectory());

    setFloat(proc->getAPVTS(), "flt1a.cutoff_hz", 780.0f);
    setBool(proc->getAPVTS(), "fx.bitcrush.bypass", false);
    circular::state::PresetMetadata m1{"Sub Abyss", "Artist", "Basses", {"dark", "sub", "analog"}, "Thick sub", -14.0};
    juce::File savedBass;
    juce::String err;
    REQUIRE(pm.saveUserPreset("Dark/Basses", "Sub Abyss", m1, &savedBass, &err));
    REQUIRE(savedBass.existsAsFile());

    pm.initDefaultPatch();
    REQUIRE(std::abs(proc->getAPVTS().getRawParameterValue("flt1a.cutoff_hz")->load() - 3200.0f) < 1.0f);
    REQUIRE(proc->getAPVTS().getRawParameterValue("fx.bitcrush.bypass")->load() >= 0.5f);

    const auto byTag = pm.scanPresets("abyss", "Basses", true, true);
    REQUIRE(byTag.size() == 1u);
    REQUIRE(byTag[0].folderRelativePath == "Dark/Basses");

    // Export, import into new folder, delete original, load imported
    const auto exportFile = tempRoot.getChildFile("Exported.circ");
    REQUIRE(pm.exportPresetFile(savedBass, exportFile));
    REQUIRE(exportFile.existsAsFile());
    REQUIRE(pm.deletePreset(savedBass));
    REQUIRE_FALSE(savedBass.existsAsFile());

    juce::File imported;
    REQUIRE(pm.importPresetFile(exportFile, "Imported", &imported, &err));
    REQUIRE(imported.existsAsFile());
    REQUIRE(pm.loadPreset(imported, &err));
    REQUIRE(std::abs(proc->getAPVTS().getRawParameterValue("flt1a.cutoff_hz")->load() - 780.0f) < 1.0f);
    REQUIRE(proc->getAPVTS().getRawParameterValue("fx.bitcrush.bypass")->load() < 0.5f);

    // Future schema resilience: newer schemaVersion + unknown parameters load without failure
    nlohmann::json futurePreset = pm.buildPresetJson({"FutureBell", "Future", "Bells", {}, "", -14.0});
    futurePreset["schemaVersion"] = 2;
    futurePreset["futureModule"] = {{"enabled", true}};
    futurePreset["parameters"]["future.unknown_knob"] = 0.42f;
    REQUIRE(pm.applyPresetJson(futurePreset));

    (void)tempRoot.deleteRecursively();
}
