#include "AudioEngine.h"
#include "../Core/ParameterInterface.h"

#include <algorithm>
#include <cmath>

namespace circular::engine
{

namespace
{

inline float loadRaw(const std::atomic<float>* raw, float fallback) noexcept
{
    return (raw != nullptr) ? raw->load(std::memory_order_relaxed) : fallback;
}

inline float dbToGainSafe(float db) noexcept
{
    return (db <= -59.5f) ? 0.0f : std::pow(10.0f, db * 0.05f);
}

inline dsp::AdsrParams readEnvParams(const CachedParamPtrs::EnvPtrs& e) noexcept
{
    dsp::AdsrParams p;
    p.attackMs = loadRaw(e.attackMs, 12.0f);
    p.decayMs = loadRaw(e.decayMs, 650.0f);
    p.sustain = loadRaw(e.sustain, 0.8f);
    p.releaseMs = loadRaw(e.releaseMs, 520.0f);
    p.curve = loadRaw(e.curve, 0.25f);
    return p;
}

inline dsp::FilterSlotParams readFilterParams(const CachedParamPtrs::FltPtrs& f) noexcept
{
    dsp::FilterSlotParams p;
    p.bypass = loadRaw(f.bypass, 1.0f) >= 0.5f;
    p.topology = static_cast<FilterTopology>(static_cast<int>(loadRaw(f.topology, 1.0f)));
    p.cutoffHz = loadRaw(f.cutoffHz, 3200.0f);
    p.resonance = loadRaw(f.resonance, 0.22f);
    p.drive = loadRaw(f.drive, 0.12f);
    p.keyTrack = loadRaw(f.keyTrack, 0.35f);
    p.envAmt = loadRaw(f.envAmt, 0.0f);
    p.mix = loadRaw(f.mix, 1.0f);
    return p;
}

inline dsp::LfoParams readLfoParams(const CachedParamPtrs::LfoPtrs& l) noexcept
{
    dsp::LfoParams p;
    p.shape = static_cast<LfoShape>(static_cast<int>(loadRaw(l.shape, 0.0f)));
    p.rateHz = loadRaw(l.rateHz, 1.0f);
    p.syncDiv = static_cast<int>(loadRaw(l.syncDiv, 6.0f));
    p.syncOn = loadRaw(l.syncOn, 0.0f) >= 0.5f;
    p.startPhase = loadRaw(l.phase, 0.0f);
    p.fadeMs = loadRaw(l.fadeMs, 0.0f);
    p.bipolar = loadRaw(l.bipolar, 1.0f) >= 0.5f;
    p.retrigger = loadRaw(l.retrigger, 0.0f) >= 0.5f;
    p.polyMode = loadRaw(l.polyMode, 0.0f) >= 0.5f;
    return p;
}

inline dsp::FxChainParams readFxChainParams(const CachedParamPtrs::FxPtrs& f) noexcept
{
    dsp::FxChainParams fx;

    fx.eqBypass = loadRaw(f.eqBypass, 1.0f) >= 0.5f;
    if (!fx.eqBypass)
    {
        fx.eqMix = loadRaw(f.eqMix, 1.0f);
        fx.eqHpHz = loadRaw(f.eqHpHz, 32.0f);
        fx.eqLpHz = loadRaw(f.eqLpHz, 18000.0f);
        fx.eqLowDb = loadRaw(f.eqLowDb, 0.0f);
        fx.eqMidHz = loadRaw(f.eqMidHz, 900.0f);
        fx.eqMidDb = loadRaw(f.eqMidDb, 0.0f);
        fx.eqHighDb = loadRaw(f.eqHighDb, 0.0f);
    }

    fx.crunchBypass = loadRaw(f.crunchBypass, 1.0f) >= 0.5f;
    if (!fx.crunchBypass)
    {
        fx.crunchMix = loadRaw(f.crunchMix, 0.45f);
        fx.crunchGrit = loadRaw(f.crunchGrit, 0.35f);
        fx.crunchBias = loadRaw(f.crunchBias, 0.25f);
        fx.crunchTone = loadRaw(f.crunchTone, 0.55f);
    }

    fx.delayBypass = loadRaw(f.delayBypass, 1.0f) >= 0.5f;
    if (!fx.delayBypass)
    {
        fx.delayMix = loadRaw(f.delayMix, 0.28f);
        fx.delayTimeMs = loadRaw(f.delayTimeMs, 380.0f);
        fx.delaySyncDiv = static_cast<int>(loadRaw(f.delaySyncDiv, 5.0f));
        fx.delaySyncOn = loadRaw(f.delaySyncOn, 1.0f) >= 0.5f;
        fx.delayFeedback = loadRaw(f.delayFeedback, 0.42f);
        fx.delayDarkHz = loadRaw(f.delayDarkHz, 3200.0f);
        fx.delayMod = loadRaw(f.delayMod, 0.22f);
        fx.delayWidth = loadRaw(f.delayWidth, 0.75f);
    }

    fx.reverbBypass = loadRaw(f.reverbBypass, 1.0f) >= 0.5f;
    if (!fx.reverbBypass)
    {
        fx.reverbMix = loadRaw(f.reverbMix, 0.32f);
        fx.reverbSpace = static_cast<ReverbSpace>(static_cast<int>(loadRaw(f.reverbSpace, 1.0f)));
        fx.reverbPredelayMs = loadRaw(f.reverbPredelayMs, 24.0f);
        fx.reverbDecaySec = loadRaw(f.reverbDecay, 3.8f);
        fx.reverbDampHz = loadRaw(f.reverbDampHz, 3800.0f);
        fx.reverbWidth = loadRaw(f.reverbWidth, 0.85f);
    }

    fx.distBypass = loadRaw(f.distBypass, 1.0f) >= 0.5f;
    if (!fx.distBypass)
    {
        fx.distMix = loadRaw(f.distMix, 0.50f);
        fx.distMode = static_cast<DistortionMode>(static_cast<int>(loadRaw(f.distMode, 1.0f)));
        fx.distDrive = loadRaw(f.distDrive, 0.40f);
        fx.distPreTilt = loadRaw(f.distPreTilt, 0.0f);
        fx.distPostTone = loadRaw(f.distPostTone, 0.60f);
    }

    fx.vhsBypass = loadRaw(f.vhsBypass, 1.0f) >= 0.5f;
    if (!fx.vhsBypass)
    {
        fx.vhsMix = loadRaw(f.vhsMix, 0.65f);
        fx.vhsWow = loadRaw(f.vhsWow, 0.28f);
        fx.vhsFlutter = loadRaw(f.vhsFlutter, 0.20f);
        fx.vhsSat = loadRaw(f.vhsSat, 0.35f);
        fx.vhsNoise = loadRaw(f.vhsNoise, 0.14f);
        fx.vhsDropout = loadRaw(f.vhsDropout, 0.10f);
        fx.vhsSoftness = loadRaw(f.vhsSoftness, 0.42f);
    }

    fx.chorusBypass = loadRaw(f.chorusBypass, 1.0f) >= 0.5f;
    if (!fx.chorusBypass)
    {
        fx.chorusMix = loadRaw(f.chorusMix, 0.45f);
        fx.chorusRateHz = loadRaw(f.chorusRateHz, 0.42f);
        fx.chorusDepth = loadRaw(f.chorusDepth, 0.48f);
        fx.chorusFeedback = loadRaw(f.chorusFeedback, 0.18f);
        fx.chorusVoices = static_cast<int>(loadRaw(f.chorusVoices, 4.0f));
        fx.chorusWidth = loadRaw(f.chorusWidth, 0.85f);
    }

    fx.bitcrushBypass = loadRaw(f.bitBypass, 1.0f) >= 0.5f;
    if (!fx.bitcrushBypass)
    {
        fx.bitcrushMix = loadRaw(f.bitMix, 0.55f);
        fx.bitcrushBits = loadRaw(f.bitBits, 12.0f);
        fx.bitcrushSampleRateHz = loadRaw(f.bitSrHz, 18000.0f);
        fx.bitcrushPreWarmHz = loadRaw(f.bitPreHz, 6500.0f);
        fx.bitcrushPostWarmHz = loadRaw(f.bitPostHz, 4200.0f);
        fx.bitcrushDither = loadRaw(f.bitDither, 0.25f);
    }

    return fx;
}

inline ModDest filterCutoffDest(int oscIdx, int slotIdx) noexcept
{
    const int flat = oscIdx * kFiltersPerOsc + slotIdx;
    switch (flat)
    {
        case 0: return ModDest::Flt1ACutoff;
        case 1: return ModDest::Flt1BCutoff;
        case 2: return ModDest::Flt2ACutoff;
        case 3: return ModDest::Flt2BCutoff;
        case 4: return ModDest::Flt3ACutoff;
        case 5: return ModDest::Flt3BCutoff;
        default: return ModDest::None;
    }
}

inline ModDest filterResDest(int oscIdx, int slotIdx) noexcept
{
    const int flat = oscIdx * kFiltersPerOsc + slotIdx;
    switch (flat)
    {
        case 0: return ModDest::Flt1ARes;
        case 1: return ModDest::Flt1BRes;
        case 2: return ModDest::Flt2ARes;
        case 3: return ModDest::Flt2BRes;
        case 4: return ModDest::Flt3ARes;
        case 5: return ModDest::Flt3BRes;
        default: return ModDest::None;
    }
}

inline ModDest filterDriveDest(int oscIdx, int slotIdx) noexcept
{
    const int flat = oscIdx * kFiltersPerOsc + slotIdx;
    switch (flat)
    {
        case 0: return ModDest::Flt1ADrive;
        case 1: return ModDest::Flt1BDrive;
        case 2: return ModDest::Flt2ADrive;
        case 3: return ModDest::Flt2BDrive;
        case 4: return ModDest::Flt3ADrive;
        case 5: return ModDest::Flt3BDrive;
        default: return ModDest::None;
    }
}

struct OscDestTuple
{
    ModDest pitch;
    ModDest shape;
    ModDest level;
    ModDest pan;
};

inline OscDestTuple oscDestFor(int oscIdx) noexcept
{
    switch (oscIdx)
    {
        case 0: return {ModDest::Osc1Pitch, ModDest::Osc1Shape, ModDest::Osc1Level, ModDest::Osc1Pan};
        case 1: return {ModDest::Osc2Pitch, ModDest::Osc2Shape, ModDest::Osc2Level, ModDest::Osc2Pan};
        default: return {ModDest::Osc3Pitch, ModDest::Osc3Shape, ModDest::Osc3Level, ModDest::Osc3Pan};
    }
}

inline float computeFilterEffectiveCutoff(const VoiceState& voice,
                                          const dsp::FilterSlotParams& fp,
                                          const std::array<float, kNumModDests>& modDeltas,
                                          const dsp::ModulationEngine& modEngine,
                                          int oscIdx,
                                          int slotIdx,
                                          float voiceMod1Mid,
                                          float calFilterTol,
                                          double sampleRate) noexcept
{
    const int flatSlot = oscIdx * kFiltersPerOsc + slotIdx;
    const float keyOct = ((voice.currentPitchMidi - 60.0f) / 12.0f) * fp.keyTrack;
    const float envOct = modEngine.isFilterEnvNormalInherited(flatSlot) ? (fp.envAmt * 4.0f * voiceMod1Mid) : 0.0f;
    const float matrixOct = modDeltas[static_cast<size_t>(filterCutoffDest(oscIdx, slotIdx))] +
                            modDeltas[static_cast<size_t>(ModDest::AllFltCutoff)];
    const float tolOct = voice.toleranceFilterRatio * calFilterTol * 1.5f;
    const float fc = fp.cutoffHz * std::pow(2.0f, keyOct + envOct + matrixOct + tolOct);
    return std::clamp(fc, 20.0f, static_cast<float>(sampleRate * 0.44));
}

} // namespace

AudioEngine::AudioEngine(juce::AudioProcessorValueTreeState& apvts, TelemetrySnapshot& telemetry)
    : apvts_(apvts)
    , telemetry_(telemetry)
{
    initParamCache();
    voiceOscScratch_.resize(static_cast<size_t>(kMaxVoices) * kNumOscillators * kControlBlockSize, 0.0f);
    routingGraph_.bindModulationEngine(&modulationEngine_);
}

void AudioEngine::initParamCache() noexcept
{
    auto ptr = [&](const juce::String& id) noexcept -> const std::atomic<float>*
    {
        return apvts_.getRawParameterValue(id);
    };

    params_.voiceCount = ptr(param_ids::kVoiceCount);
    params_.playMode = ptr(param_ids::kPlayMode);
    params_.notePriority = ptr(param_ids::kNotePriority);
    params_.glideMs = ptr(param_ids::kGlideMs);
    params_.ampEnvMode = ptr(param_ids::kAmpEnvMode);
    params_.masterGainDb = ptr(param_ids::kMasterGainDb);

    params_.calPitchDrift = ptr(param_ids::kCalPitchDrift);
    params_.calFilterTol = ptr(param_ids::kCalFilterTol);
    params_.calPanSpread = ptr(param_ids::kCalPanSpread);
    params_.calComponentAge = ptr(param_ids::kCalComponentAge);
    params_.calNoiseFloor = ptr(param_ids::kCalNoiseFloor);
    params_.calRailBias = ptr(param_ids::kCalRailBias);

    for (int o = 0; o < kNumOscillators; ++o)
    {
        const int idx1 = o + 1;
        auto& op = params_.osc[static_cast<size_t>(o)];
        op.waveform = ptr(param_ids::oscParam(idx1, "waveform"));
        op.octave = ptr(param_ids::oscParam(idx1, "octave"));
        op.semi = ptr(param_ids::oscParam(idx1, "semi"));
        op.fineCt = ptr(param_ids::oscParam(idx1, "fine_ct"));
        op.levelDb = ptr(param_ids::oscParam(idx1, "level_db"));
        op.pan = ptr(param_ids::oscParam(idx1, "pan"));
        op.phase = ptr(param_ids::oscParam(idx1, "phase"));
        op.shapePos = ptr(param_ids::oscParam(idx1, "shape_pos"));
        op.drift = ptr(param_ids::oscParam(idx1, "drift"));
        op.bypass = ptr(param_ids::oscParam(idx1, "bypass"));

        for (int s = 0; s < kFiltersPerOsc; ++s)
        {
            const char sc = (s == 0) ? 'a' : 'b';
            auto& fp = params_.flt[static_cast<size_t>(o)][static_cast<size_t>(s)];
            fp.bypass = ptr(param_ids::filterParam(idx1, sc, "bypass"));
            fp.topology = ptr(param_ids::filterParam(idx1, sc, "topology"));
            fp.cutoffHz = ptr(param_ids::filterParam(idx1, sc, "cutoff_hz"));
            fp.resonance = ptr(param_ids::filterParam(idx1, sc, "resonance"));
            fp.drive = ptr(param_ids::filterParam(idx1, sc, "drive"));
            fp.keyTrack = ptr(param_ids::filterParam(idx1, sc, "key_track"));
            fp.envAmt = ptr(param_ids::filterParam(idx1, sc, "env_amt"));
            fp.mix = ptr(param_ids::filterParam(idx1, sc, "mix"));
        }
    }

    const char* envKeys[6] = {"osc1", "osc2", "osc3", "master", "mod1", "mod2"};
    for (int e = 0; e < 6; ++e)
    {
        auto& ep = params_.env[static_cast<size_t>(e)];
        ep.attackMs = ptr(param_ids::envParam(envKeys[e], "attack_ms"));
        ep.decayMs = ptr(param_ids::envParam(envKeys[e], "decay_ms"));
        ep.sustain = ptr(param_ids::envParam(envKeys[e], "sustain"));
        ep.releaseMs = ptr(param_ids::envParam(envKeys[e], "release_ms"));
        ep.curve = ptr(param_ids::envParam(envKeys[e], "curve"));
    }

    for (int l = 0; l < kNumMasterLfos; ++l)
    {
        const int idx1 = l + 1;
        auto& lp = params_.lfo[static_cast<size_t>(l)];
        lp.shape = ptr(param_ids::lfoParam(idx1, "shape"));
        lp.rateHz = ptr(param_ids::lfoParam(idx1, "rate_hz"));
        lp.syncDiv = ptr(param_ids::lfoParam(idx1, "sync_div"));
        lp.syncOn = ptr(param_ids::lfoParam(idx1, "sync_on"));
        lp.phase = ptr(param_ids::lfoParam(idx1, "phase"));
        lp.fadeMs = ptr(param_ids::lfoParam(idx1, "fade_ms"));
        lp.bipolar = ptr(param_ids::lfoParam(idx1, "bipolar"));
        lp.retrigger = ptr(param_ids::lfoParam(idx1, "retrigger"));
        lp.polyMode = ptr(param_ids::lfoParam(idx1, "poly_mode"));
    }

    auto& fx = params_.fx;
    fx.eqBypass = ptr(param_ids::fxParam("eq", "bypass"));
    fx.eqMix = ptr(param_ids::fxParam("eq", "mix"));
    fx.eqHpHz = ptr(param_ids::fxParam("eq", "hp_hz"));
    fx.eqLpHz = ptr(param_ids::fxParam("eq", "lp_hz"));
    fx.eqLowDb = ptr(param_ids::fxParam("eq", "low_db"));
    fx.eqMidHz = ptr(param_ids::fxParam("eq", "mid_hz"));
    fx.eqMidDb = ptr(param_ids::fxParam("eq", "mid_db"));
    fx.eqHighDb = ptr(param_ids::fxParam("eq", "high_db"));

    fx.crunchBypass = ptr(param_ids::fxParam("crunch", "bypass"));
    fx.crunchMix = ptr(param_ids::fxParam("crunch", "mix"));
    fx.crunchGrit = ptr(param_ids::fxParam("crunch", "grit"));
    fx.crunchBias = ptr(param_ids::fxParam("crunch", "bias"));
    fx.crunchTone = ptr(param_ids::fxParam("crunch", "tone"));

    fx.delayBypass = ptr(param_ids::fxParam("delay", "bypass"));
    fx.delayMix = ptr(param_ids::fxParam("delay", "mix"));
    fx.delayTimeMs = ptr(param_ids::fxParam("delay", "time_ms"));
    fx.delaySyncDiv = ptr(param_ids::fxParam("delay", "sync_div"));
    fx.delaySyncOn = ptr(param_ids::fxParam("delay", "sync_on"));
    fx.delayFeedback = ptr(param_ids::fxParam("delay", "feedback"));
    fx.delayDarkHz = ptr(param_ids::fxParam("delay", "dark_hz"));
    fx.delayMod = ptr(param_ids::fxParam("delay", "mod"));
    fx.delayWidth = ptr(param_ids::fxParam("delay", "width"));

    fx.reverbBypass = ptr(param_ids::fxParam("reverb", "bypass"));
    fx.reverbMix = ptr(param_ids::fxParam("reverb", "mix"));
    fx.reverbSpace = ptr(param_ids::fxParam("reverb", "space"));
    fx.reverbPredelayMs = ptr(param_ids::fxParam("reverb", "predelay_ms"));
    fx.reverbDecay = ptr(param_ids::fxParam("reverb", "decay"));
    fx.reverbDampHz = ptr(param_ids::fxParam("reverb", "damp_hz"));
    fx.reverbWidth = ptr(param_ids::fxParam("reverb", "width"));

    fx.distBypass = ptr(param_ids::fxParam("dist", "bypass"));
    fx.distMix = ptr(param_ids::fxParam("dist", "mix"));
    fx.distMode = ptr(param_ids::fxParam("dist", "mode"));
    fx.distDrive = ptr(param_ids::fxParam("dist", "drive"));
    fx.distPreTilt = ptr(param_ids::fxParam("dist", "pre_tilt"));
    fx.distPostTone = ptr(param_ids::fxParam("dist", "post_tone"));

    fx.vhsBypass = ptr(param_ids::fxParam("vhs", "bypass"));
    fx.vhsMix = ptr(param_ids::fxParam("vhs", "mix"));
    fx.vhsWow = ptr(param_ids::fxParam("vhs", "wow"));
    fx.vhsFlutter = ptr(param_ids::fxParam("vhs", "flutter"));
    fx.vhsSat = ptr(param_ids::fxParam("vhs", "sat"));
    fx.vhsNoise = ptr(param_ids::fxParam("vhs", "noise"));
    fx.vhsDropout = ptr(param_ids::fxParam("vhs", "dropout"));
    fx.vhsSoftness = ptr(param_ids::fxParam("vhs", "softness"));

    fx.chorusBypass = ptr(param_ids::fxParam("chorus", "bypass"));
    fx.chorusMix = ptr(param_ids::fxParam("chorus", "mix"));
    fx.chorusRateHz = ptr(param_ids::fxParam("chorus", "rate_hz"));
    fx.chorusDepth = ptr(param_ids::fxParam("chorus", "depth"));
    fx.chorusFeedback = ptr(param_ids::fxParam("chorus", "feedback"));
    fx.chorusVoices = ptr(param_ids::fxParam("chorus", "voices"));
    fx.chorusWidth = ptr(param_ids::fxParam("chorus", "width"));

    fx.bitBypass = ptr(param_ids::fxParam("bitcrush", "bypass"));
    fx.bitMix = ptr(param_ids::fxParam("bitcrush", "mix"));
    fx.bitBits = ptr(param_ids::fxParam("bitcrush", "bits"));
    fx.bitSrHz = ptr(param_ids::fxParam("bitcrush", "sample_rate_hz"));
    fx.bitPreHz = ptr(param_ids::fxParam("bitcrush", "pre_warm_hz"));
    fx.bitPostHz = ptr(param_ids::fxParam("bitcrush", "post_warm_hz"));
    fx.bitDither = ptr(param_ids::fxParam("bitcrush", "dither"));
}

void AudioEngine::prepare(double sampleRate, int maxBlockSize)
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    maxBlockSize_ = std::max(1, maxBlockSize);

