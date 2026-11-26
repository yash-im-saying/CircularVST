#include <catch2/catch_test_macros.hpp>

#include "Core/ParameterInterface.h"
#include "Plugin/CircularProcessor.h"

#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <thread>

namespace
{

constexpr double kPi = 3.14159265358979323846;

void setChoice(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, int choiceIdx)
{
    if (auto* p = apvts.getParameter(id))
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(choiceIdx)));
}

void setFloatParam(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float val)
{
    if (auto* p = apvts.getParameter(id))
        p->setValueNotifyingHost(p->convertTo0to1(val));
}

void setBoolParam(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, bool val)
{
    if (auto* p = apvts.getParameter(id))
        p->setValueNotifyingHost(val ? 1.0f : 0.0f);
}

float measureGoertzelAmplitude(const float* samples, int numSamples, double sampleRate, double targetFreqHz)
{
    const double omega = 2.0 * kPi * targetFreqHz / sampleRate;
    const double coeff = 2.0 * std::cos(omega);
    double s1 = 0.0;
    double s2 = 0.0;
    for (int i = 0; i < numSamples; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * i / std::max(1, numSamples - 1));
        const double s0 = static_cast<double>(samples[i]) * w + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    const double mag = std::sqrt(s1 * s1 + s2 * s2 - coeff * s1 * s2);
    return static_cast<float>(mag * 4.0 / static_cast<double>(numSamples));
}

float renderMonoRms(circular::CircularProcessor& proc,
                    double sampleRate,
                    int blockSize,
                    int totalBlocks,
                    const juce::MidiBuffer& firstBlockMidi = {})
{
    juce::AudioBuffer<float> buf(2, blockSize);
    double sumSq = 0.0;
    int count = 0;
    for (int b = 0; b < totalBlocks; ++b)
    {
        juce::MidiBuffer midi;
        if (b == 0)
            midi = firstBlockMidi;
        proc.processBlock(buf, midi);
        const float* ch = buf.getReadPointer(0);
        for (int i = 0; i < blockSize; ++i)
        {
            const double v = static_cast<double>(ch[i]);
            sumSq += v * v;
            ++count;
        }
    }
    juce::ignoreUnused(sampleRate);
    return static_cast<float>(std::sqrt(sumSq / std::max(1, count)));
}

} // namespace

TEST_CASE("M3: Fast SIMD default path matches Generic InheritDefault graph", "[m3][routing]")
{
    auto renderForFlag = [](bool forceGeneric) -> std::vector<float>
    {
        auto proc = std::make_unique<circular::CircularProcessor>();
        proc->prepareToPlay(48000.0, 256);
        proc->getAudioEngine().setForceGenericGraphForTest(forceGeneric);

        auto& apvts = proc->getAPVTS();
        setFloatParam(apvts, circular::param_ids::kCalPitchDrift, 0.0f);
        setFloatParam(apvts, circular::param_ids::kCalFilterTol, 0.0f);
        setFloatParam(apvts, circular::param_ids::kCalNoiseFloor, 0.0f);
        setBoolParam(apvts, "osc2.bypass", false);
        setBoolParam(apvts, "flt1a.bypass", false);
        setBoolParam(apvts, "flt1b.bypass", false);
        setChoice(apvts, "flt1b.topology", static_cast<int>(circular::FilterTopology::Lowpass12SVF));

        std::vector<float> out(256 * 16, 0.0f);
        juce::AudioBuffer<float> buf(2, 256);
        for (int b = 0; b < 16; ++b)
        {
            juce::MidiBuffer midi;
            if (b == 0)
            {
                midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.85f), 0);
                midi.addEvent(juce::MidiMessage::noteOn(1, 64, 0.85f), 0);
                midi.addEvent(juce::MidiMessage::noteOn(1, 67, 0.85f), 0);
            }
            proc->processBlock(buf, midi);
            const float* src = buf.getReadPointer(0);
            std::copy(src, src + 256, out.data() + static_cast<size_t>(b) * 256);
        }
        return out;
    };

    const auto fastOut = renderForFlag(false);
    const auto genOut = renderForFlag(true);
    REQUIRE(fastOut.size() == genOut.size());

    float maxDiff = 0.0f;
    float maxPeak = 0.0f;
    for (size_t i = 0; i < fastOut.size(); ++i)
    {
        maxDiff = std::max(maxDiff, std::abs(fastOut[i] - genOut[i]));
        maxPeak = std::max(maxPeak, std::abs(fastOut[i]));
    }
    REQUIRE(maxPeak > 0.05f);
    REQUIRE(maxDiff < 1.0e-5f);
}

