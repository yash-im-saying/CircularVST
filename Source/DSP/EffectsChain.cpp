#include "EffectsChain.h"
#include "ModulationEngine.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace circular::dsp
{

namespace
{

constexpr double kPiD = 3.14159265358979323846;
constexpr double kTwoPiD = 6.28318530717958647692;

inline float sanitize(float x) noexcept
{
    if (!std::isfinite(x))
        return 0.0f;
    return (std::abs(x) < 1.0e-20f) ? 0.0f : x;
}

inline float fastTanh(float x) noexcept
{
    const float c = std::clamp(x, -4.5f, 4.5f);
    const float c2 = c * c;
    return c * (27.0f + c2) / (27.0f + 9.0f * c2);
}

inline float nextRandBi(uint32_t& seed) noexcept
{
    seed = seed * 1664525u + 1013904223u;
    return static_cast<float>(static_cast<int32_t>(seed)) * 4.65661287e-10f;
}

inline float readFracCircular(const float* buf, int maskOrLen, int writeIdx, float delaySamples, bool powerOfTwo = true) noexcept
{
    const float maxD = static_cast<float>(maskOrLen - 3);
    const float d = std::clamp(delaySamples, 1.0f, maxD);
    float pos = static_cast<float>(writeIdx) - d;
    if (pos < 0.0f)
        pos += static_cast<float>(maskOrLen);

    int i0 = static_cast<int>(pos);
    const float frac = pos - static_cast<float>(i0);
    int i1 = i0 + 1;
    if (powerOfTwo)
    {
        const int m = maskOrLen - 1;
        i0 &= m;
        i1 &= m;
    }
    else
    {
        i0 %= maskOrLen;
        i1 %= maskOrLen;
    }
    return buf[i0] + frac * (buf[i1] - buf[i0]);
}

inline uint64_t packOrder(const std::array<FxType, kNumFxModules>& order) noexcept
{
    uint64_t packed = 0;
    for (int i = 0; i < kNumFxModules; ++i)
        packed |= (static_cast<uint64_t>(static_cast<int>(order[static_cast<size_t>(i)]) & 0xFF) << (i * 8));
    return packed;
}

inline std::array<FxType, kNumFxModules> unpackOrder(uint64_t packed) noexcept
{
    std::array<FxType, kNumFxModules> out{};
    for (int i = 0; i < kNumFxModules; ++i)
    {
        const int v = static_cast<int>((packed >> (i * 8)) & 0xFFu);
        out[static_cast<size_t>(i)] = static_cast<FxType>(std::clamp(v, 0, kNumFxModules - 1));
    }
    return out;
}

struct BqCoeffs
{
    double b0{1.0}, b1{0.0}, b2{0.0}, a1{0.0}, a2{0.0};
};

BqCoeffs calcLowpass2(double sr, double fc, double q) noexcept
{
    const double w0 = kTwoPiD * std::clamp(fc, 20.0, sr * 0.45) / sr;
    const double cw = std::cos(w0);
    const double alpha = std::sin(w0) / (2.0 * std::max(0.1, q));
    const double a0 = 1.0 + alpha;
    return {(1.0 - cw) * 0.5 / a0, (1.0 - cw) / a0, (1.0 - cw) * 0.5 / a0, -2.0 * cw / a0, (1.0 - alpha) / a0};
}

BqCoeffs calcHighpass2(double sr, double fc, double q) noexcept
{
    const double w0 = kTwoPiD * std::clamp(fc, 20.0, sr * 0.45) / sr;
    const double cw = std::cos(w0);
    const double alpha = std::sin(w0) / (2.0 * std::max(0.1, q));
    const double a0 = 1.0 + alpha;
    return {(1.0 + cw) * 0.5 / a0, -(1.0 + cw) / a0, (1.0 + cw) * 0.5 / a0, -2.0 * cw / a0, (1.0 - alpha) / a0};
}

BqCoeffs calcLowShelf(double sr, double fc, double dbGain) noexcept
{
    const double A = std::pow(10.0, dbGain / 40.0);
    const double w0 = kTwoPiD * std::clamp(fc, 20.0, sr * 0.45) / sr;
    const double cw = std::cos(w0);
    const double alpha = std::sin(w0) / 2.0 * std::sqrt(2.0);
    const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;
    const double a0 = (A + 1.0) + (A - 1.0) * cw + twoSqrtAAlpha;
    return {
        (A * ((A + 1.0) - (A - 1.0) * cw + twoSqrtAAlpha)) / a0,
        (2.0 * A * ((A - 1.0) - (A + 1.0) * cw)) / a0,
        (A * ((A + 1.0) - (A - 1.0) * cw - twoSqrtAAlpha)) / a0,
        (-2.0 * ((A - 1.0) + (A + 1.0) * cw)) / a0,
        ((A + 1.0) + (A - 1.0) * cw - twoSqrtAAlpha) / a0
    };
}

BqCoeffs calcHighShelf(double sr, double fc, double dbGain) noexcept
{
    const double A = std::pow(10.0, dbGain / 40.0);
    const double w0 = kTwoPiD * std::clamp(fc, 20.0, sr * 0.45) / sr;
    const double cw = std::cos(w0);
    const double alpha = std::sin(w0) / 2.0 * std::sqrt(2.0);
    const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;
    const double a0 = (A + 1.0) - (A - 1.0) * cw + twoSqrtAAlpha;
    return {
        (A * ((A + 1.0) + (A - 1.0) * cw + twoSqrtAAlpha)) / a0,
        (-2.0 * A * ((A - 1.0) + (A + 1.0) * cw)) / a0,
        (A * ((A + 1.0) + (A - 1.0) * cw - twoSqrtAAlpha)) / a0,
        (2.0 * ((A - 1.0) - (A + 1.0) * cw)) / a0,
        ((A + 1.0) - (A - 1.0) * cw - twoSqrtAAlpha) / a0
    };
}

BqCoeffs calcPeaking(double sr, double fc, double q, double dbGain) noexcept
{
    const double A = std::pow(10.0, dbGain / 40.0);
    const double w0 = kTwoPiD * std::clamp(fc, 20.0, sr * 0.45) / sr;
    const double cw = std::cos(w0);
    const double alpha = std::sin(w0) / (2.0 * std::max(0.1, q));
    const double a0 = 1.0 + alpha / A;
    return {
        (1.0 + alpha * A) / a0,
        (-2.0 * cw) / a0,
        (1.0 - alpha * A) / a0,
        (-2.0 * cw) / a0,
        (1.0 - alpha / A) / a0
    };
}

} // namespace

EffectsChain::EffectsChain()
{
    resetOrderToDefault();
    prepare(48000.0, 512);
}

void EffectsChain::resetOrderToDefault()
{
    const std::array<FxType, kNumFxModules> def{
        FxType::EQ,
        FxType::Crunch,
        FxType::Delay,
        FxType::Reverb,
        FxType::Distortion,
        FxType::VHS,
        FxType::Chorus,
        FxType::BitCrusher
    };
    setOrder(def);
}

bool EffectsChain::setOrder(const std::array<FxType, kNumFxModules>& order)
{
    std::array<bool, kNumFxModules> seen{};
    for (const auto t : order)
    {
        const int idx = static_cast<int>(t);
        if (idx < 0 || idx >= kNumFxModules || seen[static_cast<size_t>(idx)])
            return false;
        seen[static_cast<size_t>(idx)] = true;
    }

    std::lock_guard<std::mutex> lock(orderMutex_);
    packedOrder_.store(packOrder(order), std::memory_order_release);
    return true;
}

std::array<FxType, kNumFxModules> EffectsChain::getOrder() const noexcept
{
    return unpackOrder(packedOrder_.load(std::memory_order_acquire));
}

nlohmann::json EffectsChain::orderToJson() const
{
    const auto ord = getOrder();
    nlohmann::json j = nlohmann::json::array();
    for (auto t : ord)
        j.push_back(static_cast<int>(t));
    return j;
}

bool EffectsChain::orderFromJson(const nlohmann::json& j)
{
    if (!j.is_array() || j.size() != kNumFxModules)
        return false;
    std::array<FxType, kNumFxModules> ord{};
    for (int i = 0; i < kNumFxModules; ++i)
        ord[static_cast<size_t>(i)] = static_cast<FxType>(j[static_cast<size_t>(i)].get<int>());
    return setOrder(ord);
}

void EffectsChain::prepare(double sampleRate, int maxBlockSize)
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    maxBlockSize_ = std::max(1, maxBlockSize);

    dryScratchL_.assign(static_cast<size_t>(std::max(maxBlockSize_, kMaxBlockSize)), 0.0f);
    dryScratchR_.assign(static_cast<size_t>(std::max(maxBlockSize_, kMaxBlockSize)), 0.0f);

    // Delay: next power of 2 covering >= 2.5s
    int dLen = 131072;
    const int minDelayNeed = static_cast<int>(sampleRate_ * 2.6) + 16;
    while (dLen < minDelayNeed)
        dLen *= 2;
    delayBufLen_ = dLen;
    delayBufL_.assign(static_cast<size_t>(delayBufLen_), 0.0f);
    delayBufR_.assign(static_cast<size_t>(delayBufLen_), 0.0f);

    // Reverb Pre-delay & 8 FDN lines (scaled proportionally to sampleRate)
    revPredelayLen_ = static_cast<int>(sampleRate_ * 0.30) + 16;
    revPredelayL_.assign(static_cast<size_t>(revPredelayLen_), 0.0f);
    revPredelayR_.assign(static_cast<size_t>(revPredelayLen_), 0.0f);

    static constexpr std::array<int, kFdnOrder> kBaseFdnPrimes{1489, 1787, 2111, 2473, 2857, 3251, 3691, 4219};
    for (int c = 0; c < kFdnOrder; ++c)
    {
        fdnLineLens_[static_cast<size_t>(c)] = static_cast<int>(std::ceil(kBaseFdnPrimes[static_cast<size_t>(c)] * (sampleRate_ / 48000.0))) + 16;
        fdnLines_[static_cast<size_t>(c)].assign(static_cast<size_t>(fdnLineLens_[static_cast<size_t>(c)]), 0.0f);
    }

    // VHS & Chorus power-of-2 delay lines
    vhsDelayLen_ = static_cast<int>(std::ceil(sampleRate_ * 0.05));
    int p2 = 1024;
    while (p2 < vhsDelayLen_ + 16)
        p2 *= 2;
    vhsDelayLen_ = p2;
    vhsDelayBufs_[0].assign(static_cast<size_t>(vhsDelayLen_), 0.0f);
    vhsDelayBufs_[1].assign(static_cast<size_t>(vhsDelayLen_), 0.0f);

    chorusBufLen_ = p2 * 2;
    chorusBufs_[0].assign(static_cast<size_t>(chorusBufLen_), 0.0f);
    chorusBufs_[1].assign(static_cast<size_t>(chorusBufLen_), 0.0f);

    reset();
}

