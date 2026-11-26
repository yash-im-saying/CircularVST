#include <catch2/catch_test_macros.hpp>

#include "Core/ParameterInterface.h"
#include "DSP/EnvelopeEngine.h"
#include "DSP/FilterEngine.h"
#include "Plugin/CircularProcessor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace
{

constexpr double kTwoPi = 6.28318530717958647692;

float measureSineGainThroughFilter(circular::dsp::FilterEngine& engine,
                                   circular::dsp::VoiceFilterSlotState& state,
                                   const circular::dsp::FilterSlotParams& params,
                                   float cutoffHz,
                                   double sampleRate,
                                   double probeFreqHz)
{
    state.reset();
    constexpr int total = 4096;
    std::vector<float> buf(total, 0.0f);
    for (int i = 0; i < total; ++i)
        buf[static_cast<size_t>(i)] = 0.25f * static_cast<float>(std::sin(kTwoPi * probeFreqHz * i / sampleRate));

    for (int off = 0; off < total; off += 32)
        engine.processSingleVoiceSlot(state, params, cutoffHz, buf.data() + off, 32, 0);

    float rmsOut = 0.0f;
    constexpr int tailStart = 2048;
    for (int i = tailStart; i < total; ++i)
        rmsOut += buf[static_cast<size_t>(i)] * buf[static_cast<size_t>(i)];
    rmsOut = std::sqrt(rmsOut / static_cast<float>(total - tailStart));

    const float rmsIn = 0.25f / std::sqrt(2.0f);
    return rmsOut / rmsIn;
}

} // namespace

TEST_CASE("M2: Envelope timing accuracy across 44.1/48/96/192 kHz and click-free retrigger", "[m2][env]")
{
    const double rates[] = {44100.0, 48000.0, 96000.0, 192000.0};
    circular::dsp::AdsrParams params;
    params.attackMs = 25.0f;
    params.decayMs = 40.0f;
    params.sustain = 0.45f;
    params.releaseMs = 30.0f;
    params.curve = 0.0f;

    for (double sr : rates)
    {
        circular::dsp::AdsrInstance env;
        env.reset();
        env.noteOn(false);

        const int atkSamples = static_cast<int>(std::round(0.025 * sr));
        float startLvl = 0.0f;
        // Advance just to end of attack
        env.processBlock(params, sr, atkSamples, startLvl);
        REQUIRE(std::abs(env.getCurrentLevel() - 1.0f) < 0.02f);

        // Advance decay to sustain
        const int decSamples = static_cast<int>(std::round(0.040 * sr));
        env.processBlock(params, sr, decSamples, startLvl);
        REQUIRE(std::abs(env.getCurrentLevel() - 0.45f) < 0.02f);

        // Smooth retrigger preserves level (zero discontinuous jump)
        const float beforeRetrig = env.getCurrentLevel();
        env.noteOn(true);
        env.processBlock(params, sr, 1, startLvl);
        REQUIRE(std::abs(startLvl - beforeRetrig) < 1.0e-5f);
        REQUIRE(std::abs(env.getCurrentLevel() - beforeRetrig) < 0.02f);

        // Release reaches Idle cleanly
        env.noteOff();
        const int relSamples = static_cast<int>(std::round(0.032 * sr));
        env.processBlock(params, sr, relSamples, startLvl);
        REQUIRE(!env.isActive());
        REQUIRE(env.getCurrentLevel() == 0.0f);
    }
}

TEST_CASE("M2: Non-destructive AmpEnvMode Per-Osc vs Master preserves parameters", "[m2][env][mode]")
{
    auto processor = std::make_unique<circular::CircularProcessor>();
    processor->prepareToPlay(48000.0, 256);

    auto* modeParam = processor->getAPVTS().getParameter(circular::param_ids::kAmpEnvMode);
    auto* osc1Atk = processor->getAPVTS().getParameter("env.osc1.attack_ms");
    auto* masterAtk = processor->getAPVTS().getParameter("env.master.attack_ms");
    REQUIRE(modeParam != nullptr);
    REQUIRE(osc1Atk != nullptr);
    REQUIRE(masterAtk != nullptr);

    osc1Atk->setValueNotifyingHost(osc1Atk->convertTo0to1(120.0f));
    masterAtk->setValueNotifyingHost(masterAtk->convertTo0to1(450.0f));

    // Switch Per-Osc -> Master -> Per-Osc
    modeParam->setValueNotifyingHost(1.0f);
    REQUIRE(std::abs(processor->getAPVTS().getRawParameterValue("env.osc1.attack_ms")->load() - 120.0f) < 0.5f);
    modeParam->setValueNotifyingHost(0.0f);
    REQUIRE(std::abs(processor->getAPVTS().getRawParameterValue("env.master.attack_ms")->load() - 450.0f) < 0.5f);
}