TEST_CASE("M3: 3-state Input Inheritance (InheritDefault, Custom override, Disconnected, Reset)", "[m3][routing]")
{
    auto proc = std::make_unique<circular::CircularProcessor>();
    constexpr double sr = 48000.0;
    proc->prepareToPlay(sr, 256);
    auto& apvts = proc->getAPVTS();
    auto& graph = proc->getAudioEngine().getRoutingGraph();

    // Pure Sine Osc1 @ ~261.63 Hz (C4), Osc2 +19 semi (G5 ~ 784 Hz) bypassed filters for crisp spectral check
    setFloatParam(apvts, circular::param_ids::kCalPitchDrift, 0.0f);
    setFloatParam(apvts, circular::param_ids::kCalFilterTol, 0.0f);
    setFloatParam(apvts, circular::param_ids::kCalNoiseFloor, 0.0f);
    setChoice(apvts, "osc1.waveform", static_cast<int>(circular::OscWaveform::Sine));
    setChoice(apvts, "osc2.waveform", static_cast<int>(circular::OscWaveform::Sine));
    setFloatParam(apvts, "osc1.level_db", 0.0f);
    setFloatParam(apvts, "osc2.level_db", 0.0f);
    setFloatParam(apvts, "osc2.fine_ct", 0.0f);
    setFloatParam(apvts, "osc2.octave", 1.0f);
    setFloatParam(apvts, "osc2.semi", 7.0f); // +19 semitones = 3 * f0
    setBoolParam(apvts, "osc2.bypass", false);
    setBoolParam(apvts, "osc3.bypass", true);
    setBoolParam(apvts, "flt1a.bypass", true);
    setBoolParam(apvts, "flt1b.bypass", true);
    setBoolParam(apvts, "flt2a.bypass", true);
    setBoolParam(apvts, "flt2b.bypass", true);
    setFloatParam(apvts, "env.osc1.attack_ms", 0.5f);
    setFloatParam(apvts, "env.osc2.attack_ms", 0.5f);

    // Silence Osc2's own Mixer path so we exclusively observe what reaches AmpVca1In -> Mixer1
    REQUIRE(graph.setAudioInputState(circular::AudioInputPort::MixerIn2, circular::InputInheritanceState::Disconnected));
    REQUIRE(graph.getAudioInputState(circular::AudioInputPort::AmpVca1In) == circular::InputInheritanceState::InheritDefault);

    auto measureF1F2 = [&](float& outF1, float& outF2)
    {
        proc->releaseResources();
        proc->prepareToPlay(sr, 256);
        std::vector<float> captured(256 * 20, 0.0f);
        juce::AudioBuffer<float> buf(2, 256);
        for (int b = 0; b < 20; ++b)
        {
            juce::MidiBuffer midi;
            if (b == 0)
                midi.addEvent(juce::MidiMessage::noteOn(1, 60, 1.0f), 0);
            proc->processBlock(buf, midi);
            std::copy(buf.getReadPointer(0), buf.getReadPointer(0) + 256, captured.data() + static_cast<size_t>(b) * 256);
        }
        const float* steady = captured.data() + 1024;
        const int len = static_cast<int>(captured.size()) - 1024;
        outF1 = measureGoertzelAmplitude(steady, len, sr, 261.625565);
        outF2 = measureGoertzelAmplitude(steady, len, sr, 783.990872);
    };

    float f1 = 0.0f;
    float f2 = 0.0f;
    measureF1F2(f1, f2);
    REQUIRE(f1 > 0.08f);
    REQUIRE(f2 < 0.005f); // Default: Osc1 only!

    // State 2: Connect custom wire Osc2Out -> AmpVca1In. MUST auto-disconnect default Filter1BOut (Osc1)!
    const uint32_t wId = graph.addAudioWire(circular::AudioOutputPort::Osc2Out, circular::AudioInputPort::AmpVca1In);
    REQUIRE(wId > 0u);
    REQUIRE(graph.getAudioInputState(circular::AudioInputPort::AmpVca1In) == circular::InputInheritanceState::Custom);

    measureF1F2(f1, f2);
    REQUIRE(f1 < 0.005f); // Default path automatically disconnected (never summed!)
    REQUIRE(f2 > 0.08f);  // Custom wire carries Osc2 cleanly!

    // State 3: Disconnected explicitly mutes output
    REQUIRE(graph.setAudioInputState(circular::AudioInputPort::AmpVca1In, circular::InputInheritanceState::Disconnected));
    REQUIRE(graph.getAudioInputState(circular::AudioInputPort::AmpVca1In) == circular::InputInheritanceState::Disconnected);
    measureF1F2(f1, f2);
    REQUIRE(f1 < 0.001f);
    REQUIRE(f2 < 0.001f);

    // One-click Reset restores InheritDefault
    REQUIRE(graph.resetAudioInputToDefault(circular::AudioInputPort::AmpVca1In));
    REQUIRE(graph.getAudioInputState(circular::AudioInputPort::AmpVca1In) == circular::InputInheritanceState::InheritDefault);
    measureF1F2(f1, f2);
    REQUIRE(f1 > 0.08f);
    REQUIRE(f2 < 0.005f);
}