void EffectsChain::reset() noexcept
{
    for (auto& pair : eqStates_)
    {
        pair[0].reset();
        pair[1].reset();
    }
    crunchDcX_.fill(0.0f);
    crunchDcY_.fill(0.0f);
    crunchToneState_.fill(0.0f);

    std::fill(delayBufL_.begin(), delayBufL_.end(), 0.0f);
    std::fill(delayBufR_.begin(), delayBufR_.end(), 0.0f);
    delayWriteIdx_ = 0;
    smoothedDelaySamples_ = static_cast<float>(0.38 * sampleRate_);
    delayDarkState_.fill(0.0f);
    delayModPhase_ = 0.0;

    std::fill(revPredelayL_.begin(), revPredelayL_.end(), 0.0f);
    std::fill(revPredelayR_.begin(), revPredelayR_.end(), 0.0f);
    revPredelayWriteIdx_ = 0;
    for (int c = 0; c < kFdnOrder; ++c)
        std::fill(fdnLines_[static_cast<size_t>(c)].begin(), fdnLines_[static_cast<size_t>(c)].end(), 0.0f);
    fdnWriteIdx_.fill(0);
    fdnDampState_.fill(0.0f);
    revDcX_.fill(0.0f);
    revDcY_.fill(0.0f);
    fdnModPhase_ = 0.0;

    distTiltState_.fill(0.0f);
    distPrevIn_.fill(0.0f);
    distPostState_.fill(0.0f);
    distDcX_.fill(0.0f);
    distDcY_.fill(0.0f);

    std::fill(vhsDelayBufs_[0].begin(), vhsDelayBufs_[0].end(), 0.0f);
    std::fill(vhsDelayBufs_[1].begin(), vhsDelayBufs_[1].end(), 0.0f);
    vhsWriteIdx_ = 0;
    vhsWowPhase_ = 0.0;
    vhsFlutterPhase_ = 0.27;
    vhsNoisePink_ = 0.0f;
    vhsDropoutEnv_ = 1.0f;
    vhsDropoutTimer_ = 0.0f;
    vhsSoftState_.fill(0.0f);
    vhsDcX_.fill(0.0f);
    vhsDcY_.fill(0.0f);

    std::fill(chorusBufs_[0].begin(), chorusBufs_[0].end(), 0.0f);
    std::fill(chorusBufs_[1].begin(), chorusBufs_[1].end(), 0.0f);
    chorusWriteIdx_ = 0;
    chorusPhase_ = 0.0;
    chorusFbState_.fill(0.0f);

    bitPreFilter_[0].reset();
    bitPreFilter_[1].reset();
    bitPostFilter_[0].reset();
    bitPostFilter_[1].reset();
    bitHoldSample_.fill(0.0f);
    bitPrevHoldSample_.fill(0.0f);
    bitSrPhase_ = 0.0;
    limiterEnv_ = 0.0f;
}

