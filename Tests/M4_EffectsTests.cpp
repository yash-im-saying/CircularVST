#include <catch2/catch_test_macros.hpp>

#include "Core/ParameterInterface.h"
#include "Plugin/CircularProcessor.h"

#include <array>
#include <chrono>
#include <cmath>
#include <memory>

namespace
{

constexpr double kPi = 3.14159265358979323846;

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

void fillStereoSine(juce::AudioBuffer<float>& buf, double sr, double freqHz, float amp)
{
    for (int i = 0; i < buf.getNumSamples(); ++i)
    {
        const float v = amp * std::sin(static_cast<float>(2.0 * kPi * freqHz * i / sr));
        buf.setSample(0, i, v);
        buf.setSample(1, i, v);
    }
}

float rmsChannel(const juce::AudioBuffer<float>& buf, int ch, int startSample = 0)
{
    double s = 0.0;
    const int n = buf.getNumSamples() - startSample;
    const float* p = buf.getReadPointer(ch);
    for (int i = startSample; i < buf.getNumSamples(); ++i)
        s += static_cast<double>(p[i]) * static_cast<double>(p[i]);
    return static_cast<float>(std::sqrt(s / std::max(1, n)));
}

} // namespace

TEST_CASE("M4: Individual DSP verification for all 8 FX modules", "[m4][fx]")
{
    constexpr double sr = 48000.0;
    circular::dsp::EffectsChain fx;
    fx.prepare(sr, 512);

    SECTION("1. EQ cuts extreme lows/highs and boosts parametric mid peak")
    {
        circular::dsp::FxChainParams p;
        p.eqBypass = false;
        p.eqMix = 1.0f;
        p.eqHpHz = 250.0f;
        p.eqLpHz = 3500.0f;
        p.eqMidHz = 900.0f;
        p.eqMidDb = 12.0f;

        juce::AudioBuffer<float> buf(2, 4096);
        fx.reset();
        fillStereoSine(buf, sr, 50.0, 0.3f);
        fx.process(buf, p, 120.0, {});
        const float rmsLow = rmsChannel(buf, 0, 2048);

        fx.reset();
        fillStereoSine(buf, sr, 900.0, 0.3f);
        fx.process(buf, p, 120.0, {});
        const float rmsMid = rmsChannel(buf, 0, 2048);

        fx.reset();
        fillStereoSine(buf, sr, 10000.0, 0.3f);
        fx.process(buf, p, 120.0, {});
        const float rmsHigh = rmsChannel(buf, 0, 2048);

        REQUIRE(rmsMid > rmsLow * 8.0f);
        REQUIRE(rmsMid > rmsHigh * 8.0f);
        REQUIRE(circular::dsp::EffectsChain::evaluateEqMagnitudeResponse(p, sr, 900.0) > 2.5f);
    }

    SECTION("2. Crunch adds asymmetric grit with zero DC buildup")
    {
        circular::dsp::FxChainParams p;
        p.crunchBypass = false;
        p.crunchMix = 1.0f;
        p.crunchGrit = 0.85f;
        p.crunchBias = 0.8f;
        p.crunchTone = 0.7f;

        juce::AudioBuffer<float> buf(2, 8192);
        fillStereoSine(buf, sr, 220.0, 0.5f);
        fx.reset();
        fx.process(buf, p, 120.0, {});

        double mean = 0.0;
        const float* ptr = buf.getReadPointer(0);
        for (int i = 4096; i < 8192; ++i)
            mean += ptr[i];
        mean /= 4096.0;
        REQUIRE(std::abs(mean) < 0.01);
        REQUIRE(rmsChannel(buf, 0, 4096) > 0.1f);
    }

    SECTION("3. BBD/Tape Delay generates echoing feedback tail")
    {
        circular::dsp::FxChainParams p;
        p.delayBypass = false;
        p.delayMix = 0.5f;
        p.delaySyncOn = false;
        p.delayTimeMs = 100.0f; // ~4800 samples
        p.delayFeedback = 0.55f;

        juce::AudioBuffer<float> buf(2, 16384);
        buf.clear();
        for (int i = 0; i < 128; ++i)
        {
            buf.setSample(0, i, 0.5f * std::sin(0.2f * i));
            buf.setSample(1, i, 0.5f * std::sin(0.2f * i));
        }

        fx.reset();
        fx.process(buf, p, 120.0, {});
        const float echoRms1 = rmsChannel(buf, 0, 4500);
        REQUIRE(echoRms1 > 0.01f);
    }

    SECTION("4. Algorithmic FDN Reverb produces lush stereo tail across Room/Hall/Plate")
    {
        for (int sp = 0; sp < 3; ++sp)
        {
            circular::dsp::FxChainParams p;
            p.reverbBypass = false;
            p.reverbMix = 0.65f;
            p.reverbSpace = static_cast<circular::ReverbSpace>(sp);
            p.reverbPredelayMs = 10.0f;
            p.reverbDecaySec = 2.5f;
            p.reverbWidth = 0.9f;

            juce::AudioBuffer<float> buf(2, 24000);
            buf.clear();
            for (int i = 0; i < 256; ++i)
            {
                const float v = 0.6f * std::sin(0.11f * i);
                buf.setSample(0, i, v);
                buf.setSample(1, i, v);
            }
            fx.reset();
            fx.process(buf, p, 120.0, {});

            const float tailRms = rmsChannel(buf, 0, 4096);
            double diffSq = 0.0;
            for (int i = 4096; i < 24000; ++i)
            {
                const double d = buf.getSample(0, i) - buf.getSample(1, i);
                diffSq += d * d;
            }
            REQUIRE(tailRms > 0.01f);
            REQUIRE(std::sqrt(diffSq / 19904.0) > 0.002); // True stereo decorrelation
        }
    }

    SECTION("5. Distortion 4 modes (Overdrive, TubeTriode, Fuzz, Wavefolder) stay bounded")
    {
        for (int m = 0; m < 4; ++m)
        {
            circular::dsp::FxChainParams p;
            p.distBypass = false;
            p.distMix = 1.0f;
            p.distMode = static_cast<circular::DistortionMode>(m);
            p.distDrive = 0.9f;
            p.distPreTilt = 0.35f;
            p.distPostTone = 0.6f;

            juce::AudioBuffer<float> buf(2, 2048);
            fillStereoSine(buf, sr, 220.0, 0.7f);
            fx.reset();
            fx.process(buf, p, 120.0, {});

            const float rms = rmsChannel(buf, 0, 512);
            REQUIRE(rms > 0.1f);
            REQUIRE(buf.getMagnitude(0, 0, 2048) <= 1.25f);
        }
    }

    SECTION("6. Vintage VHS/Tape Lo-Fi attenuates harsh HF while introducing stereo drift")
    {
        circular::dsp::FxChainParams p;
        p.vhsBypass = false;
        p.vhsMix = 1.0f;
        p.vhsWow = 0.6f;
        p.vhsFlutter = 0.4f;
        p.vhsSat = 0.4f;
        p.vhsNoise = 0.0f;
        p.vhsSoftness = 0.9f;

        juce::AudioBuffer<float> lowBuf(2, 4096);
        fillStereoSine(lowBuf, sr, 250.0, 0.3f);
        fx.reset();
        fx.process(lowBuf, p, 120.0, {});
        const float lowRms = rmsChannel(lowBuf, 0, 2048);

        juce::AudioBuffer<float> hiBuf(2, 4096);
        fillStereoSine(hiBuf, sr, 9000.0, 0.3f);
        fx.reset();
        fx.process(hiBuf, p, 120.0, {});
        const float hiRms = rmsChannel(hiBuf, 0, 2048);

        REQUIRE(lowRms > hiRms * 2.0f);
    }

    SECTION("7. BBD Chorus widens mono input into rich stereo output")
    {
        circular::dsp::FxChainParams p;
        p.chorusBypass = false;
        p.chorusMix = 0.65f;
        p.chorusRateHz = 1.2f;
        p.chorusDepth = 0.7f;
        p.chorusVoices = 4;
        p.chorusWidth = 1.0f;

        juce::AudioBuffer<float> buf(2, 8192);
        fillStereoSine(buf, sr, 330.0, 0.4f);
        fx.reset();
        fx.process(buf, p, 120.0, {});

        double stereoDiff = 0.0;
        for (int i = 2048; i < 8192; ++i)
            stereoDiff += std::abs(buf.getSample(0, i) - buf.getSample(1, i));
        REQUIRE(stereoDiff / 6144.0 > 0.02);
    }

    SECTION("8. Signature Bitrate/SampleRate Degradation warms & darkens melodies")
    {
        circular::dsp::FxChainParams p;
        p.bitcrushBypass = false;
        p.bitcrushMix = 1.0f;
        p.bitcrushBits = 5.0f;
        p.bitcrushSampleRateHz = 4000.0f;
        p.bitcrushPreWarmHz = 2800.0f;
        p.bitcrushPostWarmHz = 1400.0f;
        p.bitcrushDither = 0.35f;

        juce::AudioBuffer<float> lowBuf(2, 4096);
        fillStereoSine(lowBuf, sr, 220.0, 0.4f);
        fx.reset();
        fx.process(lowBuf, p, 120.0, {});
        const float lowRms = rmsChannel(lowBuf, 0, 2048);

        juce::AudioBuffer<float> hiBuf(2, 4096);
        fillStereoSine(hiBuf, sr, 8000.0, 0.4f);
        fx.reset();
        fx.process(hiBuf, p, 120.0, {});
        const float hiRms = rmsChannel(hiBuf, 0, 2048);

        REQUIRE(lowRms > 0.1f);
        REQUIRE(lowRms > hiRms * 5.0f); // Darkened post-filter crushes shrill aliasing!
    }
}