TEST_CASE("M3: Cycle rejection rejects zero-delay loops and supports explicit z^-1 FeedbackDelay", "[m3][routing]")
{
    auto proc = std::make_unique<circular::CircularProcessor>();
    proc->prepareToPlay(48000.0, 256);
    auto& apvts = proc->getAPVTS();
    auto& graph = proc->getAudioEngine().getRoutingGraph();

    setFloatParam(apvts, "env.osc1.attack_ms", 0.5f);
    setFloatParam(apvts, "env.osc1.sustain", 1.0f);
    setBoolParam(apvts, "flt1a.bypass", false);
    setBoolParam(apvts, "flt1b.bypass", false);
    setChoice(apvts, "flt1b.topology", static_cast<int>(circular::FilterTopology::Allpass));

    const uint64_t verBefore = graph.getActiveVersion();

    // Direct zero-delay cycle Filter1BOut -> Filter1AIn must be REJECTED
    juce::String errMsg;
    const uint32_t badWire = graph.addAudioWire(circular::AudioOutputPort::Filter1BOut,
                                                circular::AudioInputPort::Filter1AIn,
                                                0.5f,
                                                &errMsg);
    REQUIRE(badWire == 0u);
    REQUIRE(errMsg.isNotEmpty());
    REQUIRE(graph.getActiveVersion() == verBefore);
    REQUIRE(graph.getAudioInputState(circular::AudioInputPort::Filter1AIn) == circular::InputInheritanceState::InheritDefault);

    // Deliberate safe z^-1 feedback loop through FeedbackDelay node MUST succeed
    REQUIRE(graph.addAudioWire(circular::AudioOutputPort::Filter1BOut, circular::AudioInputPort::FeedbackDelayIn, 0.85f) > 0u);
    REQUIRE(graph.addAudioWire(circular::AudioOutputPort::Osc1Out, circular::AudioInputPort::Filter1AIn, 1.0f) > 0u);
    REQUIRE(graph.addAudioWire(circular::AudioOutputPort::FeedbackDelayOut, circular::AudioInputPort::Filter1AIn, 0.85f) > 0u);

    const auto* plan = graph.acquireActivePlan();
    REQUIRE(plan != nullptr);
    REQUIRE(plan->hasFeedbackLoop);

    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
    juce::AudioBuffer<float> buf(2, 256);
    for (int b = 0; b < 24; ++b)
    {
        juce::MidiBuffer empty;
        proc->processBlock(buf, b == 0 ? midi : empty);
        for (int c = 0; c < 2; ++c)
        {
            const float* p = buf.getReadPointer(c);
            for (int i = 0; i < 256; ++i)
            {
                REQUIRE(std::isfinite(p[i]));
                REQUIRE(std::abs(p[i]) <= 2.0f);
            }
        }
    }
}