float EffectsChain::evaluateEqMagnitudeResponse(const FxChainParams& params,
                                                double sampleRate,
                                                double freqHz) noexcept
{
    if (params.eqBypass || params.eqMix <= 1.0e-4f)
        return 1.0f;

    const double sr = std::max(8000.0, sampleRate);
    const double f = std::clamp(freqHz, 10.0, sr * 0.49);
    const std::complex<double> zInv = std::polar(1.0, -kTwoPiD * f / sr);
    const std::complex<double> zInv2 = zInv * zInv;

    auto evalBq = [&](const BqCoeffs& c) -> std::complex<double>
    {
        return (c.b0 + c.b1 * zInv + c.b2 * zInv2) / (1.0 + c.a1 * zInv + c.a2 * zInv2);
    };

    std::complex<double> total(1.0, 0.0);
    if (params.eqHpHz > 22.0f)
        total *= evalBq(calcHighpass2(sr, params.eqHpHz, 0.7071));
    if (params.eqLpHz < 17900.0f)
        total *= evalBq(calcLowpass2(sr, params.eqLpHz, 0.7071));
    if (std::abs(params.eqLowDb) > 0.05f)
        total *= evalBq(calcLowShelf(sr, 120.0, params.eqLowDb));
    if (std::abs(params.eqMidDb) > 0.05f)
        total *= evalBq(calcPeaking(sr, params.eqMidHz, 0.85, params.eqMidDb));
    if (std::abs(params.eqHighDb) > 0.05f)
        total *= evalBq(calcHighShelf(sr, 4800.0, params.eqHighDb));

    const float mix = std::clamp(params.eqMix, 0.0f, 1.0f);
    const std::complex<double> blended = std::complex<double>(1.0 - mix, 0.0) + static_cast<double>(mix) * total;
    return static_cast<float>(std::abs(blended));
}

void EffectsChain::runEq(float* left, float* right, int numSamples, const FxChainParams& p, float& activity) noexcept
{
    if (p.eqBypass || p.eqMix <= 1.0e-4f)
    {
        activity = 0.0f;
        return;
    }

    const float mix = std::clamp(p.eqMix, 0.0f, 1.0f);
    const bool useHp = p.eqHpHz > 22.0f;
    const bool useLp = p.eqLpHz < 17900.0f;
    const bool useLow = std::abs(p.eqLowDb) > 0.05f;
    const bool useMid = std::abs(p.eqMidDb) > 0.05f;
    const bool useHigh = std::abs(p.eqHighDb) > 0.05f;

    if (!useHp && !useLp && !useLow && !useMid && !useHigh)
    {
        activity = 0.0f;
        return;
    }

    const std::array<BqCoeffs, 5> coeffs{
        useHp ? calcHighpass2(sampleRate_, p.eqHpHz, 0.7071) : BqCoeffs{},
        useLp ? calcLowpass2(sampleRate_, p.eqLpHz, 0.7071) : BqCoeffs{},
        useLow ? calcLowShelf(sampleRate_, 120.0, p.eqLowDb) : BqCoeffs{},
        useMid ? calcPeaking(sampleRate_, p.eqMidHz, 0.85, p.eqMidDb) : BqCoeffs{},
        useHigh ? calcHighShelf(sampleRate_, 4800.0, p.eqHighDb) : BqCoeffs{}
    };
    const std::array<bool, 5> activeFlags{useHp, useLp, useLow, useMid, useHigh};

    float peak = 0.0f;
    for (int i = 0; i < numSamples; ++i)
    {
        const float dryL = left[i];
        const float dryR = right[i];
        float wL = dryL;
        float wR = dryR;

        for (int b = 0; b < 5; ++b)
        {
            if (!activeFlags[static_cast<size_t>(b)])
                continue;
            const auto& c = coeffs[static_cast<size_t>(b)];
            auto& stL = eqStates_[static_cast<size_t>(b)][0];
            auto& stR = eqStates_[static_cast<size_t>(b)][1];

            const float outL = static_cast<float>(c.b0) * wL + stL.z1;
            stL.z1 = sanitize(static_cast<float>(c.b1) * wL - static_cast<float>(c.a1) * outL + stL.z2);
            stL.z2 = sanitize(static_cast<float>(c.b2) * wL - static_cast<float>(c.a2) * outL);
            wL = outL;

            const float outR = static_cast<float>(c.b0) * wR + stR.z1;
            stR.z1 = sanitize(static_cast<float>(c.b1) * wR - static_cast<float>(c.a1) * outR + stR.z2);
            stR.z2 = sanitize(static_cast<float>(c.b2) * wR - static_cast<float>(c.a2) * outR);
            wR = outR;
        }

        left[i] = dryL + mix * (wL - dryL);
        right[i] = dryR + mix * (wR - dryR);
        peak = std::max(peak, std::max(std::abs(left[i]), std::abs(right[i])));
    }
    activity = peak;
}