    voiceManager_.prepare(sampleRate_);
    oscillatorEngine_.prepare(sampleRate_, maxBlockSize_);
    envelopeEngine_.prepare(sampleRate_);
    filterEngine_.prepare(sampleRate_, maxBlockSize_);
    modulationEngine_.prepare(sampleRate_, maxBlockSize_);
    effectsChain_.prepare(sampleRate_, maxBlockSize_);

    const size_t oscBufSize = static_cast<size_t>(kMaxVoices) * kNumOscillators * kControlBlockSize;
    if (voiceOscScratch_.size() < oscBufSize)
        voiceOscScratch_.assign(oscBufSize, 0.0f);
    else
        std::fill(voiceOscScratch_.begin(), voiceOscScratch_.end(), 0.0f);

    voiceLeftScratch_.fill(0.0f);
    voiceRightScratch_.fill(0.0f);

    telemetry_.lastSampleRate.store(sampleRate_, std::memory_order_relaxed);
    telemetry_.lastBlockSize.store(maxBlockSize_, std::memory_order_relaxed);
}

void AudioEngine::releaseResources() noexcept
{
    reset();
}

void AudioEngine::reset() noexcept
{
    voiceManager_.reset();
    oscillatorEngine_.reset();
    envelopeEngine_.reset();
    filterEngine_.reset();
    modulationEngine_.reset();
    effectsChain_.reset();
    telemetry_.reset();
}

