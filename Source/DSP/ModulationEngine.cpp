#include "ModulationEngine.h"

#include <algorithm>
#include <cmath>

namespace circular::dsp
{

namespace
{

constexpr double kPiD = 3.14159265358979323846;
constexpr double kTwoPiD = 6.28318530717958647692;

inline float nextRandFloat(uint32_t& seed) noexcept
{
    seed = seed * 1664525u + 1013904223u;
    return static_cast<float>(static_cast<int32_t>(seed)) * 4.65661287e-10f; // [-1, 1)
}

inline float evalShapeAtPhase(LfoShape shape, double phase, const LfoInstanceState& state) noexcept
{
    const float p = static_cast<float>(phase - std::floor(phase));
    switch (shape)
    {
        case LfoShape::Sine:
            return std::sin(static_cast<float>(kTwoPiD) * p);
        case LfoShape::Triangle:
            return 4.0f * std::abs(p - std::floor(p + 0.75f) + 0.25f) - 1.0f;
        case LfoShape::Saw:
            return 2.0f * p - 1.0f;
        case LfoShape::ReverseSaw:
            return 1.0f - 2.0f * p;
        case LfoShape::Square:
            return (p < 0.5f) ? 1.0f : -1.0f;
        case LfoShape::SampleAndHold:
            return state.sampleAndHold;
        case LfoShape::SmoothedRandom:
        {
            const float mu = 0.5f - 0.5f * std::cos(static_cast<float>(kPiD) * p);
            return state.prevRand + mu * (state.nextRand - state.prevRand);
        }
    }
    return 0.0f;
}

inline bool isBipolarSource(ModSource src) noexcept
{
    switch (src)
    {
        case ModSource::Lfo1:
        case ModSource::Lfo2:
        case ModSource::Lfo3:
        case ModSource::Lfo4:
        case ModSource::KeyTrack:
        case ModSource::PitchBend:
            return true;
        default:
            return false;
    }
}

inline ModDest filterSlotIndexToModDest(int flatSlotIdx) noexcept
{
    switch (flatSlotIdx)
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

} // namespace

void LfoInstanceState::reset(float initialPhase, float fadeMs, uint32_t seed) noexcept
{
    phase = static_cast<double>(std::clamp(initialPhase, 0.0f, 0.999999f));
    fadeGain = (fadeMs > 0.5f) ? 0.0f : 1.0f;
    rngSeed = (seed != 0u) ? seed : 0x9E3779B9u;
    sampleAndHold = nextRandFloat(rngSeed);
    prevRand = sampleAndHold;
    nextRand = nextRandFloat(rngSeed);
}

ModulationEngine::ModulationEngine()
{
    reset();
}

ModulationEngine::~ModulationEngine()
{
    const auto* active = activeTable_.load(std::memory_order_relaxed);
    for (auto* t : retiredTables_)
        delete t;
    retiredTables_.clear();
    if (active != nullptr && active != &defaultTable_)
        delete active;
}

void ModulationEngine::prepare(double sampleRate, int maxBlockSize) noexcept
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    maxBlockSize_ = maxBlockSize > 0 ? maxBlockSize : 512;
    reset();
}

void ModulationEngine::reset() noexcept
{
    for (int i = 0; i < kNumMasterLfos; ++i)
    {
        masterLfos_[static_cast<size_t>(i)].reset(
            0.0f,
            0.0f,
            static_cast<uint32_t>((i + 1) * 747796405u + 2891336453u));
        masterLfoValues_[static_cast<size_t>(i)] = 0.0f;
    }
    targetModWheel_ = 0.0f;
    smoothedModWheel_ = 0.0f;
    targetAftertouch_ = 0.0f;
    smoothedAftertouch_ = 0.0f;
    targetPitchBend_ = 0.0f;
    smoothedPitchBend_ = 0.0f;
}

void ModulationEngine::setRouteTable(const std::vector<ModRoute>& routes,
                                     const std::array<InputInheritanceState, kNumModDests>& destStates)
{
    auto* next = new ModRouteTable();
    next->destStates = destStates;
    const int capped = std::min(static_cast<int>(routes.size()), kMaxMatrixRoutes);
    next->count = capped;
    for (int i = 0; i < capped; ++i)
        next->routes[static_cast<size_t>(i)] = routes[static_cast<size_t>(i)];

    std::lock_guard<std::mutex> lock(writerMutex_);
    next->version = ++nextVersion_;
    const auto* prev = activeTable_.exchange(next, std::memory_order_acq_rel);
    if (prev != nullptr && prev != &defaultTable_)
        retiredTables_.push_back(const_cast<ModRouteTable*>(prev));

    if (audioReaders_.load(std::memory_order_acquire) == 0u)
    {
        for (auto* t : retiredTables_)
            delete t;
        retiredTables_.clear();
    }
}

void ModulationEngine::setModWheel(float normalized01) noexcept
{
    targetModWheel_ = std::clamp(normalized01, 0.0f, 1.0f);
}

void ModulationEngine::setAftertouch(float normalized01) noexcept
{
    targetAftertouch_ = std::clamp(normalized01, 0.0f, 1.0f);
}

void ModulationEngine::setPitchBend(float normalizedNeg1To1) noexcept
{
    targetPitchBend_ = std::clamp(normalizedNeg1To1, -1.0f, 1.0f);
}

void ModulationEngine::triggerMasterLfos(const std::array<LfoParams, kNumMasterLfos>& lfoParams) noexcept
{
    for (int i = 0; i < kNumMasterLfos; ++i)
    {
        const auto& p = lfoParams[static_cast<size_t>(i)];
        if (p.retrigger && !p.polyMode)
        {
            masterLfos_[static_cast<size_t>(i)].reset(
                p.startPhase,
                p.fadeMs,
                masterLfos_[static_cast<size_t>(i)].rngSeed ^ 0xA5A55A5Au);
        }
    }
}

double ModulationEngine::syncDivToBeats(int syncDivIdx) noexcept
{
    static constexpr std::array<double, 13> kBeats{
        0.125,          // 1/32
        0.25,           // 1/16
        1.0 / 6.0,      // 1/16T
        0.5,            // 1/8
        1.0 / 3.0,      // 1/8T
        0.75,           // 1/8D
        1.0,            // 1/4
        2.0 / 3.0,      // 1/4T
        1.5,            // 1/4D
        2.0,            // 1/2
        4.0,            // 1/1
        8.0,            // 2/1
        16.0            // 4/1
    };
    const int idx = std::clamp(syncDivIdx, 0, static_cast<int>(kBeats.size()) - 1);
    return kBeats[static_cast<size_t>(idx)];
}

float ModulationEngine::modDestScale(ModDest dest) noexcept
{
    switch (dest)
    {
        case ModDest::Osc1Pitch:
        case ModDest::Osc2Pitch:
        case ModDest::Osc3Pitch:
        case ModDest::AllOscPitch:
            return 24.0f; // +/- 24 semitones
        case ModDest::Osc1Shape:
        case ModDest::Osc2Shape:
        case ModDest::Osc3Shape:
            return 0.5f;
        case ModDest::Osc1Level:
        case ModDest::Osc2Level:
        case ModDest::Osc3Level:
        case ModDest::Osc1Pan:
        case ModDest::Osc2Pan:
        case ModDest::Osc3Pan:
            return 1.0f;
        case ModDest::Flt1ACutoff:
        case ModDest::Flt1BCutoff:
        case ModDest::Flt2ACutoff:
        case ModDest::Flt2BCutoff:
        case ModDest::Flt3ACutoff:
        case ModDest::Flt3BCutoff:
        case ModDest::AllFltCutoff:
            return 4.0f; // +/- 4 octaves
        case ModDest::Flt1ARes:
        case ModDest::Flt1BRes:
        case ModDest::Flt2ARes:
        case ModDest::Flt2BRes:
        case ModDest::Flt3ARes:
        case ModDest::Flt3BRes:
        case ModDest::Flt1ADrive:
        case ModDest::Flt1BDrive:
        case ModDest::Flt2ADrive:
        case ModDest::Flt2BDrive:
        case ModDest::Flt3ADrive:
        case ModDest::Flt3BDrive:
            return 0.5f;
        case ModDest::Lfo1Rate:
        case ModDest::Lfo2Rate:
        case ModDest::Lfo3Rate:
        case ModDest::Lfo4Rate:
            return 3.0f; // +/- 3 octaves
        case ModDest::FxBitcrushBits:
            return 12.0f; // +/- 12 bits
        case ModDest::FxBitcrushSampleRate:
            return 4.0f; // +/- 4 octaves
        case ModDest::FxVhsWow:
        case ModDest::FxDelayMix:
        case ModDest::FxReverbMix:
        case ModDest::FxChorusDepth:
        case ModDest::FxDistDrive:
            return 0.5f;
        case ModDest::MasterGain:
            return 12.0f; // +/- 12 dB
        default:
            return 1.0f;
    }
}

float ModulationEngine::stepLfoBlock(LfoInstanceState& state,
                                     const LfoParams& params,
                                     double sampleRate,
                                     double hostBpm,
                                     float rateModOctaves,
                                     int numSamples) noexcept
{
    if (sampleRate <= 0.0 || numSamples <= 0)
        return 0.0f;

    const double baseHz = params.syncOn
                              ? (std::clamp(hostBpm, 20.0, 400.0) / 60.0) / syncDivToBeats(params.syncDiv)
                              : static_cast<double>(std::clamp(params.rateHz, 0.01f, 80.0f));
    const double effHz = (rateModOctaves == 0.0f)
                             ? baseHz
                             : std::clamp(baseHz * std::pow(2.0, std::clamp(static_cast<double>(rateModOctaves), -4.0, 4.0)),
                                          0.002,
                                          100.0);

    if (params.fadeMs > 0.5f)
    {
        const float fadeStep = static_cast<float>(static_cast<double>(numSamples) / (0.001 * static_cast<double>(params.fadeMs) * sampleRate));
        state.fadeGain = std::min(1.0f, state.fadeGain + fadeStep);
    }
    else
    {
        state.fadeGain = 1.0f;
    }

    const double phaseDelta = effHz * static_cast<double>(numSamples) / sampleRate;
    const double midPhase = state.phase + 0.5 * phaseDelta;

    float rawVal = evalShapeAtPhase(params.shape, midPhase, state);
    if (!params.bipolar)
        rawVal = 0.5f * (rawVal + 1.0f);
    rawVal *= state.fadeGain;

    state.phase += phaseDelta;
    if (state.phase >= 1.0)
    {
        const int wraps = static_cast<int>(std::floor(state.phase));
        state.phase -= static_cast<double>(wraps);
        state.sampleAndHold = nextRandFloat(state.rngSeed);
        state.prevRand = state.nextRand;
        state.nextRand = nextRandFloat(state.rngSeed);
    }

    return rawVal;
}

std::array<float, kNumMasterLfos> ModulationEngine::getMasterLfoRateModOctaves() const noexcept
{
    std::array<float, kNumMasterLfos> out{};
    const auto* tbl = activeTable_.load(std::memory_order_acquire);
    for (int i = 0; i < tbl->count; ++i)
    {
        const auto& r = tbl->routes[static_cast<size_t>(i)];
        if (!r.enabled || r.source == ModSource::None)
            continue;

        int lfoIdx = -1;
        if (r.dest == ModDest::Lfo1Rate) lfoIdx = 0;
        else if (r.dest == ModDest::Lfo2Rate) lfoIdx = 1;
        else if (r.dest == ModDest::Lfo3Rate) lfoIdx = 2;
        else if (r.dest == ModDest::Lfo4Rate) lfoIdx = 3;
        if (lfoIdx < 0)
            continue;

        if (tbl->destStates[static_cast<size_t>(r.dest)] == InputInheritanceState::Disconnected)
            continue;

        float src = 0.0f;
        switch (r.source)
        {
            case ModSource::Lfo1: src = masterLfoValues_[0]; break;
            case ModSource::Lfo2: src = masterLfoValues_[1]; break;
            case ModSource::Lfo3: src = masterLfoValues_[2]; break;
            case ModSource::Lfo4: src = masterLfoValues_[3]; break;
            case ModSource::ModWheel: src = smoothedModWheel_; break;
            case ModSource::Aftertouch: src = smoothedAftertouch_; break;
            case ModSource::PitchBend: src = smoothedPitchBend_; break;
            default: break;
        }
        if (!r.bipolar && isBipolarSource(r.source))
            src = std::clamp(0.5f * (src + 1.0f), 0.0f, 1.0f);

        out[static_cast<size_t>(lfoIdx)] += src * r.depth * modDestScale(r.dest);
    }
    return out;
}

void ModulationEngine::advanceControlBlock(int numSamples,
                                           const std::array<LfoParams, kNumMasterLfos>& lfoParams,
                                           double hostBpm) noexcept
{
    if (numSamples <= 0 || sampleRate_ <= 0.0)
        return;

    const float alpha = 1.0f - std::exp(-static_cast<float>(numSamples) / static_cast<float>(0.005 * sampleRate_));
    smoothedModWheel_ += alpha * (targetModWheel_ - smoothedModWheel_);
    smoothedAftertouch_ += alpha * (targetAftertouch_ - smoothedAftertouch_);
    smoothedPitchBend_ += alpha * (targetPitchBend_ - smoothedPitchBend_);

    const auto rateMods = getMasterLfoRateModOctaves();
    for (int i = 0; i < kNumMasterLfos; ++i)
    {
        masterLfoValues_[static_cast<size_t>(i)] = stepLfoBlock(
            masterLfos_[static_cast<size_t>(i)],
            lfoParams[static_cast<size_t>(i)],
            sampleRate_,
            hostBpm,
            rateMods[static_cast<size_t>(i)],
            numSamples);
    }
}

void ModulationEngine::computeVoiceModDeltas(const VoiceModInputs& inputs,
                                             const std::array<LfoParams, kNumMasterLfos>& lfoParams,
                                             std::array<float, kNumModDests>& outDeltas) const noexcept
{
    outDeltas.fill(0.0f);
    const auto* tbl = activeTable_.load(std::memory_order_acquire);

    for (int i = 0; i < tbl->count; ++i)
    {
        const auto& r = tbl->routes[static_cast<size_t>(i)];
        if (!r.enabled || r.source == ModSource::None || r.dest == ModDest::None)
            continue;

        const auto dstIdx = static_cast<size_t>(r.dest);
        if (tbl->destStates[dstIdx] == InputInheritanceState::Disconnected)
            continue;

        float src = 0.0f;
        switch (r.source)
        {
            case ModSource::Lfo1:
                src = (lfoParams[0].polyMode && inputs.voiceLfoValues != nullptr) ? (*inputs.voiceLfoValues)[0] : masterLfoValues_[0];
                break;
            case ModSource::Lfo2:
                src = (lfoParams[1].polyMode && inputs.voiceLfoValues != nullptr) ? (*inputs.voiceLfoValues)[1] : masterLfoValues_[1];
                break;
            case ModSource::Lfo3:
                src = (lfoParams[2].polyMode && inputs.voiceLfoValues != nullptr) ? (*inputs.voiceLfoValues)[2] : masterLfoValues_[2];
                break;
            case ModSource::Lfo4:
                src = (lfoParams[3].polyMode && inputs.voiceLfoValues != nullptr) ? (*inputs.voiceLfoValues)[3] : masterLfoValues_[3];
                break;
            case ModSource::ModEnv1: src = inputs.modEnv1; break;
            case ModSource::ModEnv2: src = inputs.modEnv2; break;
            case ModSource::AmpEnv1: src = inputs.ampEnv1; break;
            case ModSource::AmpEnv2: src = inputs.ampEnv2; break;
            case ModSource::AmpEnv3: src = inputs.ampEnv3; break;
            case ModSource::AmpMasterEnv: src = inputs.ampMasterEnv; break;
            case ModSource::Velocity: src = inputs.velocity; break;
            case ModSource::KeyTrack: src = inputs.keyTrack; break;
            case ModSource::ModWheel: src = smoothedModWheel_; break;
            case ModSource::Aftertouch: src = smoothedAftertouch_; break;
            case ModSource::PitchBend: src = smoothedPitchBend_; break;
            default: break;
        }

        if (!r.bipolar && isBipolarSource(r.source))
            src = std::clamp(0.5f * (src + 1.0f), 0.0f, 1.0f);

        outDeltas[dstIdx] += src * r.depth * modDestScale(r.dest);
    }
}

void ModulationEngine::computeFxModOffsets(FxModOffsets& outFx) const noexcept
{
    outFx = FxModOffsets{};
    const auto* tbl = activeTable_.load(std::memory_order_acquire);

    for (int i = 0; i < tbl->count; ++i)
    {
        const auto& r = tbl->routes[static_cast<size_t>(i)];
        if (!r.enabled || r.source == ModSource::None)
            continue;

        const auto dstIdx = static_cast<size_t>(r.dest);
        if (tbl->destStates[dstIdx] == InputInheritanceState::Disconnected)
            continue;

        float src = 0.0f;
        switch (r.source)
        {
            case ModSource::Lfo1: src = masterLfoValues_[0]; break;
            case ModSource::Lfo2: src = masterLfoValues_[1]; break;
            case ModSource::Lfo3: src = masterLfoValues_[2]; break;
            case ModSource::Lfo4: src = masterLfoValues_[3]; break;
            case ModSource::ModWheel: src = smoothedModWheel_; break;
            case ModSource::Aftertouch: src = smoothedAftertouch_; break;
            case ModSource::PitchBend: src = smoothedPitchBend_; break;
            default: break;
        }

        if (!r.bipolar && isBipolarSource(r.source))
            src = std::clamp(0.5f * (src + 1.0f), 0.0f, 1.0f);

        const float delta = src * r.depth * modDestScale(r.dest);
        switch (r.dest)
        {
            case ModDest::FxBitcrushBits: outFx.bitcrushBits += delta; break;
            case ModDest::FxBitcrushSampleRate: outFx.bitcrushSampleRateOct += delta; break;
            case ModDest::FxVhsWow: outFx.vhsWow += delta; break;
            case ModDest::FxDelayMix: outFx.delayMix += delta; break;
            case ModDest::FxReverbMix: outFx.reverbMix += delta; break;
            case ModDest::FxChorusDepth: outFx.chorusDepth += delta; break;
            case ModDest::FxDistDrive: outFx.distDrive += delta; break;
            case ModDest::MasterGain: outFx.masterGainDb += delta; break;
            default: break;
        }
    }
}

bool ModulationEngine::isFilterEnvNormalInherited(int flatFilterSlotIdx) const noexcept
{
    const ModDest dst = filterSlotIndexToModDest(flatFilterSlotIdx);
    if (dst == ModDest::None)
        return true;
    const auto* tbl = activeTable_.load(std::memory_order_acquire);
    return tbl->destStates[static_cast<size_t>(dst)] == InputInheritanceState::InheritDefault;
}

} // namespace circular::dsp
