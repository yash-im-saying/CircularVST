#include "ParameterInterface.h"
#include "Types.h"

namespace circular
{

namespace
{

constexpr int kParamVersion = 1;

void addFloat(juce::AudioProcessorValueTreeState::ParameterLayout& layout,
              const juce::String& id,
              const juce::String& name,
              float minVal,
              float maxVal,
              float defaultVal,
              float skew = 1.0f,
              const juce::String& label = {})
{
    juce::NormalisableRange<float> range(minVal, maxVal, 0.0f, skew);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{id, kParamVersion},
        name,
        range,
        defaultVal,
        juce::AudioParameterFloatAttributes().withLabel(label)));
}

void addInt(juce::AudioProcessorValueTreeState::ParameterLayout& layout,
            const juce::String& id,
            const juce::String& name,
            int minVal,
            int maxVal,
            int defaultVal)
{
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{id, kParamVersion},
        name,
        minVal,
        maxVal,
        defaultVal));
}

void addBool(juce::AudioProcessorValueTreeState::ParameterLayout& layout,
             const juce::String& id,
             const juce::String& name,
             bool defaultVal)
{
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{id, kParamVersion},
        name,
        defaultVal));
}

void addChoice(juce::AudioProcessorValueTreeState::ParameterLayout& layout,
               const juce::String& id,
               const juce::String& name,
               const juce::StringArray& choices,
               int defaultIdx)
{
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{id, kParamVersion},
        name,
        choices,
        defaultIdx));
}