void AudioEngine::handleMidiMessage(const juce::MidiMessage& msg,
                                    const std::array<float, kNumOscillators>& startPhases,
                                    const std::array<dsp::LfoParams, kNumMasterLfos>& lfoParams) noexcept
{
    if (msg.isNoteOn())
    {
        voiceManager_.noteOn(msg.getNoteNumber(), msg.getFloatVelocity(), startPhases);
        modulationEngine_.triggerMasterLfos(lfoParams);
    }
    else if (msg.isNoteOff())
    {
        voiceManager_.noteOff(msg.getNoteNumber());
    }
    else if (msg.isSustainPedalOn())
    {
        voiceManager_.setSustainPedal(true);
    }
    else if (msg.isSustainPedalOff())
    {
        voiceManager_.setSustainPedal(false);
    }
    else if (msg.isAllNotesOff() || msg.isAllSoundOff())
    {
        voiceManager_.allNotesOff();
    }
    else if (msg.isPitchWheel())
    {
        const float normBend = (static_cast<float>(msg.getPitchWheelValue()) - 8192.0f) / 8192.0f;
        voiceManager_.setPitchBendSemitones(normBend * 2.0f);
        modulationEngine_.setPitchBend(normBend);
    }
    else if (msg.isControllerOfType(1))
    {
        modulationEngine_.setModWheel(static_cast<float>(msg.getControllerValue()) / 127.0f);
    }
    else if (msg.isChannelPressure())
    {
        modulationEngine_.setAftertouch(static_cast<float>(msg.getChannelPressureValue()) / 127.0f);
    }
    else if (msg.isAftertouch())
    {
        modulationEngine_.setAftertouch(static_cast<float>(msg.getAfterTouchValue()) / 127.0f);
    }
}