void EffectsChain::runCrunch(float* left, float* right, int numSamples, const FxChainParams& p, float& activity) noexcept
{
    if (p.crunchBypass || p.crunchMix <= 1.0e-4f)
    {
        activity = 0.0f;
        return;
    }

    const float mix = std::clamp(p.crunchMix, 0.0f, 1.0f);
    const float gain = 1.0f + std::clamp(p.crunchGrit, 0.0f, 1.0f) * 9.0f;
    const float biasOff = std::clamp(p.crunchBias, 0.0f, 1.0f) * 0.45f;
    const float dcOffsetCancel = fastTanh(biasOff * gain);
    const double toneFc = 900.0 + std::clamp(static_cast<double>(p.crunchTone), 0.0, 1.0) * 14000.0;
    const float toneA = 1.0f - std::exp(-static_cast<float>(kTwoPiD * toneFc / sampleRate_));
    const float dcA = 1.0f - static_cast<float>(kTwoPiD * 14.0 / sampleRate_);

    float peak = 0.0f;
    for (int i = 0; i < numSamples; ++i)
    {
        float* chPtrs[2] = {left + i, right + i};
        for (int ch = 0; ch < 2; ++ch)
        {
            const float dry = *chPtrs[ch];
            const float biased = (dry * gain + biasOff);
            const float shaped = (biased > 0.0f)
                                     ? fastTanh(biased * 1.15f)
                                     : (biased / (1.0f + std::abs(biased) * 0.85f));
            const float unbias = shaped - dcOffsetCancel;

            // DC Blocker
            const float dcY = unbias - crunchDcX_[static_cast<size_t>(ch)] + dcA * crunchDcY_[static_cast<size_t>(ch)];
            crunchDcX_[static_cast<size_t>(ch)] = unbias;
            crunchDcY_[static_cast<size_t>(ch)] = sanitize(dcY);

            // Warm post-tone LPF
            crunchToneState_[static_cast<size_t>(ch)] = sanitize(
                crunchToneState_[static_cast<size_t>(ch)] + toneA * (dcY - crunchToneState_[static_cast<size_t>(ch)]));

            const float out = dry + mix * (crunchToneState_[static_cast<size_t>(ch)] * 0.72f - dry);
            *chPtrs[ch] = out;
            peak = std::max(peak, std::abs(out));
        }
    }
    activity = peak;
}

void EffectsChain::runDelay(float* left,
                            float* right,
                            int numSamples,
                            const FxChainParams& p,
                            double hostBpm,
                            const FxModOffsets& mod,
                            float& activity) noexcept
{
    if (p.delayBypass)
    {
        activity = 0.0f;
        return;
    }

    const float mix = std::clamp(p.delayMix + mod.delayMix, 0.0f, 1.0f);
    const double rawTimeMs = p.delaySyncOn
                                 ? (60000.0 / std::clamp(hostBpm, 20.0, 400.0)) * ModulationEngine::syncDivToBeats(p.delaySyncDiv)
                                 : static_cast<double>(p.delayTimeMs);
    const float targetDelaySamples = std::clamp(static_cast<float>(rawTimeMs * 0.001 * sampleRate_),
                                                4.0f,
                                                static_cast<float>(delayBufLen_ - 16));
    const float fb = std::clamp(p.delayFeedback, 0.0f, 0.96f);
    const float dampAlpha = 1.0f - std::exp(-static_cast<float>(kTwoPiD * std::clamp(static_cast<double>(p.delayDarkHz), 300.0, sampleRate_ * 0.44) / sampleRate_));
    const float timeSmoothAlpha = 1.0f - std::exp(-1.0f / static_cast<float>(0.035 * sampleRate_));
    const double modPhaseInc = 1.15 / sampleRate_;
    const float modDepthSamp = std::clamp(p.delayMod, 0.0f, 1.0f) * static_cast<float>(0.0022 * sampleRate_);
    const float width = std::clamp(p.delayWidth, 0.0f, 1.0f);
    const float pingCross = width * 0.65f;
    const float pingSelf = 1.0f - pingCross;

    float peak = 0.0f;
    const int mask = delayBufLen_ - 1;
    for (int i = 0; i < numSamples; ++i)
    {
        smoothedDelaySamples_ += timeSmoothAlpha * (targetDelaySamples - smoothedDelaySamples_);
        delayModPhase_ += modPhaseInc;
        if (delayModPhase_ >= 1.0)
            delayModPhase_ -= 1.0;

        const float modL = std::sin(static_cast<float>(kTwoPiD * delayModPhase_)) * modDepthSamp;
        const float modR = std::sin(static_cast<float>(kTwoPiD * delayModPhase_ + 1.1)) * modDepthSamp;

        const float tapL = readFracCircular(delayBufL_.data(), delayBufLen_, delayWriteIdx_, smoothedDelaySamples_ + modL, true);
        const float tapR = readFracCircular(delayBufR_.data(), delayBufLen_, delayWriteIdx_, smoothedDelaySamples_ * (1.0f - 0.08f * width) + modR, true);

        // Dark BBD feedback LPF + soft tape saturation
        delayDarkState_[0] = sanitize(delayDarkState_[0] + dampAlpha * (tapL - delayDarkState_[0]));
        delayDarkState_[1] = sanitize(delayDarkState_[1] + dampAlpha * (tapR - delayDarkState_[1]));

        const float fbL = fastTanh((pingSelf * delayDarkState_[0] + pingCross * delayDarkState_[1]) * fb);
        const float fbR = fastTanh((pingSelf * delayDarkState_[1] + pingCross * delayDarkState_[0]) * fb);

        const float inL = left[i];
        const float inR = right[i];

        delayBufL_[static_cast<size_t>(delayWriteIdx_)] = sanitize(inL + fbL);
        delayBufR_[static_cast<size_t>(delayWriteIdx_)] = sanitize(inR + fbR);
        delayWriteIdx_ = (delayWriteIdx_ + 1) & mask;

        // Stereo width blend on wet
        const float wetMid = 0.5f * (delayDarkState_[0] + delayDarkState_[1]);
        const float wetSide = 0.5f * (delayDarkState_[0] - delayDarkState_[1]) * (0.25f + 0.75f * width);
        const float outL = inL + mix * ((wetMid + wetSide) - inL);
        const float outR = inR + mix * ((wetMid - wetSide) - inR);

        left[i] = outL;
        right[i] = outR;
        peak = std::max(peak, std::max(std::abs(delayDarkState_[0]), std::abs(delayDarkState_[1])) * mix);
    }
    activity = peak;
}

