#include <catch2/catch_test_macros.hpp>

#include "Core/ParameterInterface.h"
#include "Plugin/CircularProcessor.h"
#include "State/FactoryLibrary.h"
#include "UI/CircularEditor.h"

#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <memory>
#include <random>

namespace
{

void setFloatP(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter(id))
        p->setValueNotifyingHost(p->convertTo0to1(v));
}

void setBoolP(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, bool v)
{
    if (auto* p = apvts.getParameter(id))
        p->setValueNotifyingHost(v ? 1.0f : 0.0f);
}

struct BenchResult
{
    double msPerSecondAudio{0.0};
    double cpuPercent{0.0};
};

BenchResult measureScenarioCpu(int activeVoices, bool allFxEnabled)
{
    constexpr double kSr = 48000.0;
    constexpr int kBlockSize = 256;
    constexpr int kWarmupBlocks = 20;
    constexpr int kMeasureBlocks = 188; // ~1.0027 seconds audio

    auto proc = std::make_unique<circular::CircularProcessor>();
    proc->prepareToPlay(kSr, kBlockSize);
    auto& apvts = proc->getAPVTS();

    setFloatP(apvts, circular::param_ids::kVoiceCount, 64.0f);
    setFloatP(apvts, "env.osc1.attack_ms", 1.0f);
    setFloatP(apvts, "env.osc1.sustain", 1.0f);
    setFloatP(apvts, "env.osc2.attack_ms", 1.0f);
    setFloatP(apvts, "env.osc2.sustain", 1.0f);
    setBoolP(apvts, "osc2.bypass", false);
    setBoolP(apvts, "flt1a.bypass", false);
    setBoolP(apvts, "flt2a.bypass", false);

    if (allFxEnabled)
    {
        for (const char* fxKey : {"eq", "crunch", "delay", "reverb", "dist", "vhs", "chorus", "bitcrush"})
            setBoolP(apvts, circular::param_ids::fxParam(fxKey, "bypass"), false);
    }

    juce::AudioBuffer<float> buf(2, kBlockSize);
    juce::MidiBuffer initMidi;
    for (int v = 0; v < activeVoices; ++v)
        initMidi.addEvent(juce::MidiMessage::noteOn(1, 36 + (v % 48), 0.85f), 0);

    for (int b = 0; b < kWarmupBlocks; ++b)
    {
        juce::MidiBuffer empty;
        proc->processBlock(buf, (b == 0 && activeVoices > 0) ? initMidi : empty);
    }

    juce::MidiBuffer emptyMidi;
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < kMeasureBlocks; ++b)
        proc->processBlock(buf, emptyMidi);
    const auto t1 = std::chrono::steady_clock::now();

    const double audioSec = static_cast<double>(kMeasureBlocks * kBlockSize) / kSr;
    const double wallMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    const double msPerSec = wallMs / audioSec;
    return {msPerSec, msPerSec * 0.1};
}

} // namespace

TEST_CASE("M9: Release LTO CPU Benchmark Table (0, 1, 16, 32, 64 voices + All 8 FX)", "[m9][benchmark]")
{
    const auto b0 = measureScenarioCpu(0, false);
    const auto b1 = measureScenarioCpu(1, false);
    const auto b16 = measureScenarioCpu(16, false);
    const auto b32 = measureScenarioCpu(32, false);
    const auto b64 = measureScenarioCpu(64, false);
    const auto b16Fx = measureScenarioCpu(16, true);

    std::cout << "\n[M9-BENCHMARK] 48kHz / 256-sample blocks (1.0s sustained poly audio):\n"
              << "  0 voices  (idle)         : " << std::fixed << std::setprecision(2) << b0.msPerSecondAudio << " ms (" << b0.cpuPercent << "% CPU)\n"
              << "  1 voice   (2 Osc + FltA) : " << b1.msPerSecondAudio << " ms (" << b1.cpuPercent << "% CPU)\n"
              << "  16 voices (2 Osc + FltA) : " << b16.msPerSecondAudio << " ms (" << b16.cpuPercent << "% CPU)\n"
              << "  32 voices (2 Osc + FltA) : " << b32.msPerSecondAudio << " ms (" << b32.cpuPercent << "% CPU)\n"
              << "  64 voices (max load)     : " << b64.msPerSecondAudio << " ms (" << b64.cpuPercent << "% CPU)\n"
              << "  16 voices + All 8 FX     : " << b16Fx.msPerSecondAudio << " ms (" << b16Fx.cpuPercent << "% CPU)\n"
              << std::flush;

    REQUIRE(b0.cpuPercent < 1.5);
    REQUIRE(b1.cpuPercent < 4.0);
    REQUIRE(b16.cpuPercent < 20.0);
    REQUIRE(b32.cpuPercent < 35.0);
    REQUIRE(b64.cpuPercent < 65.0);
    REQUIRE(b16Fx.cpuPercent < 35.0);
}