void AudioEngine::renderSubBlock(int startSample,
                                 int numSamples,
                                 float* outL,
                                 float* outR,
                                 const std::array<dsp::LfoParams, kNumMasterLfos>& lfoParams) noexcept
{
    if (numSamples <= 0)
        return;

    // Fast zero-cost idle bypass when zero voices or de-click tails are active
    if (voiceManager_.getActiveVoiceCount() == 0 && !voiceManager_.hasAnyGhostTails())
    {
        modulationEngine_.advanceControlBlock(numSamples, lfoParams, hostBpm_);
        const auto lfoNow = modulationEngine_.getMasterLfoValues();
        for (int l = 0; l < kNumMasterLfos; ++l)
            telemetry_.lfoValues[static_cast<size_t>(l)].store(lfoNow[static_cast<size_t>(l)], std::memory_order_relaxed);
        return;
    }

    const auto ampEnvMode = static_cast<AmpEnvMode>(static_cast<int>(loadRaw(params_.ampEnvMode, 0.0f)));
    const float calDrift = loadRaw(params_.calPitchDrift, 0.22f);
    const float calFilterTol = loadRaw(params_.calFilterTol, 0.18f);
    const float calPanSpread = loadRaw(params_.calPanSpread, 0.25f);
    const float calAge = loadRaw(params_.calComponentAge, 0.20f);
    const float calNoise = loadRaw(params_.calNoiseFloor, 0.05f);
    const float calRailBias = loadRaw(params_.calRailBias, 0.10f);
    const float masterGainDb = loadRaw(params_.masterGainDb, -3.0f);

    const std::array<dsp::AdsrParams, kNumOscillators> oscEnvParams{
        readEnvParams(params_.env[0]),
        readEnvParams(params_.env[1]),
        readEnvParams(params_.env[2])
    };
    const dsp::AdsrParams masterEnvParams = readEnvParams(params_.env[3]);
    const std::array<dsp::AdsrParams, kNumModEnvs> modEnvParams{
        readEnvParams(params_.env[4]),
        readEnvParams(params_.env[5])
    };

    std::array<dsp::OscillatorParams, kNumOscillators> oscParams{};
    std::array<bool, kNumOscillators> oscBypassed{};
    std::array<const dsp::MipmappedWavetable*, kNumOscillators> wtPtrs{};
    std::array<std::array<dsp::FilterSlotParams, kFiltersPerOsc>, kNumOscillators> filterParams{};

    for (int o = 0; o < kNumOscillators; ++o)
    {
        const auto& opRaw = params_.osc[static_cast<size_t>(o)];
        auto& p = oscParams[static_cast<size_t>(o)];
        p.bypass = loadRaw(opRaw.bypass, 0.0f) >= 0.5f;
        oscBypassed[static_cast<size_t>(o)] = p.bypass;
        if (!p.bypass)
        {
            p.waveform = static_cast<OscWaveform>(static_cast<int>(loadRaw(opRaw.waveform, 1.0f)));
            p.octave = static_cast<int>(loadRaw(opRaw.octave, 0.0f));
            p.semi = static_cast<int>(loadRaw(opRaw.semi, 0.0f));
            p.fineCents = loadRaw(opRaw.fineCt, 0.0f);
            p.levelGain = dbToGainSafe(loadRaw(opRaw.levelDb, 0.0f));
            p.pan = loadRaw(opRaw.pan, 0.0f);
            p.startPhase = loadRaw(opRaw.phase, 0.0f);
            p.shapePos = loadRaw(opRaw.shapePos, 0.5f);
            p.driftAmount = loadRaw(opRaw.drift, 0.25f);
            wtPtrs[static_cast<size_t>(o)] = wavetableBank_.getSlotTableAudioSafe(o);
        }

        filterParams[static_cast<size_t>(o)][0] = readFilterParams(params_.flt[static_cast<size_t>(o)][0]);
        filterParams[static_cast<size_t>(o)][1] = readFilterParams(params_.flt[static_cast<size_t>(o)][1]);
    }

    const float bendSemis = voiceManager_.getPitchBendSemitones();
    const auto* blSaw = wavetableBank_.getBandLimitedSawTable();
    const auto* activePlan = routingGraph_.acquireActivePlan();
    const bool useFastDefaultPath = (activePlan == nullptr || activePlan->isPureDefaultTopology) && !forceGenericGraphForTest_;

    int processed = 0;
    while (processed < numSamples)
    {
        const int chunk = std::min({numSamples - processed, kControlBlockSize, kMaxBlockSize});
        voiceLeftScratch_.fill(0.0f);
        voiceRightScratch_.fill(0.0f);

        modulationEngine_.advanceControlBlock(chunk, lfoParams, hostBpm_);
        const auto masterLfosNow = modulationEngine_.getMasterLfoValues();
        const auto lfoRateMods = modulationEngine_.getMasterLfoRateModOctaves();

        const int curActiveCount = voiceManager_.getActiveVoiceCount();
        const int* curActiveIndices = voiceManager_.getActiveVoiceIndices();

        std::array<float, kNumOscillators> oscPeak{};
        std::array<float, kTotalFilterSlotsPerVoice> fltPeak{};
        std::array<float, kNumOscillators + 1 + kNumModEnvs> envPeak{};

        struct ChunkEnvPair { float start{0.0f}; float end{0.0f}; };
        std::array<std::array<ChunkEnvPair, kNumOscillators>, kMaxVoices> voiceAmpOscEnvs{};
        std::array<ChunkEnvPair, kMaxVoices> voiceMasterEnvs{};
        std::array<float, kMaxVoices> voiceMod1Mid{};
        std::array<std::array<bool, kNumOscillators>, kMaxVoices> oscRendered{};
        const bool hasModRoutes = (modulationEngine_.getActiveRouteCount() > 0);
        const std::array<float, kNumModDests> zeroDeltas{};

        // 1. Advance Envelopes + Per-Voice LFOs + Unified Mod Deltas + Oscillators
        for (int a = 0; a < curActiveCount; ++a)
        {
            const int vIdx = curActiveIndices[a];
            auto& voice = voiceManager_.getVoice(vIdx);
            if (!voice.active)
                continue;

            std::array<float, kNumMasterLfos> vLfoVals{};
            if (hasModRoutes)
            {
                if (voice.justRetriggered)
                {
                    for (int l = 0; l < kNumMasterLfos; ++l)
                    {
                        if (lfoParams[static_cast<size_t>(l)].retrigger)
                        {
                            voice.voiceLfoStates[static_cast<size_t>(l)].reset(
                                lfoParams[static_cast<size_t>(l)].startPhase,
                                lfoParams[static_cast<size_t>(l)].fadeMs,
                                static_cast<uint32_t>((vIdx + 1) * 1664525u + static_cast<uint32_t>(l) * 40503u +
                                                      static_cast<uint32_t>(voice.triggerAge)));
                        }
                    }
                    voice.justRetriggered = false;
                }

                for (int l = 0; l < kNumMasterLfos; ++l)
                {
                    if (lfoParams[static_cast<size_t>(l)].polyMode)
                    {
                        vLfoVals[static_cast<size_t>(l)] = dsp::ModulationEngine::stepLfoBlock(
                            voice.voiceLfoStates[static_cast<size_t>(l)],
                            lfoParams[static_cast<size_t>(l)],
                            sampleRate_,
                            hostBpm_,
                            lfoRateMods[static_cast<size_t>(l)],
                            chunk);
                    }
                    else
                    {
                        vLfoVals[static_cast<size_t>(l)] = masterLfosNow[static_cast<size_t>(l)];
                    }
                }
            }

            float peakEnvForSteal = 0.0f;
            std::array<float, kNumOscillators> ampOscMid{};
            for (int o = 0; o < kNumOscillators; ++o)
            {
                float s0 = 0.0f;
                const float e0 = voice.envelopes.ampOscEnvs[static_cast<size_t>(o)].processBlock(
                    oscEnvParams[static_cast<size_t>(o)], sampleRate_, chunk, s0);
                voiceAmpOscEnvs[static_cast<size_t>(vIdx)][static_cast<size_t>(o)] = {s0, e0};
                ampOscMid[static_cast<size_t>(o)] = 0.5f * (s0 + e0);
                envPeak[static_cast<size_t>(o)] = std::max(envPeak[static_cast<size_t>(o)], e0);
                if (ampEnvMode == AmpEnvMode::PerOsc && !oscBypassed[static_cast<size_t>(o)])
                    peakEnvForSteal = std::max(peakEnvForSteal, e0);
            }

            float ampMasterMid = 0.0f;
            {
                float ms0 = 0.0f;
                const float me0 = voice.envelopes.ampMasterEnv.processBlock(masterEnvParams, sampleRate_, chunk, ms0);
                voiceMasterEnvs[static_cast<size_t>(vIdx)] = {ms0, me0};
                ampMasterMid = 0.5f * (ms0 + me0);
                envPeak[kNumOscillators] = std::max(envPeak[kNumOscillators], me0);
                if (ampEnvMode == AmpEnvMode::Master)
                    peakEnvForSteal = me0;
            }

            voice.lastPeakEnv = peakEnvForSteal;

            float mod2Mid = 0.0f;
            {
                float m1s = 0.0f;
                const float m1e = voice.envelopes.modEnvs[0].processBlock(modEnvParams[0], sampleRate_, chunk, m1s);
                voiceMod1Mid[static_cast<size_t>(vIdx)] = 0.5f * (m1s + m1e);
                envPeak[kNumOscillators + 1] = std::max(envPeak[kNumOscillators + 1], m1e);

                float m2s = 0.0f;
                const float m2e = voice.envelopes.modEnvs[1].processBlock(modEnvParams[1], sampleRate_, chunk, m2s);
                mod2Mid = 0.5f * (m2s + m2e);
                envPeak[kNumOscillators + 2] = std::max(envPeak[kNumOscillators + 2], m2e);
            }

            if (hasModRoutes)
            {
                dsp::VoiceModInputs vModIn;
                vModIn.modEnv1 = voiceMod1Mid[static_cast<size_t>(vIdx)];
                vModIn.modEnv2 = mod2Mid;
                vModIn.ampEnv1 = ampOscMid[0];
                vModIn.ampEnv2 = ampOscMid[1];
                vModIn.ampEnv3 = ampOscMid[2];
                vModIn.ampMasterEnv = ampMasterMid;
                vModIn.velocity = voice.velocity;
                vModIn.keyTrack = std::clamp((voice.currentPitchMidi - 60.0f) / 48.0f, -1.0f, 1.0f);
                vModIn.voiceLfoValues = &vLfoVals;

                modulationEngine_.computeVoiceModDeltas(vModIn, lfoParams, voiceModDeltasScratch_[static_cast<size_t>(vIdx)]);
            }

            const auto& deltas = hasModRoutes ? voiceModDeltasScratch_[static_cast<size_t>(vIdx)] : zeroDeltas;

            for (int o = 0; o < kNumOscillators; ++o)
            {
                float* dst = voiceOscScratch_.data() +
                             (static_cast<size_t>(vIdx) * kNumOscillators + static_cast<size_t>(o)) * kControlBlockSize;
                auto op = oscParams[static_cast<size_t>(o)];
                float pitchMod = 0.0f;
                if (hasModRoutes)
                {
                    const auto oDest = oscDestFor(o);
                    pitchMod = deltas[static_cast<size_t>(oDest.pitch)] + deltas[static_cast<size_t>(ModDest::AllOscPitch)];
                    op.shapePos = std::clamp(op.shapePos + deltas[static_cast<size_t>(oDest.shape)], 0.0f, 1.0f);
                    op.levelGain *= std::max(0.0f, 1.0f + deltas[static_cast<size_t>(oDest.level)]);
                }

                const bool rendered = oscillatorEngine_.renderOscillator(
                    voice.oscStates[static_cast<size_t>(o)],
                    op,
                    wtPtrs[static_cast<size_t>(o)],
                    blSaw,
                    voice.currentPitchMidi + bendSemis + pitchMod,
                    calDrift,
                    calAge,
                    voice.tolerancePitchCents,
                    dst,
                    chunk);
                oscRendered[static_cast<size_t>(vIdx)][static_cast<size_t>(o)] = rendered;
                if (rendered)
                {
                    for (int i = 0; i < chunk; ++i)
                        oscPeak[static_cast<size_t>(o)] = std::max(oscPeak[static_cast<size_t>(o)], std::abs(dst[i]));
                }
            }
        }

        if (useFastDefaultPath)
        {
            // 2A. Fast Default Topology: 4-Lane SIMD Series Filters A->B -> Amp VCA -> VoiceMixer
            std::array<int, kMaxVoices> eligibleVoices{};
            for (int o = 0; o < kNumOscillators; ++o)
            {
                int eligibleCount = 0;
                for (int a = 0; a < curActiveCount; ++a)
                {
                    const int vIdx = curActiveIndices[a];
                    if (oscRendered[static_cast<size_t>(vIdx)][static_cast<size_t>(o)])
                        eligibleVoices[static_cast<size_t>(eligibleCount++)] = vIdx;
                }
                if (eligibleCount == 0)
                    continue;

                for (int slot = 0; slot < kFiltersPerOsc; ++slot)
                {
                    const auto& fp = filterParams[static_cast<size_t>(o)][static_cast<size_t>(slot)];
                    if (fp.bypass)
                        continue;

                    const int flatSlotOffset = o * kFiltersPerOsc + slot;
                    const auto rDest = static_cast<size_t>(filterResDest(o, slot));
                    const auto dDest = static_cast<size_t>(filterDriveDest(o, slot));

                    bool hasPerVoiceResOrDriveMod = false;
                    if (hasModRoutes)
                    {
                        for (int k = 0; k < eligibleCount; ++k)
                        {
                            const auto& d = voiceModDeltasScratch_[static_cast<size_t>(eligibleVoices[static_cast<size_t>(k)])];
                            if (std::abs(d[rDest]) > 1.0e-5f || std::abs(d[dDest]) > 1.0e-5f)
                            {
                                hasPerVoiceResOrDriveMod = true;
                                break;
                            }
                        }
                    }

                    auto evalCut = [&](int vIdx) noexcept -> float
                    {
                        return computeFilterEffectiveCutoff(
                            voiceManager_.getVoice(vIdx),
                            fp,
                            hasModRoutes ? voiceModDeltasScratch_[static_cast<size_t>(vIdx)] : zeroDeltas,
                            modulationEngine_,
                            o,
                            slot,
                            voiceMod1Mid[static_cast<size_t>(vIdx)],
                            calFilterTol,
                            sampleRate_);
                    };

                    int eIdx = 0;
                    if (!hasPerVoiceResOrDriveMod)
                    {
                        while (eIdx + 4 <= eligibleCount)
                        {
                            std::array<dsp::VoiceFilterSlotState*, 4> stPtrs{};
                            std::array<float, 4> cutoffs{};
                            std::array<float*, 4> bufs{};
                            std::array<int, 4> poolIdx{};
                            for (int l = 0; l < 4; ++l)
                            {
                                const int vIdx = eligibleVoices[static_cast<size_t>(eIdx + l)];
                                stPtrs[static_cast<size_t>(l)] = &voiceManager_.getVoice(vIdx).filterStates[static_cast<size_t>(flatSlotOffset)];
                                cutoffs[static_cast<size_t>(l)] = evalCut(vIdx);
                                bufs[static_cast<size_t>(l)] = voiceOscScratch_.data() +
                                                               (static_cast<size_t>(vIdx) * kNumOscillators + static_cast<size_t>(o)) * kControlBlockSize;
                                poolIdx[static_cast<size_t>(l)] = vIdx * kTotalFilterSlotsPerVoice + flatSlotOffset;
                            }
                            filterEngine_.processFourVoicesSIMD(stPtrs, fp, cutoffs, bufs, chunk, poolIdx);
                            eIdx += 4;
                        }
                    }

                    while (eIdx < eligibleCount)
                    {
                        const int vIdx = eligibleVoices[static_cast<size_t>(eIdx)];
                        auto& st = voiceManager_.getVoice(vIdx).filterStates[static_cast<size_t>(flatSlotOffset)];
                        float* buf = voiceOscScratch_.data() +
                                     (static_cast<size_t>(vIdx) * kNumOscillators + static_cast<size_t>(o)) * kControlBlockSize;
                        dsp::FilterSlotParams fpMod = fp;
                        if (hasModRoutes)
                        {
                            const auto& d = voiceModDeltasScratch_[static_cast<size_t>(vIdx)];
                            fpMod.resonance = std::clamp(fp.resonance + d[rDest], 0.0f, 0.99f);
                            fpMod.drive = std::clamp(fp.drive + d[dDest], 0.0f, 1.0f);
                        }
                        filterEngine_.processSingleVoiceSlot(
                            st, fpMod, evalCut(vIdx), buf, chunk, vIdx * kTotalFilterSlotsPerVoice + flatSlotOffset);
                        ++eIdx;
                    }

                    for (int k = 0; k < eligibleCount; ++k)
                    {
                        const int vIdx = eligibleVoices[static_cast<size_t>(k)];
                        const float* buf = voiceOscScratch_.data() +
                                           (static_cast<size_t>(vIdx) * kNumOscillators + static_cast<size_t>(o)) * kControlBlockSize;
                        for (int i = 0; i < chunk; ++i)
                            fltPeak[static_cast<size_t>(flatSlotOffset)] = std::max(fltPeak[static_cast<size_t>(flatSlotOffset)], std::abs(buf[i]));
                    }
                }
            }

            // 3A. Dual-Mode Amp Envelope VCA + Stereo Pan + Sum
            for (int a = 0; a < curActiveCount; ++a)
            {
                const int vIdx = curActiveIndices[a];
                auto& voice = voiceManager_.getVoice(vIdx);
                const float velGain = voice.velocity * 0.35f;
                const auto& deltas = hasModRoutes ? voiceModDeltasScratch_[static_cast<size_t>(vIdx)] : zeroDeltas;

                std::array<float, kControlBlockSize> vSumL{};
                std::array<float, kControlBlockSize> vSumR{};

                for (int o = 0; o < kNumOscillators; ++o)
                {
                    if (!oscRendered[static_cast<size_t>(vIdx)][static_cast<size_t>(o)])
                        continue;

                    const float* src = voiceOscScratch_.data() +
                                       (static_cast<size_t>(vIdx) * kNumOscillators + static_cast<size_t>(o)) * kControlBlockSize;

                    const auto& envPair = (ampEnvMode == AmpEnvMode::Master)
                                              ? voiceMasterEnvs[static_cast<size_t>(vIdx)]
                                              : voiceAmpOscEnvs[static_cast<size_t>(vIdx)][static_cast<size_t>(o)];
                    float env = envPair.start;
                    const float envStep = (envPair.end - envPair.start) / static_cast<float>(chunk);

                    const float panMod = hasModRoutes ? deltas[static_cast<size_t>(oscDestFor(o).pan)] : 0.0f;
                    const float totalPan = std::clamp(oscParams[static_cast<size_t>(o)].pan + panMod + voice.tolerancePan * calPanSpread, -1.0f, 1.0f);
                    const float panAngle = (totalPan + 1.0f) * 0.78539816f;
                    const float panL = std::cos(panAngle) * velGain;
                    const float panR = std::sin(panAngle) * velGain;

                    for (int i = 0; i < chunk; ++i)
                    {
                        const float s = src[i] * env;
                        vSumL[static_cast<size_t>(i)] += s * panL;
                        vSumR[static_cast<size_t>(i)] += s * panR;
                        env += envStep;
                    }
                }

                for (int i = 0; i < chunk; ++i)
                {
                    voiceLeftScratch_[static_cast<size_t>(i)] += vSumL[static_cast<size_t>(i)];
                    voiceRightScratch_[static_cast<size_t>(i)] += vSumR[static_cast<size_t>(i)];
                }
                voice.lastSampleL = vSumL[static_cast<size_t>(chunk - 1)];
                voice.lastSampleR = vSumR[static_cast<size_t>(chunk - 1)];
            }
        }
        else
        {
            // 2B/3B. Generic Topologically-Sorted Modular Patchbay Executor (InheritDefault / Custom / Disconnected / z^-1 Feedback)
            const int stepLen = activePlan->hasFeedbackLoop ? 1 : chunk;

            for (int a = 0; a < curActiveCount; ++a)
            {
                const int vIdx = curActiveIndices[a];
                auto& voice = voiceManager_.getVoice(vIdx);
                const float velGain = voice.velocity * 0.35f;
                const auto& deltas = hasModRoutes ? voiceModDeltasScratch_[static_cast<size_t>(vIdx)] : zeroDeltas;

                std::array<std::array<float, kFiltersPerOsc>, kNumOscillators> fltCutoffs{};
                std::array<std::array<dsp::FilterSlotParams, kFiltersPerOsc>, kNumOscillators> fltMods{};
                for (int o = 0; o < kNumOscillators; ++o)
                {
                    for (int slot = 0; slot < kFiltersPerOsc; ++slot)
                    {
                        const auto& fp = filterParams[static_cast<size_t>(o)][static_cast<size_t>(slot)];
                        auto fpMod = fp;
                        fpMod.resonance = std::clamp(fp.resonance + deltas[static_cast<size_t>(filterResDest(o, slot))], 0.0f, 0.99f);
                        fpMod.drive = std::clamp(fp.drive + deltas[static_cast<size_t>(filterDriveDest(o, slot))], 0.0f, 1.0f);
                        fltMods[static_cast<size_t>(o)][static_cast<size_t>(slot)] = fpMod;
                        fltCutoffs[static_cast<size_t>(o)][static_cast<size_t>(slot)] = computeFilterEffectiveCutoff(
                            voice,
                            fp,
                            deltas,
                            modulationEngine_,
                            o,
                            slot,
                            voiceMod1Mid[static_cast<size_t>(vIdx)],
                            calFilterTol,
                            sampleRate_);
                    }
                }

                for (int subOff = 0; subOff < chunk; subOff += stepLen)
                {
                    std::array<std::array<float, kControlBlockSize>, kNumAudioOutputs> ports{};

                    auto sumInputPort = [&](AudioInputPort inPort, float* dstBuf) noexcept
                    {
                        std::fill(dstBuf, dstBuf + stepLen, 0.0f);
                        const auto& ip = activePlan->inputs[static_cast<size_t>(inPort)];
                        for (int e = 0; e < ip.edgeCount; ++e)
                        {
                            const auto& ed = ip.edges[static_cast<size_t>(e)];
                            const float* srcPtr = ports[static_cast<size_t>(ed.source)].data();
                            const float g = ed.gain;
                            for (int i = 0; i < stepLen; ++i)
                                dstBuf[i] += srcPtr[i] * g;
                        }
                    };

                    for (int stepIdx = 0; stepIdx < activePlan->executionStepCount; ++stepIdx)
                    {
                        const AudioNodeId node = activePlan->executionOrder[static_cast<size_t>(stepIdx)];
                        switch (node)
                        {
                            case AudioNodeId::Osc1:
                            case AudioNodeId::Osc2:
                            case AudioNodeId::Osc3:
                            {
                                const int o = static_cast<int>(node);
                                if (oscRendered[static_cast<size_t>(vIdx)][static_cast<size_t>(o)])
                                {
                                    const float* srcPtr = voiceOscScratch_.data() +
                                                          (static_cast<size_t>(vIdx) * kNumOscillators + static_cast<size_t>(o)) * kControlBlockSize +
                                                          subOff;
                                    std::copy(srcPtr, srcPtr + stepLen, ports[static_cast<size_t>(o)].data());
                                }
                                break;
                            }
                            case AudioNodeId::FeedbackDelayRead:
                            {
                                std::fill(ports[static_cast<size_t>(AudioOutputPort::FeedbackDelayOut)].data(),
                                          ports[static_cast<size_t>(AudioOutputPort::FeedbackDelayOut)].data() + stepLen,
                                          voice.feedbackDelayZ1);
                                break;
                            }
                            case AudioNodeId::Filter1A:
                            case AudioNodeId::Filter1B:
                            case AudioNodeId::Filter2A:
                            case AudioNodeId::Filter2B:
                            case AudioNodeId::Filter3A:
                            case AudioNodeId::Filter3B:
                            {
                                const int flatSlot = static_cast<int>(node) - static_cast<int>(AudioNodeId::Filter1A);
                                const int o = flatSlot / kFiltersPerOsc;
                                const int slot = flatSlot % kFiltersPerOsc;
                                const auto inPort = static_cast<AudioInputPort>(static_cast<int>(AudioInputPort::Filter1AIn) + flatSlot);
                                const auto outPort = static_cast<AudioOutputPort>(static_cast<int>(AudioOutputPort::Filter1AOut) + flatSlot);

                                float* buf = ports[static_cast<size_t>(outPort)].data();
                                sumInputPort(inPort, buf);
                                const auto& fpMod = fltMods[static_cast<size_t>(o)][static_cast<size_t>(slot)];
                                if (!fpMod.bypass)
                                {
                                    filterEngine_.processSingleVoiceSlot(
                                        voice.filterStates[static_cast<size_t>(flatSlot)],
                                        fpMod,
                                        fltCutoffs[static_cast<size_t>(o)][static_cast<size_t>(slot)],
                                        buf,
                                        stepLen,
                                        vIdx * kTotalFilterSlotsPerVoice + flatSlot);
                                }
                                for (int i = 0; i < stepLen; ++i)
                                    fltPeak[static_cast<size_t>(flatSlot)] = std::max(fltPeak[static_cast<size_t>(flatSlot)], std::abs(buf[i]));
                                break;
                            }
                            case AudioNodeId::AmpVca1:
                            case AudioNodeId::AmpVca2:
                            case AudioNodeId::AmpVca3:
                            {
                                const int o = static_cast<int>(node) - static_cast<int>(AudioNodeId::AmpVca1);
                                const auto inPort = static_cast<AudioInputPort>(static_cast<int>(AudioInputPort::AmpVca1In) + o);
                                const auto outPort = static_cast<AudioOutputPort>(static_cast<int>(AudioOutputPort::AmpVca1Out) + o);

                                float* buf = ports[static_cast<size_t>(outPort)].data();
                                sumInputPort(inPort, buf);

                                const auto& envPair = (ampEnvMode == AmpEnvMode::Master)
                                                          ? voiceMasterEnvs[static_cast<size_t>(vIdx)]
                                                          : voiceAmpOscEnvs[static_cast<size_t>(vIdx)][static_cast<size_t>(o)];
                                const float envStep = (envPair.end - envPair.start) / static_cast<float>(chunk);
                                float env = envPair.start + envStep * static_cast<float>(subOff);
                                for (int i = 0; i < stepLen; ++i)
                                {
                                    buf[i] *= env * velGain;
                                    env += envStep;
                                }
                                break;
                            }
                            case AudioNodeId::VoiceMixer:
                            {
                                float* mixL = ports[static_cast<size_t>(AudioOutputPort::VoiceMixerL)].data();
                                float* mixR = ports[static_cast<size_t>(AudioOutputPort::VoiceMixerR)].data();
                                std::fill(mixL, mixL + stepLen, 0.0f);
                                std::fill(mixR, mixR + stepLen, 0.0f);

                                std::array<float, kControlBlockSize> tmpIn{};
                                for (int o = 0; o < kNumOscillators; ++o)
                                {
                                    const auto inPort = static_cast<AudioInputPort>(static_cast<int>(AudioInputPort::MixerIn1) + o);
                                    sumInputPort(inPort, tmpIn.data());

                                    const float panMod = deltas[static_cast<size_t>(oscDestFor(o).pan)];
                                    const float totalPan = std::clamp(oscParams[static_cast<size_t>(o)].pan + panMod + voice.tolerancePan * calPanSpread, -1.0f, 1.0f);
                                    const float panAngle = (totalPan + 1.0f) * 0.78539816f;
                                    const float panL = std::cos(panAngle);
                                    const float panR = std::sin(panAngle);
                                    for (int i = 0; i < stepLen; ++i)
                                    {
                                        mixL[i] += tmpIn[static_cast<size_t>(i)] * panL;
                                        mixR[i] += tmpIn[static_cast<size_t>(i)] * panR;
                                    }
                                }
                                break;
                            }
                            case AudioNodeId::VoiceOut:
                            {
                                const auto& ip = activePlan->inputs[static_cast<size_t>(AudioInputPort::VoiceOutIn)];
                                float lastV_L = 0.0f;
                                float lastV_R = 0.0f;
                                if (ip.state != InputInheritanceState::Disconnected)
                                {
                                    for (int e = 0; e < ip.edgeCount; ++e)
                                    {
                                        const auto& ed = ip.edges[static_cast<size_t>(e)];
                                        const float g = ed.gain;
                                        if (ed.source == AudioOutputPort::VoiceMixerL)
                                        {
                                            const float* sL = ports[static_cast<size_t>(AudioOutputPort::VoiceMixerL)].data();
                                            const float* sR = ports[static_cast<size_t>(AudioOutputPort::VoiceMixerR)].data();
                                            for (int i = 0; i < stepLen; ++i)
                                            {
                                                const float l = sL[i] * g;
                                                const float r = sR[i] * g;
                                                voiceLeftScratch_[static_cast<size_t>(subOff + i)] += l;
                                                voiceRightScratch_[static_cast<size_t>(subOff + i)] += r;
                                                if (i == stepLen - 1)
                                                {
                                                    lastV_L += l;
                                                    lastV_R += r;
                                                }
                                            }
                                        }
                                        else if (ed.source == AudioOutputPort::VoiceMixerR)
                                        {
                                            const float* sR = ports[static_cast<size_t>(AudioOutputPort::VoiceMixerR)].data();
                                            for (int i = 0; i < stepLen; ++i)
                                            {
                                                const float r = sR[i] * g;
                                                voiceRightScratch_[static_cast<size_t>(subOff + i)] += r;
                                                if (i == stepLen - 1)
                                                    lastV_R += r;
                                            }
                                        }
                                        else
                                        {
                                            const float* sM = ports[static_cast<size_t>(ed.source)].data();
                                            for (int i = 0; i < stepLen; ++i)
                                            {
                                                const float v = sM[i] * g * 0.70710678f;
                                                voiceLeftScratch_[static_cast<size_t>(subOff + i)] += v;
                                                voiceRightScratch_[static_cast<size_t>(subOff + i)] += v;
                                                if (i == stepLen - 1)
                                                {
                                                    lastV_L += v;
                                                    lastV_R += v;
                                                }
                                            }
                                        }
                                    }
                                }
                                if (subOff + stepLen == chunk)
                                {
                                    voice.lastSampleL = lastV_L;
                                    voice.lastSampleR = lastV_R;
                                }
                                break;
                            }
                            case AudioNodeId::FeedbackDelayWrite:
                            {
                                std::array<float, kControlBlockSize> fbBuf{};
                                sumInputPort(AudioInputPort::FeedbackDelayIn, fbBuf.data());
                                voice.feedbackDelayZ1 = std::tanh(fbBuf[static_cast<size_t>(stepLen - 1)]);
                                break;
                            }
                            default:
                                break;
                        }
                    }
                }
            }
        }

        voiceManager_.renderGhostTails(voiceLeftScratch_.data(), voiceRightScratch_.data(), chunk);
        voiceManager_.advanceVoiceControls(chunk, ampEnvMode, oscBypassed);

        FxModOffsets fxChunkMods;
        modulationEngine_.computeFxModOffsets(fxChunkMods);
        const float masterGain = dbToGainSafe(masterGainDb + fxChunkMods.masterGainDb);

        const float noiseAmp = calNoise * 2.5e-5f;
        const float railBiasShift = calRailBias * 0.18f;
        const float railBiasDc = std::tanh(railBiasShift);
        for (int i = 0; i < chunk; ++i)
        {
            float sL = voiceLeftScratch_[static_cast<size_t>(i)] * masterGain;
            float sR = voiceRightScratch_[static_cast<size_t>(i)] * masterGain;
            if (noiseAmp > 0.0f && curActiveCount > 0)
            {
                const float microHiss = (static_cast<float>((i * 1103515245 + 12345) & 0xFF) / 127.5f - 1.0f) * noiseAmp;
                sL += microHiss;
                sR -= microHiss;
            }
            if (std::abs(railBiasShift) > 1.0e-4f)
            {
                sL = std::tanh(sL + railBiasShift) - railBiasDc;
                sR = std::tanh(sR + railBiasShift) - railBiasDc;
            }
            else
            {
                sL = std::tanh(sL);
                sR = std::tanh(sR);
            }
            outL[startSample + processed + i] += sL;
            if (outR != nullptr)
                outR[startSample + processed + i] += sR;
        }

        for (int o = 0; o < kNumOscillators; ++o)
            telemetry_.oscActivity[static_cast<size_t>(o)].store(oscPeak[static_cast<size_t>(o)], std::memory_order_relaxed);
        for (int s = 0; s < kTotalFilterSlotsPerVoice; ++s)
            telemetry_.filterActivity[static_cast<size_t>(s)].store(fltPeak[static_cast<size_t>(s)], std::memory_order_relaxed);
        for (int e = 0; e < kNumOscillators + 1 + kNumModEnvs; ++e)
            telemetry_.envActivity[static_cast<size_t>(e)].store(envPeak[static_cast<size_t>(e)], std::memory_order_relaxed);
        for (int l = 0; l < kNumMasterLfos; ++l)
            telemetry_.lfoValues[static_cast<size_t>(l)].store(masterLfosNow[static_cast<size_t>(l)], std::memory_order_relaxed);

        processed += chunk;
    }
}