void EffectsChain::runReverb(float* left,
                             float* right,
                             int numSamples,
                             const FxChainParams& p,
                             const FxModOffsets& mod,
                             float& activity) noexcept
{
    if (p.reverbBypass)
    {
        activity = 0.0f;
        return;
    }

    const float mix = std::clamp(p.reverbMix + mod.reverbMix, 0.0f, 1.0f);
    const float dryGain = 1.0f - mix * 0.45f; // lush ambient blend preserving headroom
    const float spaceScale = (p.reverbSpace == ReverbSpace::Room) ? 0.58f
                             : (p.reverbSpace == ReverbSpace::Plate ? 0.74f : 1.0f);
    const int predelaySamples = std::clamp(static_cast<int>(p.reverbPredelayMs * 0.001 * sampleRate_), 1, revPredelayLen_ - 2);
    const float dampAlpha = 1.0f - std::exp(-static_cast<float>(kTwoPiD * std::clamp(static_cast<double>(p.reverbDampHz), 400.0, sampleRate_ * 0.44) / sampleRate_));
    const float decaySec = std::clamp(p.reverbDecaySec, 0.2f, 20.0f);
    const float width = std::clamp(p.reverbWidth, 0.0f, 1.0f);
    const float dcA = 1.0f - static_cast<float>(kTwoPiD * 18.0 / sampleRate_);

    static constexpr std::array<int, kFdnOrder> kBaseLengths{1489, 1787, 2111, 2473, 2857, 3251, 3691, 4219};
    std::array<float, kFdnOrder> lineDelays{};
    std::array<float, kFdnOrder> fbGains{};
    const double srScale = sampleRate_ / 48000.0;
    for (int c = 0; c < kFdnOrder; ++c)
    {
        const float d = std::clamp(static_cast<float>(kBaseLengths[static_cast<size_t>(c)] * srScale * spaceScale),
                                   64.0f,
                                   static_cast<float>(fdnLineLens_[static_cast<size_t>(c)] - 8));
        lineDelays[static_cast<size_t>(c)] = d;
        const double delaySec = static_cast<double>(d) / sampleRate_;
        // RT60 = decaySec => g = 10^(-3 * delaySec / decaySec)
        fbGains[static_cast<size_t>(c)] = static_cast<float>(std::clamp(std::pow(10.0, -3.0 * delaySec / decaySec), 0.1, 0.992));
    }

    float peak = 0.0f;
    const double modInc = 0.43 / sampleRate_;
    for (int i = 0; i < numSamples; ++i)
    {
        const float inL = left[i];
        const float inR = right[i];

        revPredelayL_[static_cast<size_t>(revPredelayWriteIdx_)] = sanitize(inL);
        revPredelayR_[static_cast<size_t>(revPredelayWriteIdx_)] = sanitize(inR);
        int pdRead = revPredelayWriteIdx_ - predelaySamples;
        if (pdRead < 0)
            pdRead += revPredelayLen_;
        revPredelayWriteIdx_ = (revPredelayWriteIdx_ + 1) % revPredelayLen_;

        const float pdL = revPredelayL_[static_cast<size_t>(pdRead)];
        const float pdR = revPredelayR_[static_cast<size_t>(pdRead)];

        fdnModPhase_ += modInc;
        if (fdnModPhase_ >= 1.0)
            fdnModPhase_ -= 1.0;

        std::array<float, kFdnOrder> taps{};
        float sumTaps = 0.0f;
        for (int c = 0; c < kFdnOrder; ++c)
        {
            const float lfo = std::sin(static_cast<float>(kTwoPiD * fdnModPhase_ + c * 0.785)) * static_cast<float>(0.0006 * sampleRate_);
            const float d = lineDelays[static_cast<size_t>(c)] + lfo;
            const float rawTap = readFracCircular(fdnLines_[static_cast<size_t>(c)].data(),
                                                  fdnLineLens_[static_cast<size_t>(c)],
                                                  fdnWriteIdx_[static_cast<size_t>(c)],
                                                  d,
                                                  false);
            fdnDampState_[static_cast<size_t>(c)] = sanitize(fdnDampState_[static_cast<size_t>(c)] + dampAlpha * (rawTap - fdnDampState_[static_cast<size_t>(c)]));
            const float damped = fdnDampState_[static_cast<size_t>(c)] * fbGains[static_cast<size_t>(c)];
            taps[static_cast<size_t>(c)] = damped;
            sumTaps += damped;
        }

        // O(N) Householder unitary reflection matrix: H*v = v - (2/N) * sum(v)
        const float scaleSum = (2.0f / static_cast<float>(kFdnOrder)) * sumTaps;
        for (int c = 0; c < kFdnOrder; ++c)
        {
            const float inj = (c & 1) == 0 ? (0.35f * pdL + 0.15f * pdR) : (0.35f * pdR + 0.15f * pdL);
            const float nextVal = sanitize(inj + (taps[static_cast<size_t>(c)] - scaleSum));
            fdnLines_[static_cast<size_t>(c)][static_cast<size_t>(fdnWriteIdx_[static_cast<size_t>(c)])] = nextVal;
            fdnWriteIdx_[static_cast<size_t>(c)] = (fdnWriteIdx_[static_cast<size_t>(c)] + 1) % fdnLineLens_[static_cast<size_t>(c)];
        }

        const float rawWetL = 0.35f * (taps[0] - taps[1] + taps[2] - taps[3] + taps[4] + taps[6]);
        const float rawWetR = 0.35f * (taps[1] - taps[0] + taps[3] - taps[2] + taps[5] + taps[7]);

        const float dcL = rawWetL - revDcX_[0] + dcA * revDcY_[0];
        revDcX_[0] = rawWetL;
        revDcY_[0] = sanitize(dcL);
        const float dcR = rawWetR - revDcX_[1] + dcA * revDcY_[1];
        revDcX_[1] = rawWetR;
        revDcY_[1] = sanitize(dcR);

        const float wMid = 0.5f * (dcL + dcR);
        const float wSide = 0.5f * (dcL - dcR) * width;
        const float wL = wMid + wSide;
        const float wR = wMid - wSide;

        left[i] = inL * dryGain + wL * mix;
        right[i] = inR * dryGain + wR * mix;
        peak = std::max(peak, std::max(std::abs(wL), std::abs(wR)) * mix);
    }
    activity = peak;
}