TEST_CASE("M4: LFO modulates Bitrate & Sample Rate through CircularProcessor + Reorderable FX Rack", "[m4][fx][mod]")
{
    auto proc = std::make_unique<circular::CircularProcessor>();
    proc->prepareToPlay(48000.0, 256);
    auto& apvts = proc->getAPVTS();
    auto& graph = proc->getAudioEngine().getRoutingGraph();
    auto& fxChain = proc->getAudioEngine().getEffectsChain();

    setBool(apvts, "fx.bitcrush.bypass", false);
    setFloat(apvts, "fx.bitcrush.mix", 1.0f);
    setFloat(apvts, "fx.bitcrush.bits", 8.0f);
    setFloat(apvts, "fx.bitcrush.sample_rate_hz", 5000.0f);
    setBool(apvts, "lfo2.sync_on", false);
    setBool(apvts, "lfo2.poly_mode", false);
    setFloat(apvts, "lfo2.rate_hz", 6.0f);

    REQUIRE(graph.addOrUpdateModRoute({0u, circular::ModSource::Lfo2, circular::ModDest::FxBitcrushBits, 0.45f, true, true}) > 0u);
    REQUIRE(graph.addOrUpdateModRoute({0u, circular::ModSource::Lfo2, circular::ModDest::FxBitcrushSampleRate, 0.5f, true, true}) > 0u);

    // Reorder FX rack: move BitCrusher first and Delay/Distortion after
    std::array<circular::FxType, circular::kNumFxModules> customOrder{
        circular::FxType::BitCrusher,
        circular::FxType::Distortion,
        circular::FxType::Delay,
        circular::FxType::Reverb,
        circular::FxType::EQ,
        circular::FxType::Crunch,
        circular::FxType::VHS,
        circular::FxType::Chorus
    };
    REQUIRE(fxChain.setOrder(customOrder));
    REQUIRE(fxChain.getOrder() == customOrder);

    const auto orderJson = fxChain.orderToJson();
    fxChain.resetOrderToDefault();
    REQUIRE(fxChain.orderFromJson(orderJson));
    REQUIRE(fxChain.getOrder() == customOrder);

    juce::AudioBuffer<float> buf(2, 256);
    juce::MidiBuffer note;
    note.addEvent(juce::MidiMessage::noteOn(1, 57, 0.85f), 0);
    proc->processBlock(buf, note);

    for (int b = 0; b < 16; ++b)
    {
        juce::MidiBuffer empty;
        proc->processBlock(buf, empty);
        for (int i = 0; i < 256; ++i)
            REQUIRE(std::isfinite(buf.getSample(0, i)));
    }
    REQUIRE(proc->getTelemetry().fxActivity[static_cast<size_t>(circular::FxType::BitCrusher)].load() > 0.01f);
}

