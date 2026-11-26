#include "FactoryLibrary.h"
#include "../Core/ParameterInterface.h"

namespace circular::state
{

namespace
{

void setParamReal(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float realVal)
{
    if (auto* p = apvts.getParameter(id))
        p->setValueNotifyingHost(p->convertTo0to1(realVal));
}

FactoryPatchSpec makeBase(const std::string& name,
                          const std::string& category,
                          const std::vector<std::string>& tags,
                          const std::string& notes)
{
    FactoryPatchSpec s;
    s.meta.name = name;
    s.meta.author = "Circular Factory";
    s.meta.category = category;
    s.meta.tags = tags;
    s.meta.notes = notes;
    s.meta.lufsTarget = -14.0;
    s.folder = category;

    // Default clean musical base across Osc 1-3 & Filters
    s.oscs[0] = {false, OscWaveform::Saw, "Glass Harmonics", 0, 0, -4.0f, 0.0f, -0.15f, 0.45f, 0.24f};
    s.oscs[1] = {false, OscWaveform::Saw, "Analog Tri-Saw", 0, 0, 5.0f, -2.5f, 0.15f, 0.50f, 0.26f};
    s.oscs[2] = {true, OscWaveform::Triangle, "Sub Octave Growl", -1, 0, 0.0f, -5.0f, 0.0f, 0.50f, 0.20f};

    for (int o = 0; o < 3; ++o)
    {
        s.filters[static_cast<size_t>(o)][0] = {false, FilterTopology::Lowpass24Ladder, 2400.0f, 0.22f, 0.18f, 0.35f, 0.35f, 1.0f};
        s.filters[static_cast<size_t>(o)][1] = {true, FilterTopology::Highpass12SVF, 90.0f, 0.10f, 0.0f, 0.0f, 0.0f, 1.0f};
    }

    s.envs = {{
        {14.0f, 700.0f, 0.72f, 600.0f, 0.25f},  // osc1
        {24.0f, 820.0f, 0.65f, 720.0f, 0.25f},  // osc2
        {10.0f, 600.0f, 0.78f, 520.0f, 0.25f},  // osc3
        {15.0f, 700.0f, 0.75f, 620.0f, 0.25f},  // master
        {8.0f, 650.0f, 0.20f, 450.0f, 0.35f},   // mod1
        {260.0f, 1200.0f, 0.45f, 900.0f, 0.25f} // mod2
    }};

    s.lfos[0] = {LfoShape::Sine, 0.6f, false, 6, 120.0f, true, false, true};
    s.lfos[1] = {LfoShape::SmoothedRandom, 0.25f, false, 6, 0.0f, true, false, false};
    s.lfos[2] = {LfoShape::Triangle, 1.4f, false, 6, 0.0f, true, false, false};
    s.lfos[3] = {LfoShape::Sine, 3.2f, false, 6, 0.0f, true, true, true};
    return s;
}

void applySpecToProcessor(const FactoryPatchSpec& s,
                          PresetManager& pm,
                          engine::AudioEngine& engine,
                          juce::AudioProcessorValueTreeState& apvts)
{
    pm.initDefaultPatch();

    setParamReal(apvts, param_ids::kVoiceCount, static_cast<float>(s.voiceCount));
    setParamReal(apvts, param_ids::kPlayMode, static_cast<float>(static_cast<int>(s.playMode)));
    setParamReal(apvts, param_ids::kGlideMs, s.glideMs);
    setParamReal(apvts, param_ids::kAmpEnvMode, static_cast<float>(static_cast<int>(s.ampEnvMode)));
    setParamReal(apvts, param_ids::kMasterGainDb, s.masterGainDb);

    setParamReal(apvts, param_ids::kCalPitchDrift, s.calDrift);
    setParamReal(apvts, param_ids::kCalFilterTol, s.calFilterTol);
    setParamReal(apvts, param_ids::kCalPanSpread, s.calPanSpread);
    setParamReal(apvts, param_ids::kCalComponentAge, s.calAge);
    setParamReal(apvts, param_ids::kCalNoiseFloor, s.calNoise);
    setParamReal(apvts, param_ids::kCalRailBias, s.calRailBias);

    auto& bank = engine.getWavetableBank();
    for (int o = 0; o < kNumOscillators; ++o)
    {
        const int idx1 = o + 1;
        const auto& os = s.oscs[static_cast<size_t>(o)];
        setParamReal(apvts, param_ids::oscParam(idx1, "bypass"), os.bypass ? 1.0f : 0.0f);
        setParamReal(apvts, param_ids::oscParam(idx1, "waveform"), static_cast<float>(static_cast<int>(os.waveform)));
        setParamReal(apvts, param_ids::oscParam(idx1, "octave"), static_cast<float>(os.octave));
        setParamReal(apvts, param_ids::oscParam(idx1, "semi"), static_cast<float>(os.semi));
        setParamReal(apvts, param_ids::oscParam(idx1, "fine_ct"), os.fineCt);
        setParamReal(apvts, param_ids::oscParam(idx1, "level_db"), os.levelDb);
        setParamReal(apvts, param_ids::oscParam(idx1, "pan"), os.pan);
        setParamReal(apvts, param_ids::oscParam(idx1, "shape_pos"), os.shapePos);
        setParamReal(apvts, param_ids::oscParam(idx1, "drift"), os.drift);

        if (!os.wavetableName.empty())
        {
            if (auto tbl = bank.findTableByNameOrHash(os.wavetableName, {}))
                bank.setSlotTable(o, tbl);
        }

        for (int f = 0; f < kFiltersPerOsc; ++f)
        {
            const char sc = (f == 0) ? 'a' : 'b';
            const auto& fs = s.filters[static_cast<size_t>(o)][static_cast<size_t>(f)];
            setParamReal(apvts, param_ids::filterParam(idx1, sc, "bypass"), fs.bypass ? 1.0f : 0.0f);
            setParamReal(apvts, param_ids::filterParam(idx1, sc, "topology"), static_cast<float>(static_cast<int>(fs.topology)));
            setParamReal(apvts, param_ids::filterParam(idx1, sc, "cutoff_hz"), fs.cutoffHz);
            setParamReal(apvts, param_ids::filterParam(idx1, sc, "resonance"), fs.res);
            setParamReal(apvts, param_ids::filterParam(idx1, sc, "drive"), fs.drive);
            setParamReal(apvts, param_ids::filterParam(idx1, sc, "key_track"), fs.keyTrack);
            setParamReal(apvts, param_ids::filterParam(idx1, sc, "env_amt"), fs.envAmt);
            setParamReal(apvts, param_ids::filterParam(idx1, sc, "mix"), fs.mix);
        }
    }

    const char* envKeys[6] = {"osc1", "osc2", "osc3", "master", "mod1", "mod2"};
    for (int e = 0; e < 6; ++e)
    {
        const auto& es = s.envs[static_cast<size_t>(e)];
        setParamReal(apvts, param_ids::envParam(envKeys[e], "attack_ms"), es.attackMs);
        setParamReal(apvts, param_ids::envParam(envKeys[e], "decay_ms"), es.decayMs);
        setParamReal(apvts, param_ids::envParam(envKeys[e], "sustain"), es.sustain);
        setParamReal(apvts, param_ids::envParam(envKeys[e], "release_ms"), es.releaseMs);
        setParamReal(apvts, param_ids::envParam(envKeys[e], "curve"), es.curve);
    }

    for (int l = 0; l < kNumMasterLfos; ++l)
    {
        const int idx1 = l + 1;
        const auto& ls = s.lfos[static_cast<size_t>(l)];
        setParamReal(apvts, param_ids::lfoParam(idx1, "shape"), static_cast<float>(static_cast<int>(ls.shape)));
        setParamReal(apvts, param_ids::lfoParam(idx1, "rate_hz"), ls.rateHz);
        setParamReal(apvts, param_ids::lfoParam(idx1, "sync_on"), ls.syncOn ? 1.0f : 0.0f);
        setParamReal(apvts, param_ids::lfoParam(idx1, "sync_div"), static_cast<float>(ls.syncDiv));
        setParamReal(apvts, param_ids::lfoParam(idx1, "fade_ms"), ls.fadeMs);
        setParamReal(apvts, param_ids::lfoParam(idx1, "bipolar"), ls.bipolar ? 1.0f : 0.0f);
        setParamReal(apvts, param_ids::lfoParam(idx1, "retrigger"), ls.retrig ? 1.0f : 0.0f);
        setParamReal(apvts, param_ids::lfoParam(idx1, "poly_mode"), ls.poly ? 1.0f : 0.0f);
    }

    setParamReal(apvts, param_ids::fxParam("eq", "bypass"), s.eqOn ? 0.0f : 1.0f);
    setParamReal(apvts, param_ids::fxParam("eq", "hp_hz"), s.eqHpHz);
    setParamReal(apvts, param_ids::fxParam("eq", "low_db"), s.eqLowDb);
    setParamReal(apvts, param_ids::fxParam("eq", "mid_hz"), s.eqMidHz);
    setParamReal(apvts, param_ids::fxParam("eq", "mid_db"), s.eqMidDb);
    setParamReal(apvts, param_ids::fxParam("eq", "high_db"), s.eqHighDb);

    setParamReal(apvts, param_ids::fxParam("crunch", "bypass"), s.crunchOn ? 0.0f : 1.0f);
    setParamReal(apvts, param_ids::fxParam("crunch", "grit"), s.crunchGrit);
    setParamReal(apvts, param_ids::fxParam("crunch", "mix"), s.crunchMix);

    setParamReal(apvts, param_ids::fxParam("delay", "bypass"), s.delayOn ? 0.0f : 1.0f);
    setParamReal(apvts, param_ids::fxParam("delay", "mix"), s.delayMix);
    setParamReal(apvts, param_ids::fxParam("delay", "sync_on"), 0.0f);
    setParamReal(apvts, param_ids::fxParam("delay", "time_ms"), s.delayTimeMs);
    setParamReal(apvts, param_ids::fxParam("delay", "feedback"), s.delayFb);
    setParamReal(apvts, param_ids::fxParam("delay", "dark_hz"), s.delayDarkHz);

    setParamReal(apvts, param_ids::fxParam("reverb", "bypass"), s.reverbOn ? 0.0f : 1.0f);
    setParamReal(apvts, param_ids::fxParam("reverb", "space"), static_cast<float>(static_cast<int>(s.revSpace)));
    setParamReal(apvts, param_ids::fxParam("reverb", "mix"), s.revMix);
    setParamReal(apvts, param_ids::fxParam("reverb", "decay"), s.revDecay);
    setParamReal(apvts, param_ids::fxParam("reverb", "damp_hz"), s.revDampHz);

    setParamReal(apvts, param_ids::fxParam("dist", "bypass"), s.distOn ? 0.0f : 1.0f);
    setParamReal(apvts, param_ids::fxParam("dist", "mode"), static_cast<float>(static_cast<int>(s.distMode)));
    setParamReal(apvts, param_ids::fxParam("dist", "drive"), s.distDrive);
    setParamReal(apvts, param_ids::fxParam("dist", "mix"), s.distMix);

    setParamReal(apvts, param_ids::fxParam("vhs", "bypass"), s.vhsOn ? 0.0f : 1.0f);
    setParamReal(apvts, param_ids::fxParam("vhs", "wow"), s.vhsWow);
    setParamReal(apvts, param_ids::fxParam("vhs", "flutter"), s.vhsFlutter);
    setParamReal(apvts, param_ids::fxParam("vhs", "sat"), s.vhsSat);
    setParamReal(apvts, param_ids::fxParam("vhs", "noise"), s.vhsNoise);
    setParamReal(apvts, param_ids::fxParam("vhs", "softness"), s.vhsSoftness);
    setParamReal(apvts, param_ids::fxParam("vhs", "mix"), s.vhsMix);

    setParamReal(apvts, param_ids::fxParam("chorus", "bypass"), s.chorusOn ? 0.0f : 1.0f);
    setParamReal(apvts, param_ids::fxParam("chorus", "rate_hz"), s.chorusRate);
    setParamReal(apvts, param_ids::fxParam("chorus", "depth"), s.chorusDepth);
    setParamReal(apvts, param_ids::fxParam("chorus", "mix"), s.chorusMix);

    setParamReal(apvts, param_ids::fxParam("bitcrush", "bypass"), s.bitOn ? 0.0f : 1.0f);
    setParamReal(apvts, param_ids::fxParam("bitcrush", "bits"), s.bitBits);
    setParamReal(apvts, param_ids::fxParam("bitcrush", "sample_rate_hz"), s.bitSrHz);
    setParamReal(apvts, param_ids::fxParam("bitcrush", "pre_warm_hz"), s.bitPreHz);
    setParamReal(apvts, param_ids::fxParam("bitcrush", "post_warm_hz"), s.bitPostHz);
    setParamReal(apvts, param_ids::fxParam("bitcrush", "mix"), s.bitMix);

    if (s.hasCustomFxOrder)
        (void)engine.getEffectsChain().setOrder(s.fxOrder);

    auto& g = engine.getRoutingGraph();
    for (const auto& w : s.audioWires)
        (void)g.addAudioWire(w.src, w.dst, w.gain);
    for (const auto& r : s.modRoutes)
        (void)g.addOrUpdateModRoute(r);
}

} // namespace

std::vector<FactoryPatchSpec> FactoryLibrary::getAllFactorySpecs()
{
    std::vector<FactoryPatchSpec> out;

    // 1. Dark Ambient Keys (4)
    {
        auto p = makeBase("Amber Cathedral", "Dark Ambient Keys", {"dark", "ambient", "keys", "vhs"}, "Flagship Circular dark tape-keys drenched in cathedral reverb");
        p.oscs[0] = {false, OscWaveform::Wavetable, "Glass Harmonics", 0, 0, -5.0f, -1.0f, -0.25f, 0.25f, 0.35f};
        p.oscs[1] = {false, OscWaveform::Triangle, "Submerged Tape", 0, 0, 6.0f, -3.0f, 0.25f, 0.4f, 0.38f};
        p.oscs[2] = {false, OscWaveform::Sine, "", -1, 0, 0.0f, -7.0f, 0.0f, 0.5f, 0.15f};
        p.filters[0][0].cutoffHz = 1150.0f; p.filters[0][0].envAmt = 0.42f;
        p.envs[0] = {45.0f, 1600.0f, 0.35f, 1400.0f, 0.4f};
        p.envs[1] = {120.0f, 2200.0f, 0.50f, 1900.0f, 0.3f};
        p.vhsOn = true; p.vhsWow = 0.32f; p.vhsSoftness = 0.58f;
        p.reverbOn = true; p.revDecay = 7.5f; p.revMix = 0.48f; p.revDampHz = 2200.0f;
        p.modRoutes.push_back({0u, ModSource::Lfo2, ModDest::Osc1Shape, 0.25f, true, true});
        out.push_back(p);
    }
    {
        auto p = makeBase("Submerged Felt", "Dark Ambient Keys", {"felt", "dark", "lofi"}, "Muted felt piano degraded cleanly through pre/post bitcrusher");
        p.oscs[0] = {false, OscWaveform::Wavetable, "Submerged Tape", 0, 0, 0.0f, 0.0f, -0.1f, 0.3f, 0.25f};
        p.oscs[1] = {false, OscWaveform::Sine, "", 1, 0, 4.0f, -10.0f, 0.1f, 0.5f, 0.30f};
        p.filters[0][0].cutoffHz = 950.0f; p.filters[0][0].res = 0.14f;
        p.bitOn = true; p.bitBits = 8.0f; p.bitSrHz = 8500.0f; p.bitPreHz = 3200.0f; p.bitPostHz = 1800.0f; p.bitMix = 0.45f;
        p.reverbOn = true; p.revDecay = 4.2f; p.revMix = 0.36f;
        p.modRoutes.push_back({0u, ModSource::Lfo1, ModDest::FxBitcrushSampleRate, 0.22f, true, true});
        out.push_back(p);
    }
    {
        auto p = makeBase("Vesper Tape Keys", "Dark Ambient Keys", {"vesper", "tape", "melancholy"}, "Slow attack ambient keys with BBD echo");
        p.oscs[0].waveform = OscWaveform::SquarePWM; p.oscs[0].shapePos = 0.28f;
        p.filters[0][0].cutoffHz = 1400.0f;
        p.vhsOn = true; p.vhsWow = 0.38f; p.delayOn = true; p.delayMix = 0.32f; p.delayTimeMs = 420.0f;
        p.reverbOn = true; p.revMix = 0.38f;
        out.push_back(p);
    }
    {
        auto p = makeBase("Ashen Celeste", "Dark Ambient Keys", {"celeste", "dark", "bell"}, "Dusty iron celesta softened with VHS & reverb");
        p.oscs[0] = {false, OscWaveform::Wavetable, "Metallic Mallet", 1, 0, 0.0f, -2.0f, -0.2f, 0.2f, 0.3f};
        p.oscs[1] = {false, OscWaveform::Sine, "", 0, 0, 0.0f, -1.0f, 0.2f, 0.5f, 0.2f};
        p.filters[0][0].cutoffHz = 2200.0f;
        p.envs[0] = {5.0f, 950.0f, 0.12f, 800.0f, 0.5f};
        p.vhsOn = true; p.chorusOn = true; p.reverbOn = true;
        out.push_back(p);
    }

    // 2. Pads (4)
    {
        auto p = makeBase("Velvet Prophet Pad", "Pads", {"analog", "warm", "prophet"}, "Lush detuned analog saw pad with wide chorus");
        p.ampEnvMode = AmpEnvMode::Master;
        p.envs[3] = {520.0f, 1800.0f, 0.85f, 1800.0f, 0.15f};
        p.filters[0][0].cutoffHz = 1650.0f; p.filters[1][0].cutoffHz = 1720.0f;
        p.chorusOn = true; p.chorusDepth = 0.6f; p.reverbOn = true; p.revDecay = 5.5f;
        out.push_back(p);
    }
    {
        auto p = makeBase("Cathedral Brass Swell", "Pads", {"brass", "swell", "cinematic"}, "Slow brass pad morphing harmonics");
        p.ampEnvMode = AmpEnvMode::Master;
        p.oscs[0] = {false, OscWaveform::Wavetable, "Warm Brass", 0, 0, -6.0f, -1.0f, -0.3f, 0.2f, 0.32f};
        p.oscs[1] = {false, OscWaveform::Wavetable, "Warm Brass", 0, 0, 6.0f, -1.0f, 0.3f, 0.7f, 0.32f};
        p.envs[3] = {780.0f, 2000.0f, 0.78f, 2100.0f, 0.2f};
        p.reverbOn = true; p.revDecay = 8.0f; p.revMix = 0.45f;
        p.modRoutes.push_back({0u, ModSource::ModEnv2, ModDest::Osc1Shape, 0.55f, false, true});
        out.push_back(p);
    }
    {
        auto p = makeBase("Slow Tape Drift", "Pads", {"lofi", "pad", "ambient"}, "Drifting VHS chord pad with darkened bit-shimmer");
        p.envs[0] = {650.0f, 2200.0f, 0.8f, 2200.0f, 0.2f};
        p.envs[1] = {850.0f, 2500.0f, 0.75f, 2400.0f, 0.2f};
        p.vhsOn = true; p.vhsWow = 0.45f; p.bitOn = true; p.bitBits = 9.0f; p.bitPostHz = 2100.0f;
        p.reverbOn = true; p.revMix = 0.46f;
        out.push_back(p);
    }
    {
        auto p = makeBase("Misty Spectral Cloud", "Pads", {"spectral", "evolving"}, "Morphing spectral wavetable pad with formant filter B");
        p.oscs[0] = {false, OscWaveform::Wavetable, "Spectral Pad", 0, 0, 0.0f, -1.0f, -0.2f, 0.3f, 0.3f};
        p.filters[0][1] = {false, FilterTopology::FormantVowel, 420.0f, 0.45f, 0.1f, 0.2f, 0.25f, 0.65f};
        p.envs[0] = {900.0f, 2400.0f, 0.85f, 2500.0f, 0.2f};
        p.reverbOn = true; p.revDecay = 9.0f;
        p.modRoutes.push_back({0u, ModSource::Lfo1, ModDest::Osc1Shape, 0.6f, true, true});
        out.push_back(p);
    }

    // 3. Leads (4)
    {
        auto p = makeBase("Oberheim Silk Lead", "Leads", {"lead", "legato", "analog"}, "Expressive legato dual-saw lead with tape delay");
        p.playMode = PlayMode::Legato; p.glideMs = 55.0f; p.ampEnvMode = AmpEnvMode::Master;
        p.envs[3] = {8.0f, 500.0f, 0.85f, 280.0f, 0.2f};
        p.filters[0][0].cutoffHz = 3600.0f; p.filters[0][0].res = 0.35f; p.filters[0][0].drive = 0.32f;
        p.delayOn = true; p.delayMix = 0.24f; p.reverbOn = true; p.revMix = 0.20f;
        p.modRoutes.push_back({0u, ModSource::ModWheel, ModDest::Flt1ACutoff, 0.4f, false, true});
        out.push_back(p);
    }
    {
        auto p = makeBase("Overdriven Sync Mono", "Leads", {"gritty", "sync", "mono"}, "Biting Prophet sync lead through tube distortion");
        p.playMode = PlayMode::Mono; p.glideMs = 35.0f; p.ampEnvMode = AmpEnvMode::Master;
        p.oscs[0] = {false, OscWaveform::Wavetable, "Prophet Sync", 0, 0, 0.0f, 0.0f, 0.0f, 0.2f, 0.2f};
        p.oscs[1].bypass = true;
        p.distOn = true; p.distMode = DistortionMode::TubeTriode; p.distDrive = 0.45f; p.distMix = 0.4f;
        p.modRoutes.push_back({0u, ModSource::ModEnv1, ModDest::Osc1Shape, 0.65f, false, true});
        out.push_back(p);
    }
    {
        auto p = makeBase("Nostalgic Tape Lead", "Leads", {"tape", "lofi", "lead"}, "Warm melancholic square-PWM lead");
        p.playMode = PlayMode::Legato; p.glideMs = 42.0f; p.oscs[0].waveform = OscWaveform::SquarePWM;
        p.vhsOn = true; p.vhsWow = 0.3f; p.delayOn = true; p.delayMix = 0.3f;
        out.push_back(p);
    }
    {
        auto p = makeBase("Acid Ladder Bite", "Leads", {"resonant", "ladder", "gritty"}, "High-resonance 24dB Ladder mono lead");
        p.playMode = PlayMode::Mono; p.oscs[0] = {false, OscWaveform::Wavetable, "Resonant Sweep", 0, 0, 0.0f, 0.0f, 0.0f, 0.4f, 0.15f};
        p.filters[0][0] = {false, FilterTopology::Lowpass24Ladder, 880.0f, 0.72f, 0.55f, 0.5f, 0.65f, 1.0f};
        p.crunchOn = true; p.crunchGrit = 0.5f; p.crunchMix = 0.45f;
        out.push_back(p);
    }

    // 4. Basses (4)
    {
        auto p = makeBase("Submerged Reese", "Basses", {"reese", "sub", "warm"}, "Thick detuned dual-saw bass with crunch preamp");
        p.playMode = PlayMode::Mono; p.glideMs = 45.0f; p.ampEnvMode = AmpEnvMode::Master;
        p.oscs[0].octave = -1; p.oscs[0].fineCt = -14.0f; p.oscs[1].octave = -1; p.oscs[1].fineCt = 14.0f;
        p.oscs[2].bypass = false; p.oscs[2].waveform = OscWaveform::Sine; p.oscs[2].octave = -1;
        p.filters[0][0].cutoffHz = 750.0f; p.filters[1][0].cutoffHz = 780.0f;
        p.crunchOn = true; p.crunchGrit = 0.45f; p.crunchMix = 0.45f;
        out.push_back(p);
    }
    {
        auto p = makeBase("Punchy Analog Sub", "Basses", {"sub", "punchy", "clean"}, "Snappy sub octave growl bass");
        p.playMode = PlayMode::Mono; p.ampEnvMode = AmpEnvMode::Master;
        p.oscs[0] = {false, OscWaveform::Wavetable, "Sub Octave Growl", -1, 0, 0.0f, 0.0f, 0.0f, 0.35f, 0.12f};
        p.oscs[1].bypass = true;
        p.envs[3] = {2.0f, 380.0f, 0.65f, 160.0f, 0.45f};
        p.filters[0][0].cutoffHz = 620.0f; p.filters[0][0].drive = 0.35f; p.filters[0][0].envAmt = 0.55f;
        out.push_back(p);
    }
    {
        auto p = makeBase("Growl Comb Bass", "Basses", {"comb", "gritty", "bass"}, "Series Ladder into Comb resonant bass");
        p.playMode = PlayMode::Mono; p.oscs[0].octave = -1; p.oscs[1].octave = -1;
        p.filters[0][1] = {false, FilterTopology::Comb, 220.0f, 0.58f, 0.3f, 0.9f, 0.0f, 0.45f};
        p.distOn = true; p.distDrive = 0.32f;
        out.push_back(p);
    }
    {
        auto p = makeBase("Jupiter PWM Bass", "Basses", {"pwm", "vintage", "bass"}, "Rich modulated square PWM vintage bass");
        p.playMode = PlayMode::Mono; p.oscs[0].waveform = OscWaveform::SquarePWM; p.oscs[0].octave = -1;
        p.oscs[1].waveform = OscWaveform::Saw; p.oscs[1].octave = -1;
        p.chorusOn = true; p.chorusMix = 0.3f;
        p.modRoutes.push_back({0u, ModSource::Lfo1, ModDest::Osc1Shape, 0.35f, true, true});
        out.push_back(p);
    }

    // 5. Bells (3)
    for (const auto& [name, wt, cut, bitOn] : std::vector<std::tuple<std::string, std::string, float, bool>>{
             {"Glass Vespers", "Glass Harmonics", 5200.0f, false},
             {"Hollow Iron Bell", "Hollow Bell FM", 3800.0f, false},
             {"Bit-Warm Chime", "Metallic Mallet", 4200.0f, true}})
    {
        auto p = makeBase(name, "Bells", {"bell", "crystalline", "harmonic"}, "Harmonic bell with long expressive decay");
        p.oscs[0] = {false, OscWaveform::Wavetable, wt, 1, 0, -2.0f, 0.0f, -0.2f, 0.4f, 0.18f};
        p.oscs[1] = {false, OscWaveform::Sine, "", 2, 0, 2.0f, -6.0f, 0.2f, 0.5f, 0.2f};
        p.filters[0][0].cutoffHz = cut;
        p.envs[0] = {2.0f, 1850.0f, 0.05f, 1600.0f, 0.6f};
        p.envs[1] = {2.0f, 1200.0f, 0.02f, 1100.0f, 0.6f};
        p.bitOn = bitOn; p.bitBits = 9.0f; p.bitPostHz = 2800.0f;
        p.reverbOn = true; p.revSpace = ReverbSpace::Hall; p.revDecay = 5.0f; p.revMix = 0.42f;
        out.push_back(p);
    }

    // 6. Brass & Winds (3)
    for (const auto& [name, wt, atk, rev] : std::vector<std::tuple<std::string, std::string, float, float>>{
             {"Warm Oberheim Brass", "Warm Brass", 38.0f, 0.28f},
             {"Tarnished Horn", "Analog Tri-Saw", 75.0f, 0.36f},
             {"Breath Flutewind", "Submerged Tape", 110.0f, 0.42f}})
    {
        auto p = makeBase(name, "Brass & Winds", {"brass", "horn", "analog"}, "Analog horn envelope puff with lush width");
        p.oscs[0] = {false, OscWaveform::Wavetable, wt, 0, 0, -5.0f, 0.0f, -0.15f, 0.35f, 0.3f};
        p.oscs[1] = {false, OscWaveform::Saw, "", 0, 0, 5.0f, -3.5f, 0.15f, 0.5f, 0.32f};
        p.envs[0] = {atk, 620.0f, 0.78f, 380.0f, 0.25f};
        p.envs[1] = {atk * 1.2f, 700.0f, 0.72f, 420.0f, 0.25f};
        p.filters[0][0].cutoffHz = 1850.0f; p.filters[0][0].envAmt = 0.48f;
        p.reverbOn = true; p.revMix = rev; p.vhsOn = true; p.vhsMix = 0.3f;
        out.push_back(p);
    }

    // 7. Keys (3)
    for (const auto& [name, wf, cut] : std::vector<std::tuple<std::string, OscWaveform, float>>{
             {"Wood & Brass Tine", OscWaveform::Triangle, 3100.0f},
             {"Worn Clavinet", OscWaveform::SquarePWM, 4400.0f},
             {"Poly Console Comp", OscWaveform::Saw, 2600.0f}})
    {
        auto p = makeBase(name, "Keys", {"keys", "vintage", "comp"}, "Playable vintage keyboard voice");
        p.oscs[0].waveform = wf; p.oscs[0].shapePos = 0.22f;
        p.filters[0][0].cutoffHz = cut;
        p.envs[0] = {3.0f, 650.0f, 0.28f, 320.0f, 0.45f};
        p.crunchOn = true; p.crunchMix = 0.28f; p.chorusOn = true; p.chorusMix = 0.32f;
        out.push_back(p);
    }

    // 8. Piano (3)
    for (const auto& [name, cut, vhs] : std::vector<std::tuple<std::string, float, bool>>{
             {"Felt Studio Upright", 1900.0f, false},
             {"Dark Tape Upright", 1450.0f, true},
             {"Chamber Resonant Grand", 2900.0f, false}})
    {
        auto p = makeBase(name, "Piano", {"piano", "felt", "acoustic-style"}, "Warm hammer decay and body filtering");
        p.oscs[0] = {false, OscWaveform::Wavetable, "Analog Tri-Saw", 0, 0, -2.0f, 0.0f, -0.15f, 0.28f, 0.22f};
        p.oscs[1] = {false, OscWaveform::Triangle, "", 1, 0, 3.0f, -8.0f, 0.15f, 0.5f, 0.25f};
        p.filters[0][0].cutoffHz = cut; p.filters[0][0].keyTrack = 0.65f; p.filters[0][0].envAmt = 0.42f;
        p.envs[0] = {2.0f, 1500.0f, 0.12f, 620.0f, 0.55f};
        p.envs[1] = {2.0f, 950.0f, 0.08f, 450.0f, 0.55f};
        p.vhsOn = vhs; p.reverbOn = true; p.revSpace = ReverbSpace::Room; p.revMix = 0.28f;
        out.push_back(p);
    }

    // 9. Electric Piano (3)
    for (const auto& [name, wt, chMix] : std::vector<std::tuple<std::string, std::string, float>>{
             {"Dyno Crystal EP", "Glass Harmonics", 0.45f},
             {"Lo-Fi VHS EP", "Submerged Tape", 0.35f},
             {"Warm Chorused EP", "Metallic Mallet", 0.55f}})
    {
        auto p = makeBase(name, "Electric Piano", {"ep", "tine", "chorus"}, "Expressive velocity-reactive electric piano");
        p.oscs[0] = {false, OscWaveform::Wavetable, wt, 0, 0, 0.0f, 0.0f, 0.0f, 0.32f, 0.18f};
        p.oscs[1] = {false, OscWaveform::Sine, "", 2, 0, 0.0f, -11.0f, 0.0f, 0.5f, 0.15f};
        p.envs[0] = {2.0f, 1400.0f, 0.24f, 480.0f, 0.5f};
        p.envs[1] = {1.5f, 380.0f, 0.0f, 180.0f, 0.6f};
        p.chorusOn = true; p.chorusMix = chMix; p.reverbOn = true; p.revMix = 0.25f;
        out.push_back(p);
    }

    // 10. Rhodes (3)
    for (const auto& [name, grit, vhs] : std::vector<std::tuple<std::string, bool, bool>>{
             {"Suitcase 73 Tremolo", false, false},
             {"Barky Overdrive 73", true, false},
             {"Dark Tape Suitcase", false, true}})
    {
        auto p = makeBase(name, "Rhodes", {"rhodes", "suitcase", "tine"}, "Classic 73 tine bark with stereo autopan/tremolo");
        p.oscs[0] = {false, OscWaveform::Sine, "", 0, 0, 0.0f, 0.5f, -0.1f, 0.5f, 0.15f};
        p.oscs[1] = {false, OscWaveform::Wavetable, "Metallic Mallet", 1, 0, 2.0f, -9.0f, 0.1f, 0.25f, 0.2f};
        p.envs[0] = {3.0f, 1650.0f, 0.22f, 520.0f, 0.5f};
        p.crunchOn = grit; p.crunchGrit = 0.55f; p.crunchMix = 0.5f;
        p.vhsOn = vhs; p.chorusOn = true; p.chorusMix = 0.42f;
        p.lfos[0] = {LfoShape::Sine, 4.2f, false, 6, 0.0f, true, false, false};
        p.modRoutes.push_back({0u, ModSource::Lfo1, ModDest::Osc1Pan, 0.45f, true, true});
        out.push_back(p);
    }

    // 11. Choir (3)
    for (const auto& [name, cut, vhs] : std::vector<std::tuple<std::string, float, bool>>{
             {"Cathedral Aah Choir", 520.0f, false},
             {"Tape Mellotron Voices", 680.0f, true},
             {"Spectral Formant Vox", 920.0f, false}})
    {
        auto p = makeBase(name, "Choir", {"choir", "formant", "vocal"}, "Formant-filtered vocal ensemble pad");
        p.oscs[0] = {false, OscWaveform::Wavetable, "Vocal Formant", 0, 0, -6.0f, 0.0f, -0.25f, 0.45f, 0.28f};
        p.oscs[1] = {false, OscWaveform::Wavetable, "Vocal Formant", 0, 0, 6.0f, -1.0f, 0.25f, 0.55f, 0.30f};
        p.filters[0][1] = {false, FilterTopology::FormantVowel, cut, 0.55f, 0.1f, 0.15f, 0.2f, 0.85f};
        p.envs[0] = {360.0f, 1600.0f, 0.85f, 1400.0f, 0.2f};
        p.envs[1] = {420.0f, 1600.0f, 0.82f, 1400.0f, 0.2f};
        p.vhsOn = vhs; p.reverbOn = true; p.revDecay = 6.2f; p.revMix = 0.48f;
        out.push_back(p);
    }

    // 12. Organ (3)
    for (const auto& [name, shapePos, vhs] : std::vector<std::tuple<std::string, float, bool>>{
             {"Drawbar Cathedral", 0.2f, false},
             {"Rotary Chorus B3", 0.65f, false},
             {"VHS Farfisa Lo-Fi", 0.85f, true}})
    {
        auto p = makeBase(name, "Organ", {"organ", "drawbar", "rotary"}, "Gated sustained drawbar organ");
        p.ampEnvMode = AmpEnvMode::Master;
        p.oscs[0] = {false, OscWaveform::Wavetable, "Drawbar Organ", 0, 0, 0.0f, 0.0f, -0.1f, shapePos, 0.15f};
        p.oscs[1] = {false, OscWaveform::Triangle, "", 1, 0, 4.0f, -7.0f, 0.1f, 0.5f, 0.15f};
        p.envs[3] = {5.0f, 120.0f, 0.96f, 65.0f, 0.1f};
        p.chorusOn = true; p.chorusRate = 3.8f; p.chorusDepth = 0.55f; p.chorusMix = 0.45f;
        p.vhsOn = vhs; p.reverbOn = true; p.revMix = 0.30f;
        out.push_back(p);
    }

    // 13. Dark Textures (4)
    {
        auto p = makeBase("Broken Bit-Tape", "Dark Textures", {"bitcrusher", "lfo", "lofi"}, "Slowly shifting Bit/SR degradation through dark filtering");
        p.oscs[0] = {false, OscWaveform::Wavetable, "Submerged Tape", 0, 0, 0.0f, 0.0f, -0.2f, 0.5f, 0.45f};
        p.envs[0] = {800.0f, 2500.0f, 0.78f, 2800.0f, 0.2f};
        p.bitOn = true; p.bitBits = 6.0f; p.bitSrHz = 4800.0f; p.bitPreHz = 2800.0f; p.bitPostHz = 1500.0f; p.bitMix = 0.78f;
        p.vhsOn = true; p.reverbOn = true; p.revDecay = 8.5f; p.revMix = 0.52f;
        p.modRoutes.push_back({0u, ModSource::Lfo1, ModDest::FxBitcrushSampleRate, 0.45f, true, true});
        p.modRoutes.push_back({0u, ModSource::Lfo2, ModDest::FxBitcrushBits, 0.35f, true, true});
        out.push_back(p);
    }
    {
        auto p = makeBase("Oxblood Feedback Drone", "Dark Textures", {"feedback", "patchbay", "drone"}, "Custom z^-1 Patchbay feedback drone into Filter A");
        p.oscs[0] = {false, OscWaveform::Wavetable, "Dark Bowed String", -1, 0, 0.0f, -2.0f, 0.0f, 0.4f, 0.4f};
        p.envs[0] = {900.0f, 2000.0f, 0.85f, 2600.0f, 0.2f};
        p.filters[0][1] = {false, FilterTopology::Allpass, 620.0f, 0.55f, 0.2f, 0.2f, 0.0f, 0.8f};
        p.audioWires = {
            {AudioOutputPort::Osc1Out, AudioInputPort::Filter1AIn, 1.0f},
            {AudioOutputPort::FeedbackDelayOut, AudioInputPort::Filter1AIn, 0.62f},
            {AudioOutputPort::Filter1BOut, AudioInputPort::FeedbackDelayIn, 0.62f}
        };
        p.reverbOn = true; p.revDecay = 9.0f; p.revMix = 0.45f;
        out.push_back(p);
    }
    {
        auto p = makeBase("Comb Whisper Bed", "Dark Textures", {"comb", "texture", "ambient"}, "Modulated Comb resonator cloud");
        p.filters[0][0] = {false, FilterTopology::Comb, 340.0f, 0.72f, 0.25f, 0.3f, 0.2f, 0.75f};
        p.envs[0] = {1100.0f, 2400.0f, 0.8f, 2800.0f, 0.2f};
        p.delayOn = true; p.reverbOn = true;
        out.push_back(p);
    }
    {
        auto p = makeBase("Degraded Vinyl Mist", "Dark Textures", {"vinyl", "tape", "dark"}, "Tape dropouts, vinyl hiss warmth, and dark delay");
        p.vhsOn = true; p.vhsWow = 0.55f; p.vhsNoise = 0.35f; p.vhsSoftness = 0.78f;
        p.hasCustomFxOrder = true;
        p.fxOrder = {FxType::BitCrusher, FxType::VHS, FxType::Delay, FxType::Reverb, FxType::EQ, FxType::Crunch, FxType::Distortion, FxType::Chorus};
        p.bitOn = true; p.bitBits = 9.0f; p.bitPostHz = 2100.0f;
        p.delayOn = true; p.reverbOn = true;
        out.push_back(p);
    }

    // 14. Soundscapes (4)
    for (const auto& [name, wt, dec] : std::vector<std::tuple<std::string, std::string, float>>{
             {"Frozen Polar Horizon", "Glass Harmonics", 12.0f},
             {"Subterranean Echo", "Dark Bowed String", 9.5f},
             {"Formant Storm", "Vocal Formant", 8.5f},
             {"Distant Signal 1983", "Spectral Pad", 10.5f}})
    {
        auto p = makeBase(name, "Soundscapes", {"soundscape", "cinematic", "evolving"}, "Wide multi-oscillator atmospheric soundscape");
        p.oscs[0] = {false, OscWaveform::Wavetable, wt, 0, 0, -6.0f, -1.0f, -0.35f, 0.3f, 0.35f};
        p.oscs[1] = {false, OscWaveform::Wavetable, "Spectral Pad", -1, 0, 6.0f, -3.0f, 0.35f, 0.6f, 0.35f};
        p.oscs[2] = {false, OscWaveform::Sine, "", 1, 7, 0.0f, -12.0f, 0.0f, 0.5f, 0.2f};
        p.envs[0] = {1400.0f, 3200.0f, 0.8f, 3200.0f, 0.2f};
        p.envs[1] = {1800.0f, 3500.0f, 0.78f, 3600.0f, 0.2f};
        p.envs[2] = {2200.0f, 3800.0f, 0.65f, 3800.0f, 0.2f};
        p.delayOn = true; p.delayMix = 0.34f; p.reverbOn = true; p.revDecay = dec; p.revMix = 0.55f;
        p.modRoutes.push_back({0u, ModSource::Lfo1, ModDest::Osc1Shape, 0.55f, true, true});
        p.modRoutes.push_back({0u, ModSource::Lfo2, ModDest::Flt1ACutoff, 0.35f, true, true});
        out.push_back(p);
    }

    // 15. Plucks (3)
    for (const auto& [name, flt, dec] : std::vector<std::tuple<std::string, FilterTopology, float>>{
             {"Comb Karplus Pluck", FilterTopology::Comb, 420.0f},
             {"Warm Analog Harp", FilterTopology::Lowpass24Ladder, 520.0f},
             {"Degraded Kalimba", FilterTopology::Lowpass12SVF, 360.0f}})
    {
        auto p = makeBase(name, "Plucks", {"pluck", "percussive", "arp"}, "Snappy percussive envelope pluck");
        p.ampEnvMode = AmpEnvMode::Master;
        p.envs[3] = {1.5f, dec, 0.0f, 240.0f, 0.65f};
        p.envs[4] = {1.0f, 220.0f, 0.0f, 160.0f, 0.65f};
        p.filters[0][0] = {false, flt, 1450.0f, 0.52f, 0.2f, 0.6f, 0.55f, 1.0f};
        p.delayOn = true; p.delayMix = 0.30f; p.reverbOn = true; p.revMix = 0.28f;
        if (name == "Degraded Kalimba")
        {
            p.bitOn = true; p.bitBits = 9.0f; p.bitSrHz = 11000.0f;
        }
        out.push_back(p);
    }

    // 16. Init (3)
    {
        auto p = makeBase("Init Analog Saw", "Init", {"init", "template", "saw"}, "Clean dual analog sawtooth starting template");
        p.oscs[1].bypass = true; p.oscs[2].bypass = true;
        out.push_back(p);
    }
    {
        auto p = makeBase("Init Dual Wavetable", "Init", {"init", "wavetable"}, "Clean wavetable morph starting point");
        p.oscs[0].waveform = OscWaveform::Wavetable;
        p.oscs[1].waveform = OscWaveform::Wavetable;
        out.push_back(p);
    }
    {
        auto p = makeBase("Init Master Amp", "Init", {"init", "master-env"}, "Single shared Master ADSR starting template");
        p.ampEnvMode = AmpEnvMode::Master;
        out.push_back(p);
    }

    return out;
}

bool FactoryLibrary::installToDirectory(PresetManager& pm,
                                        engine::AudioEngine& engine,
                                        juce::AudioProcessorValueTreeState& apvts,
                                        const juce::File& targetFactoryDir)
{
    if (!targetFactoryDir.createDirectory().wasOk())
        return false;

    const auto specs = getAllFactorySpecs();
    bool allOk = true;
    for (const auto& spec : specs)
    {
        applySpecToProcessor(spec, pm, engine, apvts);

        const auto catDir = targetFactoryDir.getChildFile(juce::File::createLegalFileName(spec.folder));
        (void)catDir.createDirectory();
        const auto file = catDir.getChildFile(juce::File::createLegalFileName(spec.meta.name) + ".circ");
        juce::String err;
        if (!pm.savePreset(file, spec.meta, &err))
            allOk = false;
    }

    pm.initDefaultPatch();
    return allOk;
}

} // namespace circular::state