void EffectsChain::runDistortion(float* left,
                                  float* right,
                                  int numSamples,
                                  const FxChainParams& p,
                                  const FxModOffsets& mod,
                                  float& activity) noexcept
{
    if (p.distBypass || p.distMix <= 1.0e-4f)
    {
        activity = 0.0f;
        return;
    }

    const float mix = std::clamp(p.distMix, 0.0f, 1.0f);
    const float effDrive = std::clamp(p.distDrive + mod.distDrive, 0.0f, 1.0f);
    const float driveGain = 1.0f + effDrive * 14.0f;
    const float preTilt = std::clamp(p.distPreTilt, -1.0f, 1.0f);
    const double postFc = 700.0 + std::clamp(static_cast<double>(p.distPostTone), 0.0, 1.0) * 15000.0;
    const float postA = 1.0f - std::exp(-static_cast<float>(kTwoPiD * postFc / sampleRate_));
    const float tiltA = 1.0f - std::exp(-static_cast<float>(kTwoPiD * 800.0 / sampleRate_));
    const float dcA = 1.0f - static_cast<float>(kTwoPiD * 14.0 / sampleRate_);

    auto shapeSample = [&](float x) noexcept -> float
    {
        const float s = x * driveGain;
        switch (p.distMode)
        {
            case DistortionMode::Overdrive:
                return fastTanh(s);
            case DistortionMode::TubeTriode:
            {
                const float asym = s + 0.25f * effDrive;
                return (asym >= 0.0f) ? fastTanh(asym * 1.1f) : (fastTanh(asym * 0.7f) * 0.9f);
            }
            case DistortionMode::Fuzz:
            {
                const float clamped = std::clamp(s * 1.4f, -3.0f, 3.0f);
                return clamped / std::sqrt(1.0f + clamped * clamped * 0.95f) * 0.95f;
            }
            case DistortionMode::Wavefolder:
                return 0.85f * std::sin(std::clamp(s * 0.75f, -12.0f, 12.0f));
        }
        return fastTanh(s);
    };

    float peak = 0.0f;
    for (int i = 0; i < numSamples; ++i)
    {
        float* chPtrs[2] = {left + i, right + i};
        for (int ch = 0; ch < 2; ++ch)
        {
            const float dry = *chPtrs[ch];
            distTiltState_[static_cast<size_t>(ch)] = sanitize(
                distTiltState_[static_cast<size_t>(ch)] + tiltA * (dry - distTiltState_[static_cast<size_t>(ch)]));
            const float lowPart = distTiltState_[static_cast<size_t>(ch)];
            const float highPart = dry - lowPart;
            const float tilted = dry + preTilt * (highPart - lowPart) * 0.65f;

            // 2x oversampling to keep Fuzz/Wavefolder harmonics aliasing-clean
            const float midIn = 0.5f * (distPrevIn_[static_cast<size_t>(ch)] + tilted);
            distPrevIn_[static_cast<size_t>(ch)] = tilted;
            const float y0 = shapeSample(midIn);
            const float y1 = shapeSample(tilted);
            const float dec = 0.5f * (y0 + y1);

            const float dcY = dec - distDcX_[static_cast<size_t>(ch)] + dcA * distDcY_[static_cast<size_t>(ch)];
            distDcX_[static_cast<size_t>(ch)] = dec;
            distDcY_[static_cast<size_t>(ch)] = sanitize(dcY);

            distPostState_[static_cast<size_t>(ch)] = sanitize(
                distPostState_[static_cast<size_t>(ch)] + postA * (dcY - distPostState_[static_cast<size_t>(ch)]));

            const float out = dry + mix * (distPostState_[static_cast<size_t>(ch)] * 0.75f - dry);
            *chPtrs[ch] = out;
            peak = std::max(peak, std::abs(out));
        }
    }
    activity = peak;
}

void EffectsChain::runVhs(float* left,
                          float* right,
                          int numSamples,
                          const FxChainParams& p,
                          const FxModOffsets& mod,
                          float& activity) noexcept
{
    if (p.vhsBypass || p.vhsMix <= 1.0e-4f)
    {
        activity = 0.0f;
        return;
    }

    const float mix = std::clamp(p.vhsMix, 0.0f, 1.0f);
    const float wowAmt = std::clamp(p.vhsWow + mod.vhsWow, 0.0f, 1.0f);
    const float flutterAmt = std::clamp(p.vhsFlutter, 0.0f, 1.0f);
    const float satDrive = 1.0f + std::clamp(p.vhsSat, 0.0f, 1.0f) * 3.5f;
    const float noiseAmp = std::clamp(p.vhsNoise, 0.0f, 1.0f) * 0.008f;
    const float dropoutProb = std::clamp(p.vhsDropout, 0.0f, 1.0f);

    const double softFc = 18000.0 * std::pow(0.14, std::clamp(static_cast<double>(p.vhsSoftness), 0.0, 1.0));
    const float softA = 1.0f - std::exp(-static_cast<float>(kTwoPiD * softFc / sampleRate_));
    const double wowInc = 1.15 / sampleRate_;
    const double flutInc = 6.7 / sampleRate_;
    const float baseDelay = static_cast<float>(0.012 * sampleRate_);
    const float wowDepthSamp = wowAmt * static_cast<float>(0.0045 * sampleRate_);
    const float flutDepthSamp = flutterAmt * static_cast<float>(0.0012 * sampleRate_);
    const float dcA = 1.0f - static_cast<float>(kTwoPiD * 18.0 / sampleRate_);
    const float dropSmooth = 1.0f - std::exp(-1.0f / static_cast<float>(0.025 * sampleRate_));

    float peak = 0.0f;
    const int mask = vhsDelayLen_ - 1;
    for (int i = 0; i < numSamples; ++i)
    {
        vhsWowPhase_ += wowInc;
        if (vhsWowPhase_ >= 1.0) vhsWowPhase_ -= 1.0;
        vhsFlutterPhase_ += flutInc;
        if (vhsFlutterPhase_ >= 1.0) vhsFlutterPhase_ -= 1.0;

        // Smooth magnetic dropout envelope
        float dropTarget = 1.0f;
        if (dropoutProb > 0.01f)
        {
            vhsDropoutTimer_ += 1.0f / static_cast<float>(sampleRate_);
            if (vhsDropoutTimer_ > 0.08f)
            {
                vhsDropoutTimer_ = 0.0f;
                const float r = std::abs(nextRandBi(vhsRng_));
                if (r < dropoutProb * 0.25f)
                    vhsDropoutEnv_ *= (1.0f - dropoutProb * 0.65f);
            }
            vhsDropoutEnv_ += dropSmooth * (dropTarget - vhsDropoutEnv_);
        }
        else
        {
            vhsDropoutEnv_ = 1.0f;
        }

        const float dL = baseDelay +
                         wowDepthSamp * std::sin(static_cast<float>(kTwoPiD * vhsWowPhase_)) +
                         flutDepthSamp * std::sin(static_cast<float>(kTwoPiD * vhsFlutterPhase_));
        const float dR = baseDelay +
                         wowDepthSamp * std::sin(static_cast<float>(kTwoPiD * vhsWowPhase_ + 0.55)) +
                         flutDepthSamp * std::sin(static_cast<float>(kTwoPiD * vhsFlutterPhase_ + 1.35));

        const float inL = left[i];
        const float inR = right[i];
        vhsDelayBufs_[0][static_cast<size_t>(vhsWriteIdx_)] = sanitize(inL);
        vhsDelayBufs_[1][static_cast<size_t>(vhsWriteIdx_)] = sanitize(inR);

        const float tapL = readFracCircular(vhsDelayBufs_[0].data(), vhsDelayLen_, vhsWriteIdx_, dL, true);
        const float tapR = readFracCircular(vhsDelayBufs_[1].data(), vhsDelayLen_, vhsWriteIdx_, dR, true);
        vhsWriteIdx_ = (vhsWriteIdx_ + 1) & mask;

        // Warm pink tape noise (filtered)
        const float whiteN = nextRandBi(vhsRng_);
        vhsNoisePink_ = sanitize(0.96f * vhsNoisePink_ + 0.04f * whiteN);
        const float hiss = (vhsNoisePink_ + 0.25f * whiteN) * noiseAmp;

        const float satL = (p.vhsSat > 0.01f) ? (fastTanh((tapL * satDrive) + 0.05f * satDrive) / std::sqrt(satDrive)) : tapL;
        const float satR = (p.vhsSat > 0.01f) ? (fastTanh((tapR * satDrive) - 0.03f * satDrive) / std::sqrt(satDrive)) : tapR;

        const float dcL = satL - vhsDcX_[0] + dcA * vhsDcY_[0];
        vhsDcX_[0] = satL;
        vhsDcY_[0] = sanitize(dcL);
        const float dcR = satR - vhsDcX_[1] + dcA * vhsDcY_[1];
        vhsDcX_[1] = satR;
        vhsDcY_[1] = sanitize(dcR);

        vhsSoftState_[0] = sanitize(vhsSoftState_[0] + softA * ((dcL * vhsDropoutEnv_ + hiss) - vhsSoftState_[0]));
        vhsSoftState_[1] = sanitize(vhsSoftState_[1] + softA * ((dcR * vhsDropoutEnv_ - hiss) - vhsSoftState_[1]));

        left[i] = inL + mix * (vhsSoftState_[0] - inL);
        right[i] = inR + mix * (vhsSoftState_[1] - inR);
        peak = std::max(peak, std::max(std::abs(vhsSoftState_[0]), std::abs(vhsSoftState_[1])) * mix);
    }
    activity = peak;
}