void AudioEngine::processBlock(juce::AudioBuffer<float>& buffer,
                               juce::MidiBuffer& midiMessages,
                               double hostBpm) noexcept
{
    juce::ScopedNoDenormals noDenormals;

    RoutingGraph::AudioReaderGuard graphGuard(routingGraph_);
    dsp::ModulationEngine::AudioReaderGuard modGuard(modulationEngine_);

    const int numChannels = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();
    if (numChannels <= 0 || numSamples <= 0)
        return;

    hostBpm_ = (hostBpm > 0.0) ? hostBpm : 120.0;
    buffer.clear();

    voiceManager_.setMaxVoices(static_cast<int>(loadRaw(params_.voiceCount, static_cast<float>(kDefaultVoices))));
    voiceManager_.setPlayMode(static_cast<PlayMode>(static_cast<int>(loadRaw(params_.playMode, 0.0f))));
    voiceManager_.setNotePriority(static_cast<NotePriority>(static_cast<int>(loadRaw(params_.notePriority, 0.0f))));
    voiceManager_.setGlideMs(loadRaw(params_.glideMs, 0.0f));

    std::array<float, kNumOscillators> startPhases{};
    for (int o = 0; o < kNumOscillators; ++o)
        startPhases[static_cast<size_t>(o)] = loadRaw(params_.osc[static_cast<size_t>(o)].phase, 0.0f);

    std::array<dsp::LfoParams, kNumMasterLfos> lfoParams{};
    for (int l = 0; l < kNumMasterLfos; ++l)
        lfoParams[static_cast<size_t>(l)] = readLfoParams(params_.lfo[static_cast<size_t>(l)]);

    float* outL = buffer.getWritePointer(0);
    float* outR = (numChannels >= 2) ? buffer.getWritePointer(1) : nullptr;

    int cursor = 0;
    for (const auto metadata : midiMessages)
    {
        const int eventSample = std::clamp(metadata.samplePosition, 0, numSamples);
        if (eventSample > cursor)
        {
            renderSubBlock(cursor, eventSample - cursor, outL, outR, lfoParams);
            cursor = eventSample;
        }
        handleMidiMessage(metadata.getMessage(), startPhases, lfoParams);
    }
    if (cursor < numSamples)
        renderSubBlock(cursor, numSamples - cursor, outL, outR, lfoParams);

    FxModOffsets fxOffsets;
    const dsp::FxChainParams fxParams = readFxChainParams(params_.fx);
    const bool anyFxEnabled = !fxParams.eqBypass || !fxParams.crunchBypass || !fxParams.delayBypass ||
                              !fxParams.reverbBypass || !fxParams.distBypass || !fxParams.vhsBypass ||
                              !fxParams.chorusBypass || !fxParams.bitcrushBypass;
    std::array<float, kNumFxModules> fxAct{};
    if (anyFxEnabled || voiceManager_.getActiveVoiceCount() > 0 || voiceManager_.hasAnyGhostTails())
    {
        if (anyFxEnabled && modulationEngine_.getActiveRouteCount() > 0)
            modulationEngine_.computeFxModOffsets(fxOffsets);
        effectsChain_.process(buffer, fxParams, hostBpm_, fxOffsets, &fxAct);
    }

    const float peakL = buffer.getMagnitude(0, 0, numSamples);
    const float peakR = (numChannels >= 2) ? buffer.getMagnitude(1, 0, numSamples) : peakL;

    for (int f = 0; f < kNumFxModules; ++f)
        telemetry_.fxActivity[static_cast<size_t>(f)].store(fxAct[static_cast<size_t>(f)], std::memory_order_relaxed);

    telemetry_.activeVoiceCount.store(static_cast<uint32_t>(voiceManager_.getActiveVoiceCount()), std::memory_order_relaxed);
    telemetry_.activeVoiceMask.store(voiceManager_.getActiveVoiceMask(), std::memory_order_relaxed);
    telemetry_.voiceStealCount.store(voiceManager_.getStealCount(), std::memory_order_relaxed);
    telemetry_.masterPeakLeft.store(peakL, std::memory_order_relaxed);
    telemetry_.masterPeakRight.store(peakR, std::memory_order_relaxed);
    telemetry_.lastBlockSize.store(numSamples, std::memory_order_relaxed);
    telemetry_.sequenceCounter.fetch_add(1, std::memory_order_release);
}

} // namespace circular::engine