TEST_CASE("M2: FilterEngine topology frequency responses, Comb peaks, Formant vowels, and +24dB overdrive stability", "[m2][filter]")
{
    constexpr double sr = 48000.0;
    circular::dsp::FilterEngine engine;
    engine.prepare(sr, 512);
    circular::dsp::VoiceFilterSlotState state;

    SECTION("LP 12dB SVF and LP 24dB Ladder pass low frequencies and attenuate above cutoff")
    {
        circular::dsp::FilterSlotParams lp12;
        lp12.bypass = false;
        lp12.topology = circular::FilterTopology::Lowpass12SVF;
        lp12.cutoffHz = 1000.0f;
        lp12.resonance = 0.0f;
        lp12.drive = 0.0f;
        lp12.mix = 1.0f;

        const float gPass = measureSineGainThroughFilter(engine, state, lp12, 1000.0f, sr, 100.0);
        const float gStop = measureSineGainThroughFilter(engine, state, lp12, 1000.0f, sr, 4000.0);
        REQUIRE(gPass > 0.90f);
        REQUIRE(gStop < 0.08f);

        circular::dsp::FilterSlotParams lp24 = lp12;
        lp24.topology = circular::FilterTopology::Lowpass24Ladder;
        const float g24Stop = measureSineGainThroughFilter(engine, state, lp24, 1000.0f, sr, 4000.0);
        REQUIRE(g24Stop < 0.02f); // 24dB/oct much steeper than 12dB/oct
    }

    SECTION("HP 24dB, Bandpass, Notch, and Allpass match expected transfer behavior")
    {
        circular::dsp::FilterSlotParams p;
        p.bypass = false;
        p.cutoffHz = 1000.0f;
        p.resonance = 0.25f;
        p.drive = 0.0f;
        p.mix = 1.0f;

        p.topology = circular::FilterTopology::Highpass24SVF;
        REQUIRE(measureSineGainThroughFilter(engine, state, p, 1000.0f, sr, 120.0) < 0.02f);
        REQUIRE(measureSineGainThroughFilter(engine, state, p, 1000.0f, sr, 5000.0) > 0.90f);

        p.topology = circular::FilterTopology::Notch;
        REQUIRE(measureSineGainThroughFilter(engine, state, p, 1000.0f, sr, 1000.0) < 0.08f);
        REQUIRE(measureSineGainThroughFilter(engine, state, p, 1000.0f, sr, 200.0) > 0.90f);

        p.topology = circular::FilterTopology::Allpass;
        REQUIRE(std::abs(measureSineGainThroughFilter(engine, state, p, 1000.0f, sr, 300.0) - 1.0f) < 0.05f);
        REQUIRE(std::abs(measureSineGainThroughFilter(engine, state, p, 1000.0f, sr, 3500.0) - 1.0f) < 0.05f);
    }

    SECTION("Comb filter resonates strongly at fundamental harmonic and cancels half-harmonic")
    {
        circular::dsp::FilterSlotParams comb;
        comb.bypass = false;
        comb.topology = circular::FilterTopology::Comb;
        comb.cutoffHz = 500.0f;
        comb.resonance = 0.80f;
        comb.drive = 0.0f;
        comb.mix = 1.0f;

        const float peakGain = measureSineGainThroughFilter(engine, state, comb, 500.0f, sr, 500.0);
        const float dipGain = measureSineGainThroughFilter(engine, state, comb, 500.0f, sr, 250.0);
        REQUIRE(peakGain > dipGain * 2.5f);
    }

    SECTION("Formant Vowel filter forms resonant peaks around vowel A formants")
    {
        circular::dsp::FilterSlotParams fmt;
        fmt.bypass = false;
        fmt.topology = circular::FilterTopology::FormantVowel;
        fmt.cutoffHz = 20.0f; // Vowel A (~730 Hz, ~1090 Hz, ~2440 Hz)
        fmt.resonance = 0.70f;
        fmt.drive = 0.0f;
        fmt.mix = 1.0f;

        const float f1Peak = measureSineGainThroughFilter(engine, state, fmt, 20.0f, sr, 730.0);
        const float trough = measureSineGainThroughFilter(engine, state, fmt, 20.0f, sr, 180.0);
        REQUIRE(f1Peak > trough * 3.0f);
    }

    SECTION("4-Lane SIMD SVF matches scalar SVF within 1e-4")
    {
        circular::dsp::FilterSlotParams svf;
        svf.bypass = false;
        svf.topology = circular::FilterTopology::Lowpass12SVF;
        svf.resonance = 0.55f;
        svf.drive = 0.0f;
        svf.mix = 1.0f;

        std::array<circular::dsp::VoiceFilterSlotState, 4> simdStates;
        circular::dsp::VoiceFilterSlotState scalarState;
        std::array<std::array<float, 32>, 4> simdBufs{};
        std::array<float, 32> scalarBuf{};

        for (int i = 0; i < 32; ++i)
        {
            const float x = 0.6f * std::sin(0.21f * static_cast<float>(i));
            for (int l = 0; l < 4; ++l)
                simdBufs[static_cast<size_t>(l)][static_cast<size_t>(i)] = x;
            scalarBuf[static_cast<size_t>(i)] = x;
        }

        engine.processFourVoicesSIMD(
            {&simdStates[0], &simdStates[1], &simdStates[2], &simdStates[3]},
            svf,
            {1400.0f, 1400.0f, 1400.0f, 1400.0f},
            {simdBufs[0].data(), simdBufs[1].data(), simdBufs[2].data(), simdBufs[3].data()},
            32);
        engine.processSingleVoiceSlot(scalarState, svf, 1400.0f, scalarBuf.data(), 32);

        for (int i = 0; i < 32; ++i)
            REQUIRE(std::abs(simdBufs[2][static_cast<size_t>(i)] - scalarBuf[static_cast<size_t>(i)]) < 1.0e-5f);
    }

    SECTION("Rapid cutoff sweep under +24 dB overdrive produces zero NaNs/Infs across all topologies")
    {
        for (int t = 0; t <= static_cast<int>(circular::FilterTopology::FormantVowel); ++t)
        {
            state.reset();
            circular::dsp::FilterSlotParams p;
            p.bypass = false;
            p.topology = static_cast<circular::FilterTopology>(t);
            p.resonance = 0.96f;
            p.drive = 1.0f;
            p.mix = 1.0f;

            for (int blk = 0; blk < 64; ++blk)
            {
                std::array<float, 32> chunk{};
                for (int i = 0; i < 32; ++i)
                    chunk[static_cast<size_t>(i)] = 15.85f * std::sin(0.37f * static_cast<float>(blk * 32 + i)); // +24 dBFS

                const float sweepFc = 100.0f + static_cast<float>(blk) * 280.0f;
                engine.processSingleVoiceSlot(state, p, sweepFc, chunk.data(), 32, 0);

                for (float s : chunk)
                {
                    REQUIRE(std::isfinite(s));
                    REQUIRE(std::abs(s) <= 24.0f);
                }
            }
        }
    }
}