TEST_CASE("M9: DAW Host Stress - SR/Block churn, 55-preset rapid cycle, automation fuzz & UI open/close", "[m9][stress]")
{
    juce::ScopedJuceInitialiser_GUI guiInit;

    auto proc = std::make_unique<circular::CircularProcessor>();
    const auto allIds = circular::ParameterInterface::getAllParameterIds();
    REQUIRE(allIds.size() > 100);

    // 1. Sample rate & odd block size churn while playing sustained polyphonic notes
    const double rates[] = {44100.0, 48000.0, 88200.0, 96000.0, 192000.0};
    const int blocks[] = {13, 64, 127, 512, 1024, 4096};
    for (double sr : rates)
    {
        for (int bs : blocks)
        {
            proc->prepareToPlay(sr, bs);
            juce::AudioBuffer<float> buf(2, bs);
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 57, 0.8f), 0);
            midi.addEvent(juce::MidiMessage::noteOn(1, 64, 0.8f), std::max(0, bs / 2));
            proc->processBlock(buf, midi);
            for (int c = 0; c < 2; ++c)
            {
                for (int i = 0; i < bs; ++i)
                    REQUIRE(std::isfinite(buf.getSample(c, i)));
            }
        }
    }

    // 2. Rapid factory preset cycling under live MIDI & sustain pedal
    proc->prepareToPlay(48000.0, 256);
    const auto tempFact = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("CircularM9_StressFact_" + juce::String(juce::Time::currentTimeMillis()));
    (void)tempFact.createDirectory();
    proc->getPresetManager().setFactoryPresetsDirectory(tempFact);
    REQUIRE(circular::state::FactoryLibrary::installToDirectory(
        proc->getPresetManager(), proc->getAudioEngine(), proc->getAPVTS(), tempFact));

    const auto entries = proc->getPresetManager().scanPresets({}, {}, true, false);
    juce::AudioBuffer<float> audio(2, 256);
    for (const auto& entry : entries)
    {
        REQUIRE(proc->getPresetManager().loadPreset(entry.file));
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.85f), 0);
        proc->processBlock(audio, midi);
        for (int i = 0; i < 256; ++i)
            REQUIRE(std::isfinite(audio.getSample(0, i)));
    }
    (void)tempFact.deleteRecursively();

    // 3. 2,000 random host automation mutations interleaved with audio blocks
    std::mt19937 rng(0xC12Cu);
    std::uniform_int_distribution<size_t> paramDist(0, allIds.size() - 1);
    std::uniform_real_distribution<float> valDist(0.0f, 1.0f);

    for (int iter = 0; iter < 2000; ++iter)
    {
        const auto& pid = allIds[paramDist(rng)];
        if (auto* p = proc->getAPVTS().getParameter(pid))
            p->setValueNotifyingHost(valDist(rng));

        if ((iter % 16) == 0)
        {
            juce::MidiBuffer empty;
            proc->processBlock(audio, empty);
            for (int i = 0; i < 256; ++i)
            {
                REQUIRE(std::isfinite(audio.getSample(0, i)));
                REQUIRE(std::isfinite(audio.getSample(1, i)));
            }
        }
    }

    // 4. Rapid Editor open -> layout -> Direct2D render -> destroy loop (15x)
    juce::Image img(juce::Image::RGB, 1180, 740, true);
    for (int loop = 0; loop < 15; ++loop)
    {
        auto rawEd = proc->createEditor();
        REQUIRE(rawEd != nullptr);
        std::unique_ptr<circular::ui::CircularEditor> ed(dynamic_cast<circular::ui::CircularEditor*>(rawEd));
        ed->setBounds(0, 0, 1180, 740);
        ed->resized();
        ed->setActiveTab(loop % 3);
        ed->setNakedViewActive((loop % 4) == 3);
        {
            juce::Graphics g(img);
            ed->paintEntireComponent(g, true);
        }
        ed.reset();
    }

    proc.reset();
}