void EffectsChain::runChorus(float* left,
                             float* right,
                             int numSamples,
                             const FxChainParams& p,
                             const FxModOffsets& mod,
                             float& activity) noexcept
{
    if (p.chorusBypass || p.chorusMix <= 1.0e-4f)
    {
        activity = 0.0f;
        return;
    }

    const float mix = std::clamp(p.chorusMix, 0.0f, 1.0f);
    const int voices = std::clamp(p.chorusVoices, 2, 6);
    const float depth = std::clamp(p.chorusDepth + mod.chorusDepth, 0.0f, 1.0f);
    const float fb = std::clamp(p.chorusFeedback, -0.7f, 0.7f);
    const float width = std::clamp(p.chorusWidth, 0.0f, 1.0f);
    const double phaseInc = std::clamp(static_cast<double>(p.chorusRateHz), 0.02, 10.0) / sampleRate_;
    const float centerSamples = static_cast<float>(0.013 * sampleRate_);
    const float depthSamples = depth * static_cast<float>(0.008 * sampleRate_);
    const int mask = chorusBufLen_ - 1;
    const float voiceScale = 1.0f / std::sqrt(static_cast<float>(voices));

    float peak = 0.0f;
    for (int i = 0; i < numSamples; ++i)
    {
        chorusPhase_ += phaseInc;
        if (chorusPhase_ >= 1.0)
            chorusPhase_ -= 1.0;

        const float inL = left[i];
        const float inR = right[i];

        chorusBufs_[0][static_cast<size_t>(chorusWriteIdx_)] = sanitize(inL + chorusFbState_[0] * fb);
        chorusBufs_[1][static_cast<size_t>(chorusWriteIdx_)] = sanitize(inR + chorusFbState_[1] * fb);

        float sumL = 0.0f;
        float sumR = 0.0f;
        for (int v = 0; v < voices; ++v)
        {
            const float ph = static_cast<float>(chorusPhase_ + static_cast<double>(v) / static_cast<double>(voices));
            const float modV = std::sin(static_cast<float>(kTwoPiD) * ph);
            const float d = centerSamples + modV * depthSamples + static_cast<float>(v) * 4.0f;
            const int srcChan = v & 1;
            const float tap = readFracCircular(chorusBufs_[static_cast<size_t>(srcChan)].data(), chorusBufLen_, chorusWriteIdx_, d, true);
            const float panR = (voices == 1) ? 0.5f : static_cast<float>(v) / static_cast<float>(voices - 1);
            const float widePan = 0.5f + (panR - 0.5f) * width;
            sumL += tap * (1.0f - widePan);
            sumR += tap * widePan;
        }
        chorusWriteIdx_ = (chorusWriteIdx_ + 1) & mask;

        const float wetL = sumL * voiceScale * 1.4f;
        const float wetR = sumR * voiceScale * 1.4f;
        chorusFbState_[0] = sanitize(wetL);
        chorusFbState_[1] = sanitize(wetR);

        left[i] = inL + mix * (wetL - inL);
        right[i] = inR + mix * (wetR - inR);
        peak = std::max(peak, std::max(std::abs(wetL), std::abs(wetR)) * mix);
    }
    activity = peak;
}