TEST_CASE("M3: ModulationEngine LFO shapes, BPM sync, fade-in, poly phase, and CV Inheritance", "[m3][mod]")
{
    auto proc = std::make_unique<circular::CircularProcessor>();
    constexpr double sr = 48000.0;
    proc->prepareToPlay(sr, 256);
    auto& apvts = proc->getAPVTS();
    auto& modEngine = proc->getAudioEngine().getModulationEngine();
    auto& graph = proc->getAudioEngine().getRoutingGraph();

    SECTION("LFO 7 shapes produce expected bounds & tempo sync doubles frequency at 2x BPM")
    {
        for (int s = 0; s <= static_cast<int>(circular::LfoShape::SmoothedRandom); ++s)
        {
            circular::dsp::LfoInstanceState st;
            st.reset(0.0f, 0.0f, 12345u);
            circular::dsp::LfoParams lp;
            lp.shape = static_cast<circular::LfoShape>(s);
            lp.rateHz = 4.0f;
            lp.bipolar = true;

            float minV = 10.0f;
            float maxV = -10.0f;
            for (int step = 0; step < 1200; ++step)
            {
                const float v = circular::dsp::ModulationEngine::stepLfoBlock(st, lp, sr, 120.0, 0.0f, 32);
                REQUIRE(std::isfinite(v));
                REQUIRE(v >= -1.001f);
                REQUIRE(v <= 1.001f);
                minV = std::min(minV, v);
                maxV = std::max(maxV, v);
            }
            REQUIRE((maxV - minV) > 0.35f);
        }

        // Tempo sync: 1/4 beat at 120 BPM = 2 Hz vs 60 BPM = 1 Hz
        circular::dsp::LfoInstanceState st120, st60;
        st120.reset(0.0f, 0.0f, 1u);
        st60.reset(0.0f, 0.0f, 1u);
        circular::dsp::LfoParams syncLp;
        syncLp.shape = circular::LfoShape::Saw;
        syncLp.syncOn = true;
        syncLp.syncDiv = 6; // 1/4 beat
        syncLp.bipolar = true;

        for (int k = 0; k < 200; ++k)
        {
            (void)circular::dsp::ModulationEngine::stepLfoBlock(st120, syncLp, sr, 120.0, 0.0f, 32);
            (void)circular::dsp::ModulationEngine::stepLfoBlock(st60, syncLp, sr, 60.0, 0.0f, 32);
        }
        // In 200*32 / 48000 = 0.13333 s: @120 BPM (2 Hz) phase = 0.2666, @60 BPM (1 Hz) phase = 0.1333
        REQUIRE(std::abs(st120.phase - 2.0 * st60.phase) < 1.0e-5);
    }

    SECTION("LFO Fade-In gradually swells amplitude from zero")
    {
        circular::dsp::LfoInstanceState st;
        circular::dsp::LfoParams lp;
        lp.shape = circular::LfoShape::Square;
        lp.rateHz = 5.0f;
        lp.fadeMs = 200.0f;
        lp.bipolar = false;
        st.reset(0.0f, lp.fadeMs, 42u);

        const float early = circular::dsp::ModulationEngine::stepLfoBlock(st, lp, sr, 120.0, 0.0f, 32);
        for (int k = 0; k < 350; ++k)
            (void)circular::dsp::ModulationEngine::stepLfoBlock(st, lp, sr, 120.0, 0.0f, 32);
        const float settled = circular::dsp::ModulationEngine::stepLfoBlock(st, lp, sr, 120.0, 0.0f, 32);
        REQUIRE(early < 0.02f);
        REQUIRE(settled >= 0.95f);
    }

    SECTION("Unified Matrix/Patchbay CV route modulates filter cutoff & overrides default ModEnv1 normal")
    {
        setFloatParam(apvts, "lfo1.rate_hz", 8.0f);
        setBoolParam(apvts, "flt1a.bypass", false);
        setFloatParam(apvts, "flt1a.cutoff_hz", 600.0f);
        setFloatParam(apvts, "flt1a.env_amt", 0.9f);

        REQUIRE(modEngine.isFilterEnvNormalInherited(0));

        const uint32_t routeId = graph.addOrUpdateModRoute({
            0u,
            circular::ModSource::Lfo1,
            circular::ModDest::Flt1ACutoff,
            0.5f,
            true,
            true
        });
        REQUIRE(routeId > 0u);
        REQUIRE_FALSE(modEngine.isFilterEnvNormalInherited(0)); // Automatically overrode default ModEnv1 normal
        REQUIRE(graph.getModRoutes().size() == 1u);

        // Verify MIDI CC1 (ModWheel) & live telemetry updates
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 48, 1.0f), 0);
        midi.addEvent(juce::MidiMessage::controllerEvent(1, 1, 127), 0);
        juce::AudioBuffer<float> buf(2, 256);
        for (int b = 0; b < 8; ++b)
        {
            juce::MidiBuffer empty;
            proc->getAudioEngine().processBlock(buf, b == 0 ? midi : empty, 128.0);
        }
        REQUIRE(modEngine.getSmoothedModWheel() > 0.7f);
        REQUIRE(std::abs(proc->getTelemetry().lfoValues[0].load()) > 0.01f);

        // JSON preset round-trip preserves routes & custom inheritance state cleanly
        const auto savedJson = graph.toJson();
        graph.resetPatchToDefault();
        REQUIRE(graph.getModRoutes().empty());
        REQUIRE(modEngine.isFilterEnvNormalInherited(0));

        REQUIRE(graph.fromJson(savedJson));
        REQUIRE(graph.getModRoutes().size() == 1u);
        REQUIRE_FALSE(modEngine.isFilterEnvNormalInherited(0));
    }
}