TEST_CASE("M4: 60-second silence tail through all 8 FX produces zero denormal creep and zero NaNs", "[m4][fx][stability]")
{
    constexpr double sr = 48000.0;
    circular::dsp::EffectsChain fx;
    fx.prepare(sr, 256);

    circular::dsp::FxChainParams allOn;
    allOn.eqBypass = false;
    allOn.crunchBypass = false;
    allOn.delayBypass = false;
    allOn.delayFeedback = 0.65f;
    allOn.reverbBypass = false;
    allOn.reverbDecaySec = 4.0f;
    allOn.distBypass = false;
    allOn.vhsBypass = false;
    allOn.vhsNoise = 0.0f; // pure silence convergence test
    allOn.chorusBypass = false;
    allOn.bitcrushBypass = false;
    allOn.bitcrushDither = 0.0f;

    juce::AudioBuffer<float> buf(2, 256);
    fillStereoSine(buf, sr, 440.0, 0.5f);
    fx.process(buf, allOn, 120.0, {});

    // Render 60 seconds of silence (48000 * 60 / 256 = 11250 blocks)
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < 11250; ++b)
    {
        buf.clear();
        fx.process(buf, allOn, 120.0, {});
        for (int i = 0; i < 256; i += 64)
        {
            REQUIRE(std::isfinite(buf.getSample(0, i)));
            REQUIRE(std::isfinite(buf.getSample(1, i)));
        }
    }
    const auto t1 = std::chrono::steady_clock::now();
    const double wallSec = std::chrono::duration<double>(t1 - t0).count();

    REQUIRE(buf.getMagnitude(0, 0, 256) < 1.0e-3f);
    REQUIRE(wallSec < 5.0);
}