void addEnvParams(juce::AudioProcessorValueTreeState::ParameterLayout& layout,
                  const char* envKey,
                  const juce::String& prefixName,
                  float defAtkMs,
                  float defDecMs,
                  float defSus,
                  float defRelMs)
{
    addFloat(layout, param_ids::envParam(envKey, "attack_ms"), prefixName + " Attack", 0.5f, 10000.0f, defAtkMs, 0.3f, "ms");
    addFloat(layout, param_ids::envParam(envKey, "decay_ms"), prefixName + " Decay", 1.0f, 10000.0f, defDecMs, 0.3f, "ms");
    addFloat(layout, param_ids::envParam(envKey, "sustain"), prefixName + " Sustain", 0.0f, 1.0f, defSus, 1.0f, "");
    addFloat(layout, param_ids::envParam(envKey, "release_ms"), prefixName + " Release", 1.0f, 15000.0f, defRelMs, 0.3f, "ms");
    addFloat(layout, param_ids::envParam(envKey, "curve"), prefixName + " Curve", -1.0f, 1.0f, 0.25f, 1.0f, "");
}

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout ParameterInterface::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // 1. Global & Voice Management
    addInt(layout, param_ids::kVoiceCount, "Voice Count", 1, kMaxVoices, kDefaultVoices);
    addChoice(layout, param_ids::kPlayMode, "Play Mode", {"Poly", "Mono", "Legato"}, 0);
    addChoice(layout, param_ids::kNotePriority, "Note Priority", {"Last", "Low", "High"}, 0);
    addFloat(layout, param_ids::kGlideMs, "Glide Time", 0.0f, 2000.0f, 0.0f, 0.35f, "ms");
    addChoice(layout, param_ids::kAmpEnvMode, "Amp Env Mode", {"Per-Osc", "Master"}, 0);
    addFloat(layout, param_ids::kMasterGainDb, "Master Gain", -48.0f, 12.0f, -3.0f, 1.0f, "dB");

    // 2. Hardware Calibration Trimpots (Naked View VR1-VR6)
    addFloat(layout, param_ids::kCalPitchDrift, "VR1 Pitch Drift", 0.0f, 1.0f, 0.22f);
    addFloat(layout, param_ids::kCalFilterTol, "VR2 Filter Tolerance", 0.0f, 1.0f, 0.18f);
    addFloat(layout, param_ids::kCalPanSpread, "VR3 Voice Pan Spread", 0.0f, 1.0f, 0.25f);
    addFloat(layout, param_ids::kCalComponentAge, "VR4 Component Aging", 0.0f, 1.0f, 0.20f);
    addFloat(layout, param_ids::kCalNoiseFloor, "VR5 Analog Noise Floor", 0.0f, 1.0f, 0.05f);
    addFloat(layout, param_ids::kCalRailBias, "VR6 Analog Rail Bias", -1.0f, 1.0f, 0.10f);

    // 3. Three Independent Oscillators + Dual Sequential Filters per Oscillator
    const juce::StringArray waveChoices{"Sine", "Saw", "Triangle", "Square PWM", "Wavetable"};
    const juce::StringArray filterTopologies{
        "LP 12dB SVF", "LP 24dB Ladder", "HP 12dB SVF", "HP 24dB SVF",
        "BP 12dB SVF", "Notch", "Peak", "Allpass", "Comb", "Formant Vowel"
    };

    for (int osc = 1; osc <= kNumOscillators; ++osc)
    {
        const juce::String oName = "OSC " + juce::String(osc);
        const int defWave = (osc == 1) ? 1 : ((osc == 2) ? 3 : 2);
        const bool defBypass = (osc == 3);

        addChoice(layout, param_ids::oscParam(osc, "waveform"), oName + " Waveform", waveChoices, defWave);
        addInt(layout, param_ids::oscParam(osc, "octave"), oName + " Octave", -3, 3, (osc == 3) ? -1 : 0);
        addInt(layout, param_ids::oscParam(osc, "semi"), oName + " Semitone", -12, 12, 0);
        addFloat(layout, param_ids::oscParam(osc, "fine_ct"), oName + " Fine Tune", -100.0f, 100.0f, (osc == 2) ? 7.0f : 0.0f, 1.0f, "ct");
        addFloat(layout, param_ids::oscParam(osc, "level_db"), oName + " Level", -60.0f, 6.0f, (osc == 1) ? 0.0f : -3.0f, 2.0f, "dB");
        addFloat(layout, param_ids::oscParam(osc, "pan"), oName + " Pan", -1.0f, 1.0f, (osc == 1) ? -0.15f : ((osc == 2) ? 0.15f : 0.0f));
        addFloat(layout, param_ids::oscParam(osc, "phase"), oName + " Start Phase", 0.0f, 1.0f, 0.0f);
        addFloat(layout, param_ids::oscParam(osc, "shape_pos"), oName + " PWM / WT Pos", 0.0f, 1.0f, 0.5f);
        addFloat(layout, param_ids::oscParam(osc, "drift"), oName + " Drift", 0.0f, 1.0f, 0.25f);
        addBool(layout, param_ids::oscParam(osc, "bypass"), oName + " Bypass", defBypass);

        for (char slot : {'a', 'b'})
        {
            const juce::String fName = "Filter " + juce::String(osc) + juce::String::charToString(slot).toUpperCase();
            const bool isSlotB = (slot == 'b');
            addBool(layout, param_ids::filterParam(osc, slot, "bypass"), fName + " Bypass", isSlotB);
            addChoice(layout, param_ids::filterParam(osc, slot, "topology"), fName + " Topology", filterTopologies, isSlotB ? 8 : 1);
            addFloat(layout, param_ids::filterParam(osc, slot, "cutoff_hz"), fName + " Cutoff", 20.0f, 20000.0f, isSlotB ? 6500.0f : 3200.0f, 0.25f, "Hz");
            addFloat(layout, param_ids::filterParam(osc, slot, "resonance"), fName + " Resonance", 0.0f, 1.0f, 0.22f);
            addFloat(layout, param_ids::filterParam(osc, slot, "drive"), fName + " Drive", 0.0f, 1.0f, 0.12f);
            addFloat(layout, param_ids::filterParam(osc, slot, "key_track"), fName + " Key Track", 0.0f, 1.0f, 0.35f);
            addFloat(layout, param_ids::filterParam(osc, slot, "env_amt"), fName + " Mod Env Amt", -1.0f, 1.0f, isSlotB ? 0.0f : 0.35f);
            addFloat(layout, param_ids::filterParam(osc, slot, "mix"), fName + " Mix", 0.0f, 1.0f, 1.0f);
        }
    }

    // 4. Envelopes (Mode A: 3x Per-Osc Amp, Mode B: 1x Master Amp, plus 2 Mod/Filter ADSRs)
    addEnvParams(layout, "osc1", "Amp Env 1", 12.0f, 650.0f, 0.80f, 520.0f);
    addEnvParams(layout, "osc2", "Amp Env 2", 35.0f, 820.0f, 0.72f, 680.0f);
    addEnvParams(layout, "osc3", "Amp Env 3", 8.0f, 480.0f, 0.85f, 400.0f);
    addEnvParams(layout, "master", "Master Amp Env", 15.0f, 700.0f, 0.78f, 600.0f);
    addEnvParams(layout, "mod1", "Mod Env 1", 8.0f, 550.0f, 0.25f, 420.0f);
    addEnvParams(layout, "mod2", "Mod Env 2", 240.0f, 1400.0f, 0.50f, 950.0f);

    // 5. Master LFOs 1-4
    const juce::StringArray lfoShapes{"Sine", "Triangle", "Saw", "Rev Saw", "Square", "S&H", "Smoothed Random"};
    const juce::StringArray syncDivs{"1/32", "1/16", "1/16T", "1/8", "1/8T", "1/8D", "1/4", "1/4T", "1/4D", "1/2", "1/1", "2/1", "4/1"};

    for (int lfo = 1; lfo <= kNumMasterLfos; ++lfo)
    {
        const juce::String lName = "LFO " + juce::String(lfo);
        addChoice(layout, param_ids::lfoParam(lfo, "shape"), lName + " Shape", lfoShapes, (lfo == 2) ? 6 : 0);
        addFloat(layout, param_ids::lfoParam(lfo, "rate_hz"), lName + " Rate", 0.02f, 40.0f, 0.45f * lfo, 0.35f, "Hz");
        addChoice(layout, param_ids::lfoParam(lfo, "sync_div"), lName + " Sync Div", syncDivs, 6);
        addBool(layout, param_ids::lfoParam(lfo, "sync_on"), lName + " Tempo Sync", false);
        addFloat(layout, param_ids::lfoParam(lfo, "phase"), lName + " Phase", 0.0f, 1.0f, 0.0f);
        addFloat(layout, param_ids::lfoParam(lfo, "fade_ms"), lName + " Fade In", 0.0f, 5000.0f, 0.0f, 0.4f, "ms");
        addBool(layout, param_ids::lfoParam(lfo, "bipolar"), lName + " Bipolar", true);
        addBool(layout, param_ids::lfoParam(lfo, "retrigger"), lName + " Retrigger", false);
        addBool(layout, param_ids::lfoParam(lfo, "poly_mode"), lName + " Per-Voice Phase", (lfo == 1));
    }

    // 6. Master 8-Module Stereo FX Rack
    // EQ
    addBool(layout, param_ids::fxParam("eq", "bypass"), "EQ Bypass", true);
    addFloat(layout, param_ids::fxParam("eq", "mix"), "EQ Mix", 0.0f, 1.0f, 1.0f);
    addFloat(layout, param_ids::fxParam("eq", "hp_hz"), "EQ HP Cut", 20.0f, 1000.0f, 32.0f, 0.3f, "Hz");
    addFloat(layout, param_ids::fxParam("eq", "lp_hz"), "EQ LP Cut", 800.0f, 20000.0f, 18000.0f, 0.3f, "Hz");
    addFloat(layout, param_ids::fxParam("eq", "low_db"), "EQ Low Shelf", -15.0f, 15.0f, 0.0f, 1.0f, "dB");
    addFloat(layout, param_ids::fxParam("eq", "mid_hz"), "EQ Mid Freq", 150.0f, 6000.0f, 900.0f, 0.3f, "Hz");
    addFloat(layout, param_ids::fxParam("eq", "mid_db"), "EQ Mid Gain", -15.0f, 15.0f, 0.0f, 1.0f, "dB");
    addFloat(layout, param_ids::fxParam("eq", "high_db"), "EQ High Shelf", -15.0f, 15.0f, 0.0f, 1.0f, "dB");

    // Crunch
    addBool(layout, param_ids::fxParam("crunch", "bypass"), "Crunch Bypass", true);
    addFloat(layout, param_ids::fxParam("crunch", "mix"), "Crunch Mix", 0.0f, 1.0f, 0.45f);
    addFloat(layout, param_ids::fxParam("crunch", "grit"), "Crunch Grit", 0.0f, 1.0f, 0.35f);
    addFloat(layout, param_ids::fxParam("crunch", "bias"), "Crunch Bias", 0.0f, 1.0f, 0.25f);
    addFloat(layout, param_ids::fxParam("crunch", "tone"), "Crunch Tone", 0.0f, 1.0f, 0.55f);

    // Delay
    addBool(layout, param_ids::fxParam("delay", "bypass"), "Delay Bypass", true);
    addFloat(layout, param_ids::fxParam("delay", "mix"), "Delay Mix", 0.0f, 1.0f, 0.28f);
    addFloat(layout, param_ids::fxParam("delay", "time_ms"), "Delay Time", 10.0f, 2000.0f, 380.0f, 0.4f, "ms");
    addChoice(layout, param_ids::fxParam("delay", "sync_div"), "Delay Sync Div", syncDivs, 5);
    addBool(layout, param_ids::fxParam("delay", "sync_on"), "Delay Sync", true);
    addFloat(layout, param_ids::fxParam("delay", "feedback"), "Delay Feedback", 0.0f, 0.96f, 0.42f);
    addFloat(layout, param_ids::fxParam("delay", "dark_hz"), "Delay Dark Filter", 400.0f, 16000.0f, 3200.0f, 0.3f, "Hz");
    addFloat(layout, param_ids::fxParam("delay", "mod"), "Delay Tape Mod", 0.0f, 1.0f, 0.22f);
    addFloat(layout, param_ids::fxParam("delay", "width"), "Delay Width", 0.0f, 1.0f, 0.75f);

    // Reverb
    addBool(layout, param_ids::fxParam("reverb", "bypass"), "Reverb Bypass", true);
    addFloat(layout, param_ids::fxParam("reverb", "mix"), "Reverb Mix", 0.0f, 1.0f, 0.32f);
    addChoice(layout, param_ids::fxParam("reverb", "space"), "Reverb Space", {"Room", "Hall", "Plate"}, 1);
    addFloat(layout, param_ids::fxParam("reverb", "predelay_ms"), "Reverb Pre-Delay", 0.0f, 200.0f, 24.0f, 0.6f, "ms");
    addFloat(layout, param_ids::fxParam("reverb", "decay"), "Reverb Decay", 0.2f, 20.0f, 3.8f, 0.4f, "s");
    addFloat(layout, param_ids::fxParam("reverb", "damp_hz"), "Reverb Damping", 600.0f, 16000.0f, 3800.0f, 0.3f, "Hz");
    addFloat(layout, param_ids::fxParam("reverb", "width"), "Reverb Width", 0.0f, 1.0f, 0.85f);

    // Distortion
    addBool(layout, param_ids::fxParam("dist", "bypass"), "Distortion Bypass", true);
    addFloat(layout, param_ids::fxParam("dist", "mix"), "Distortion Mix", 0.0f, 1.0f, 0.50f);
    addChoice(layout, param_ids::fxParam("dist", "mode"), "Distortion Mode", {"Overdrive", "Tube Triode", "Fuzz", "Wavefolder"}, 1);
    addFloat(layout, param_ids::fxParam("dist", "drive"), "Distortion Drive", 0.0f, 1.0f, 0.40f);
    addFloat(layout, param_ids::fxParam("dist", "pre_tilt"), "Distortion Pre-Tilt", -1.0f, 1.0f, 0.0f);
    addFloat(layout, param_ids::fxParam("dist", "post_tone"), "Distortion Post-Tone", 0.0f, 1.0f, 0.60f);

    // Vintage VHS / Tape Lo-Fi
    addBool(layout, param_ids::fxParam("vhs", "bypass"), "VHS Tape Bypass", true);
    addFloat(layout, param_ids::fxParam("vhs", "mix"), "VHS Tape Mix", 0.0f, 1.0f, 0.65f);
    addFloat(layout, param_ids::fxParam("vhs", "wow"), "VHS Wow", 0.0f, 1.0f, 0.28f);
    addFloat(layout, param_ids::fxParam("vhs", "flutter"), "VHS Flutter", 0.0f, 1.0f, 0.20f);
    addFloat(layout, param_ids::fxParam("vhs", "sat"), "VHS Tape Saturation", 0.0f, 1.0f, 0.35f);
    addFloat(layout, param_ids::fxParam("vhs", "noise"), "VHS Hiss / Noise", 0.0f, 1.0f, 0.14f);
    addFloat(layout, param_ids::fxParam("vhs", "dropout"), "VHS Dropouts", 0.0f, 1.0f, 0.10f);
    addFloat(layout, param_ids::fxParam("vhs", "softness"), "VHS HF Softness", 0.0f, 1.0f, 0.42f);

    // Chorus
    addBool(layout, param_ids::fxParam("chorus", "bypass"), "Chorus Bypass", true);
    addFloat(layout, param_ids::fxParam("chorus", "mix"), "Chorus Mix", 0.0f, 1.0f, 0.45f);
    addFloat(layout, param_ids::fxParam("chorus", "rate_hz"), "Chorus Rate", 0.05f, 6.0f, 0.42f, 0.4f, "Hz");
    addFloat(layout, param_ids::fxParam("chorus", "depth"), "Chorus Depth", 0.0f, 1.0f, 0.48f);
    addFloat(layout, param_ids::fxParam("chorus", "feedback"), "Chorus Feedback", -0.7f, 0.7f, 0.18f);
    addInt(layout, param_ids::fxParam("chorus", "voices"), "Chorus Voices", 2, 6, 4);
    addFloat(layout, param_ids::fxParam("chorus", "width"), "Chorus Width", 0.0f, 1.0f, 0.85f);

    // Bitrate & Sample-Rate Degradation (Signature Melody-Darkening FX)
    addBool(layout, param_ids::fxParam("bitcrush", "bypass"), "Bit/SR Bypass", true);
    addFloat(layout, param_ids::fxParam("bitcrush", "mix"), "Bit/SR Mix", 0.0f, 1.0f, 0.55f);
    addFloat(layout, param_ids::fxParam("bitcrush", "bits"), "Bit Depth", 2.0f, 24.0f, 12.0f, 0.7f, "bit");
    addFloat(layout, param_ids::fxParam("bitcrush", "sample_rate_hz"), "Sample Rate", 500.0f, 48000.0f, 18000.0f, 0.28f, "Hz");
    addFloat(layout, param_ids::fxParam("bitcrush", "pre_warm_hz"), "Pre-Filter Warmth", 800.0f, 18000.0f, 6500.0f, 0.3f, "Hz");
    addFloat(layout, param_ids::fxParam("bitcrush", "post_warm_hz"), "Post-Filter Darken", 400.0f, 18000.0f, 4200.0f, 0.3f, "Hz");
    addFloat(layout, param_ids::fxParam("bitcrush", "dither"), "Dither / Smoothing", 0.0f, 1.0f, 0.25f);

    return layout;
}

std::vector<juce::String> ParameterInterface::getAllParameterIds()
{
    auto layout = createParameterLayout();
    std::vector<juce::String> ids;
    struct ProbeProcessor final : juce::AudioProcessor
    {
        const juce::String getName() const override { return "Probe"; }
        void prepareToPlay(double, int) override {}
        void releaseResources() override {}
        void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
        juce::AudioProcessorEditor* createEditor() override { return nullptr; }
        bool hasEditor() const override { return false; }
        bool acceptsMidi() const override { return false; }
        bool producesMidi() const override { return false; }
        double getTailLengthSeconds() const override { return 0.0; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram(int) override {}
        const juce::String getProgramName(int) override { return {}; }
        void changeProgramName(int, const juce::String&) override {}
        void getStateInformation(juce::MemoryBlock&) override {}
        void setStateInformation(const void*, int) override {}
    };
    ProbeProcessor probe;
    juce::AudioProcessorValueTreeState apvts(probe, nullptr, "Probe", std::move(layout));
    for (const auto* param : probe.getParameters())
    {
        if (const auto* withId = dynamic_cast<const juce::AudioProcessorParameterWithID*>(param))
            ids.push_back(withId->paramID);
    }
    return ids;
}

} // namespace circular