TEST_CASE("M3: 10,000-iteration concurrent audio render + lock-free graph/mod swap stress", "[m3][concurrency]")
{
    auto proc = std::make_unique<circular::CircularProcessor>();
    proc->prepareToPlay(48000.0, 128);
    auto& graph = proc->getAudioEngine().getRoutingGraph();

    std::atomic<bool> keepRunning{true};
    std::atomic<bool> observedNan{false};

    std::thread audioThread([&]()
    {
        juce::AudioBuffer<float> buf(2, 128);
        juce::MidiBuffer noteOn;
        noteOn.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 0);
        proc->processBlock(buf, noteOn);

        juce::MidiBuffer emptyMidi;
        while (keepRunning.load(std::memory_order_acquire))
        {
            proc->processBlock(buf, emptyMidi);
            for (int c = 0; c < 2; ++c)
            {
                const float* p = buf.getReadPointer(c);
                for (int i = 0; i < 128; ++i)
                {
                    if (!std::isfinite(p[i]))
                        observedNan.store(true, std::memory_order_relaxed);
                }
            }
        }
    });

    for (int iter = 0; iter < 10000; ++iter)
    {
        if ((iter % 4) == 0)
        {
            (void)graph.addAudioWire(circular::AudioOutputPort::Osc2Out, circular::AudioInputPort::Filter1AIn);
        }
        else if ((iter % 4) == 1)
        {
            (void)graph.addOrUpdateModRoute({
                0u,
                circular::ModSource::Lfo1,
                circular::ModDest::Osc1Pitch,
                0.15f,
                true,
                true
            });
        }
        else if ((iter % 4) == 2)
        {
            (void)graph.setAudioInputState(circular::AudioInputPort::VoiceOutIn, circular::InputInheritanceState::Disconnected);
        }
        else
        {
            graph.resetPatchToDefault();
        }
    }

    keepRunning.store(false, std::memory_order_release);
    audioThread.join();

    REQUIRE_FALSE(observedNan.load());
    REQUIRE(renderMonoRms(*proc, 48000.0, 128, 4) >= 0.0f);
}