void EffectsChain::runBitCrusher(float* left,
                                 float* right,
                                 int numSamples,
                                 const FxChainParams& p,
                                 const FxModOffsets& mod,
                                 float& activity) noexcept
{
    if (p.bitcrushBypass || p.bitcrushMix <= 1.0e-4f)
    {
        activity = 0.0f;
        return;
    }

    const float mix = std::clamp(p.bitcrushMix, 0.0f, 1.0f);
    const float effBits = std::clamp(p.bitcrushBits + mod.bitcrushBits, 2.0f, 24.0f);
    const double effSrHz = std::clamp(static_cast<double>(p.bitcrushSampleRateHz) * std::pow(2.0, static_cast<double>(mod.bitcrushSampleRateOct)),
                                      350.0,
                                      sampleRate_);
    const double srStep = std::clamp(effSrHz / sampleRate_, 0.005, 1.0);
    const float ditherAmt = std::clamp(p.bitcrushDither, 0.0f, 1.0f);
    const float quantLevels = std::pow(2.0f, effBits) * 0.5f;
    const float invLevels = 1.0f / quantLevels;

    const auto preC = calcLowpass2(sampleRate_, p.bitcrushPreWarmHz, 0.7071);
    const auto postC = calcLowpass2(sampleRate_, p.bitcrushPostWarmHz, 0.7071);

    float peak = 0.0f;
    for (int i = 0; i < numSamples; ++i)
    {
        const float dryL = left[i];
        const float dryR = right[i];

        // 1. Musical Warm Pre-Filter before sample/bit reduction
        const float preL = static_cast<float>(preC.b0) * dryL + bitPreFilter_[0].z1;
        bitPreFilter_[0].z1 = sanitize(static_cast<float>(preC.b1) * dryL - static_cast<float>(preC.a1) * preL + bitPreFilter_[0].z2);
        bitPreFilter_[0].z2 = sanitize(static_cast<float>(preC.b2) * dryL - static_cast<float>(preC.a2) * preL);

        const float preR = static_cast<float>(preC.b0) * dryR + bitPreFilter_[1].z1;
        bitPreFilter_[1].z1 = sanitize(static_cast<float>(preC.b1) * dryR - static_cast<float>(preC.a1) * preR + bitPreFilter_[1].z2);
        bitPreFilter_[1].z2 = sanitize(static_cast<float>(preC.b2) * dryR - static_cast<float>(preC.a2) * preR);

        // 2. Modulated Sample-Rate Hold + TPDF Dithered Bit Quantization
        bitSrPhase_ += srStep;
        if (bitSrPhase_ >= 1.0)
        {
            bitSrPhase_ -= std::floor(bitSrPhase_);
            bitPrevHoldSample_ = bitHoldSample_;

            // Triangular PDF dither reduces harsh quantization distortion into warm analog grain
            const float tpdf = 0.5f * (nextRandBi(bitDitherRng_) - nextRandBi(bitDitherRng_)) * ditherAmt * invLevels;
            bitHoldSample_[0] = std::round(std::clamp(preL + tpdf, -2.0f, 2.0f) * quantLevels) * invLevels;
            bitHoldSample_[1] = std::round(std::clamp(preR + tpdf, -2.0f, 2.0f) * quantLevels) * invLevels;
        }

        // Dither parameter gently softens hard staircase transitions between held samples
        const float interpT = ditherAmt * 0.45f;
        const float heldL = bitHoldSample_[0] + interpT * (bitPrevHoldSample_[0] - bitHoldSample_[0]);
        const float heldR = bitHoldSample_[1] + interpT * (bitPrevHoldSample_[1] - bitHoldSample_[1]);

        // 3. Signature Darkening Post-Filter
        const float postL = static_cast<float>(postC.b0) * heldL + bitPostFilter_[0].z1;
        bitPostFilter_[0].z1 = sanitize(static_cast<float>(postC.b1) * heldL - static_cast<float>(postC.a1) * postL + bitPostFilter_[0].z2);
        bitPostFilter_[0].z2 = sanitize(static_cast<float>(postC.b2) * heldL - static_cast<float>(postC.a2) * postL);

        const float postR = static_cast<float>(postC.b0) * heldR + bitPostFilter_[1].z1;
        bitPostFilter_[1].z1 = sanitize(static_cast<float>(postC.b1) * heldR - static_cast<float>(postC.a1) * postR + bitPostFilter_[1].z2);
        bitPostFilter_[1].z2 = sanitize(static_cast<float>(postC.b2) * heldR - static_cast<float>(postC.a2) * postR);

        left[i] = dryL + mix * (postL - dryL);
        right[i] = dryR + mix * (postR - dryR);
        peak = std::max(peak, std::max(std::abs(postL), std::abs(postR)) * mix);
    }
    activity = peak;
}

void EffectsChain::runMasterLimiter(float* left, float* right, int numSamples) noexcept
{
    constexpr float kThresh = 0.94f; // ~ -0.5 dBFS analog headroom limit
    const float atk = 1.0f - std::exp(-1.0f / static_cast<float>(0.0005 * sampleRate_));
    const float rel = 1.0f - std::exp(-1.0f / static_cast<float>(0.060 * sampleRate_));

    for (int i = 0; i < numSamples; ++i)
    {
        const float lvl = std::max(std::abs(left[i]), std::abs(right[i]));
        const float coeff = (lvl > limiterEnv_) ? atk : rel;
        limiterEnv_ = sanitize(limiterEnv_ + coeff * (lvl - limiterEnv_));

        const float gain = (limiterEnv_ > kThresh) ? (kThresh / limiterEnv_) : 1.0f;
        left[i] = sanitize(std::clamp(left[i] * gain, -1.25f, 1.25f));
        right[i] = sanitize(std::clamp(right[i] * gain, -1.25f, 1.25f));
    }
}

void EffectsChain::process(juce::AudioBuffer<float>& stereoBuffer,
                           const FxChainParams& params,
                           double hostBpm,
                           const FxModOffsets& modOffsets,
                           std::array<float, kNumFxModules>* outModuleActivity) noexcept
{
    const int numChannels = stereoBuffer.getNumChannels();
    const int numSamples = stereoBuffer.getNumSamples();
    if (numChannels <= 0 || numSamples <= 0)
        return;

    float* left = stereoBuffer.getWritePointer(0);
    float* right = (numChannels >= 2) ? stereoBuffer.getWritePointer(1) : dryScratchR_.data();
    if (numChannels == 1)
        std::copy(left, left + std::min(numSamples, static_cast<int>(dryScratchR_.size())), right);

    const bool anyEnabled = !params.eqBypass || !params.crunchBypass || !params.delayBypass ||
                            !params.reverbBypass || !params.distBypass || !params.vhsBypass ||
                            !params.chorusBypass || !params.bitcrushBypass;
    std::array<float, kNumFxModules> act{};

    if (anyEnabled)
    {
        const auto order = getOrder();
        for (int slot = 0; slot < kNumFxModules; ++slot)
        {
            const auto fx = order[static_cast<size_t>(slot)];
            const auto fxIdx = static_cast<size_t>(fx);
            switch (fx)
            {
                case FxType::EQ: runEq(left, right, numSamples, params, act[fxIdx]); break;
                case FxType::Crunch: runCrunch(left, right, numSamples, params, act[fxIdx]); break;
                case FxType::Delay: runDelay(left, right, numSamples, params, hostBpm, modOffsets, act[fxIdx]); break;
                case FxType::Reverb: runReverb(left, right, numSamples, params, modOffsets, act[fxIdx]); break;
                case FxType::Distortion: runDistortion(left, right, numSamples, params, modOffsets, act[fxIdx]); break;
                case FxType::VHS: runVhs(left, right, numSamples, params, modOffsets, act[fxIdx]); break;
                case FxType::Chorus: runChorus(left, right, numSamples, params, modOffsets, act[fxIdx]); break;
                case FxType::BitCrusher: runBitCrusher(left, right, numSamples, params, modOffsets, act[fxIdx]); break;
            }
        }
    }

    runMasterLimiter(left, right, numSamples);

    if (outModuleActivity != nullptr)
        *outModuleActivity = act;
}

void EffectsChain::process(juce::AudioBuffer<float>& stereoBuffer,
                           const FxModOffsets& modOffsets) noexcept
{
    FxChainParams bypassedDefaults;
    process(stereoBuffer, bypassedDefaults, 120.0, modOffsets, nullptr);
}

} // namespace circular::dsp