TEST_CASE("M2: 6-slot per-voice Filter A->B series chain & 16-voice CPU measurement", "[m2][engine][benchmark]")
{
    auto processor = std::make_unique<circular::CircularProcessor>();
    processor->prepareToPlay(48000.0, 256);

    // Enable all 3 oscillators + all 6 filter slots (Filter A -> Filter B)
    for (int o = 1; o <= 3; ++o)
    {
        processor->getAPVTS().getParameter("osc" + juce::String(o) + ".bypass")->setValueNotifyingHost(0.0f);
        processor->getAPVTS().getParameter("flt" + juce::String(o) + "a.bypass")->setValueNotifyingHost(0.0f);
        processor->getAPVTS().getParameter("flt" + juce::String(o) + "b.bypass")->setValueNotifyingHost(0.0f);
    }

    juce::MidiBuffer midi;
    for (int n = 48; n < 64; ++n)
        midi.addEvent(juce::MidiMessage::noteOn(1, n, 0.8f), 0);

    juce::AudioBuffer<float> buf(2, 256);
    processor->processBlock(buf, midi);
    REQUIRE(processor->getTelemetry().activeVoiceCount.load() == 16);

    // Process 1 second (48,000 samples) at 16 voices x 6 filter slots and measure elapsed wall time
    juce::MidiBuffer emptyMidi;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    for (int b = 0; b < 188; ++b)
        processor->processBlock(buf, emptyMidi);
    const double elapsedMs = juce::Time::getMillisecondCounterHiRes() - t0;

    // 1 second of 48kHz audio = 1000ms budget; verify well below 30% single-core budget (<300 ms)
    INFO("16 voices x 3 osc x 6 active filters rendered 1.0s audio in " << elapsedMs << " ms (" << (elapsedMs * 0.1) << "% CPU)");
    REQUIRE(elapsedMs < 300.0);

    for (int ch = 0; ch < 2; ++ch)
    {
        const float* p = buf.getReadPointer(ch);
        for (int i = 0; i < 256; ++i)
            REQUIRE(std::isfinite(p[i]));
    }
}
