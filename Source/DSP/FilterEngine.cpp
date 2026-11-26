#include "FilterEngine.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace circular::dsp
{

namespace
{

constexpr double kPiD = 3.14159265358979323846;

inline float fastTanh(float x) noexcept
{
    const float clamped = std::clamp(x, -4.5f, 4.5f);
    const float x2 = clamped * clamped;
    return clamped * (27.0f + x2) / (27.0f + 9.0f * x2);
}

using Float4 = juce::dsp::SIMDRegister<float>;

inline Float4 fastTanhSimd(Float4 x) noexcept
{
    const Float4 hi(4.5f);
    const Float4 lo(-4.5f);
    x = Float4::min(hi, Float4::max(lo, x));
    const Float4 x2 = x * x;
    const Float4 num = x * (Float4(27.0f) + x2);
    const Float4 den = Float4(27.0f) + Float4(9.0f) * x2;
    alignas(16) float nArr[4]{};
    alignas(16) float dArr[4]{};
    num.copyToRawArray(nArr);
    den.copyToRawArray(dArr);
    for (int k = 0; k < 4; ++k)
        nArr[k] /= dArr[k];
    return Float4::fromRawArray(nArr);
}

inline float clampSafe(float x) noexcept
{
    return std::isfinite(x) ? std::clamp(x, -8.0f, 8.0f) : 0.0f;
}

constexpr std::array<std::array<float, 3>, 5> kVowelFreqs{{
    {730.0f, 1090.0f, 2440.0f}, // A
    {530.0f, 1840.0f, 2480.0f}, // E
    {270.0f, 2290.0f, 3010.0f}, // I
    {570.0f, 840.0f, 2410.0f},  // O
    {300.0f, 870.0f, 2240.0f}   // U
}};

} // namespace

void VoiceFilterSlotState::reset() noexcept
{
    ic1eq = ic2eq = ic3eq = ic4eq = 0.0f;
    ladderS.fill(0.0f);
    osPrevInput = 0.0f;
    osDownState = 0.0f;
    fmtIc1.fill(0.0f);
    fmtIc2.fill(0.0f);
    combWriteIdx = 0;
    combDampState = 0.0f;
}

FilterEngine::FilterEngine()
{
    // Allocate a single slot for unit tests that skip prepare(), grown to full 64x6 in prepare()
    combPool_.resize(VoiceFilterSlotState::kMaxCombSamples, 0.0f);
}

void FilterEngine::prepare(double sampleRate, int maxBlockSize)
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    maxBlockSize_ = std::max(1, maxBlockSize);

    const size_t required = static_cast<size_t>(kMaxVoices) * kTotalFilterSlotsPerVoice * VoiceFilterSlotState::kMaxCombSamples;
    if (combPool_.size() < required)
        combPool_.assign(required, 0.0f);
    else
        std::fill(combPool_.begin(), combPool_.end(), 0.0f);
}

void FilterEngine::reset() noexcept
{
    std::fill(combPool_.begin(), combPool_.end(), 0.0f);
}

void FilterEngine::processFourVoicesSIMD(std::array<VoiceFilterSlotState*, 4> states,
                                         const FilterSlotParams& params,
                                         const std::array<float, 4>& cutoffsHz,
                                         std::array<float*, 4> buffers,
                                         int numSamples,
                                         const std::array<int, 4>& combPoolSlotIndices) noexcept
{
    if (params.bypass || numSamples <= 0)
        return;

    const bool useOversample = (params.topology == FilterTopology::Lowpass24Ladder) &&
                               (params.drive > 0.05f || params.resonance > 0.72f);

    if (params.topology == FilterTopology::Comb ||
        params.topology == FilterTopology::FormantVowel ||
        useOversample)
    {
        for (int k = 0; k < 4; ++k)
        {
            if (states[static_cast<size_t>(k)] != nullptr && buffers[static_cast<size_t>(k)] != nullptr)
                processSingleVoiceSlot(*states[static_cast<size_t>(k)],
                                       params,
                                       cutoffsHz[static_cast<size_t>(k)],
                                       buffers[static_cast<size_t>(k)],
                                       numSamples,
                                       combPoolSlotIndices[static_cast<size_t>(k)]);
        }
        return;
    }

    const float mix = std::clamp(params.mix, 0.0f, 1.0f);
    const float dryMix = 1.0f - mix;
    const float res = std::clamp(params.resonance, 0.0f, 0.99f);
    const float driveGain = 1.0f + params.drive * 3.5f;

    if (params.topology == FilterTopology::Lowpass24Ladder)
    {
        alignas(16) float gArr[4]{};
        alignas(16) float s0[4]{};
        alignas(16) float s1[4]{};
        alignas(16) float s2[4]{};
        alignas(16) float s3[4]{};

        const double maxFreq = sampleRate_ * 0.44;
        for (int l = 0; l < 4; ++l)
        {
            const double fc = std::clamp(static_cast<double>(cutoffsHz[static_cast<size_t>(l)]), 20.0, maxFreq);
            const double wd = std::tan(kPiD * fc / sampleRate_);
            gArr[l] = static_cast<float>(wd / (1.0 + wd));
            if (const auto* st = states[static_cast<size_t>(l)])
            {
                s0[l] = st->ladderS[0];
                s1[l] = st->ladderS[1];
                s2[l] = st->ladderS[2];
                s3[l] = st->ladderS[3];
            }
        }

        const Float4 gV = Float4::fromRawArray(gArr);
        const float kFb = res * 3.92f;
        const float comp = 1.0f + 0.35f * res;
        Float4 z0 = Float4::fromRawArray(s0);
        Float4 z1 = Float4::fromRawArray(s1);
        Float4 z2 = Float4::fromRawArray(s2);
        Float4 z3 = Float4::fromRawArray(s3);

        alignas(16) float invDenArr[4]{};
        for (int l = 0; l < 4; ++l)
        {
            const float gl = gArr[l];
            const float g4 = gl * gl * gl * gl;
            invDenArr[l] = 1.0f / (1.0f + kFb * g4);
        }
        const Float4 invDen = Float4::fromRawArray(invDenArr);
        const Float4 g2 = gV * gV;
        const Float4 g3 = g2 * gV;

        for (int i = 0; i < numSamples; ++i)
        {
            alignas(16) float inArr[4]{
                buffers[0] ? buffers[0][i] : 0.0f,
                buffers[1] ? buffers[1][i] : 0.0f,
                buffers[2] ? buffers[2][i] : 0.0f,
                buffers[3] ? buffers[3][i] : 0.0f
            };
            const Float4 dry = Float4::fromRawArray(inArr);
            const Float4 driven = (params.drive > 0.01f) ? fastTanhSimd(dry * Float4(driveGain)) : dry;

            const Float4 S = g3 * z0 + g2 * z1 + gV * z2 + z3;
            const Float4 u = (driven * Float4(comp) - Float4(kFb) * S) * invDen;
            const Float4 uSat = fastTanhSimd(u);

            const Float4 v0 = (uSat - z0) * gV;
            const Float4 y0 = v0 + z0;
            z0 = y0 + v0;

            const Float4 v1 = (y0 - z1) * gV;
            const Float4 y1 = v1 + z1;
            z1 = y1 + v1;

            const Float4 v2 = (y1 - z2) * gV;
            const Float4 y2 = v2 + z2;
            z2 = y2 + v2;

            const Float4 v3 = (y2 - z3) * gV;
            const Float4 y3 = v3 + z3;
            z3 = y3 + v3;

            const Float4 out = dry * Float4(dryMix) + y3 * Float4(mix);
            alignas(16) float outArr[4]{};
            out.copyToRawArray(outArr);
            for (int l = 0; l < 4; ++l)
            {
                if (buffers[static_cast<size_t>(l)] != nullptr)
                    buffers[static_cast<size_t>(l)][i] = outArr[l];
            }
        }

        z0.copyToRawArray(s0);
        z1.copyToRawArray(s1);
        z2.copyToRawArray(s2);
        z3.copyToRawArray(s3);
        for (int l = 0; l < 4; ++l)
        {
            if (auto* st = states[static_cast<size_t>(l)])
            {
                st->ladderS[0] = clampSafe(s0[l]);
                st->ladderS[1] = clampSafe(s1[l]);
                st->ladderS[2] = clampSafe(s2[l]);
                st->ladderS[3] = clampSafe(s3[l]);
            }
        }
        return;
    }

    // ZDF TPT State-Variable Filter (4-voice SIMD)
    alignas(16) float a1Arr[4]{};
    alignas(16) float a2Arr[4]{};
    alignas(16) float a3Arr[4]{};
    alignas(16) float ic1Arr[4]{};
    alignas(16) float ic2Arr[4]{};
    alignas(16) float ic3Arr[4]{};
    alignas(16) float ic4Arr[4]{};

    const float kDamp = std::max(0.02f, 2.0f * (1.0f - res * 0.985f));
    const double maxFreq = sampleRate_ * 0.45;
    for (int l = 0; l < 4; ++l)
    {
        const double fc = std::clamp(static_cast<double>(cutoffsHz[static_cast<size_t>(l)]), 20.0, maxFreq);
        const float g = static_cast<float>(std::tan(kPiD * fc / sampleRate_));
        const float a1 = 1.0f / (1.0f + g * (g + kDamp));
        const float a2 = g * a1;
        const float a3 = g * a2;
        a1Arr[l] = a1;
        a2Arr[l] = a2;
        a3Arr[l] = a3;
        if (const auto* st = states[static_cast<size_t>(l)])
        {
            ic1Arr[l] = st->ic1eq;
            ic2Arr[l] = st->ic2eq;
            ic3Arr[l] = st->ic3eq;
            ic4Arr[l] = st->ic4eq;
        }
    }

    const Float4 a1V = Float4::fromRawArray(a1Arr);
    const Float4 a2V = Float4::fromRawArray(a2Arr);
    const Float4 a3V = Float4::fromRawArray(a3Arr);
    const Float4 kV(kDamp);
    Float4 ic1 = Float4::fromRawArray(ic1Arr);
    Float4 ic2 = Float4::fromRawArray(ic2Arr);
    Float4 ic3 = Float4::fromRawArray(ic3Arr);
    Float4 ic4 = Float4::fromRawArray(ic4Arr);

    const bool isDriven = params.drive > 0.01f;
    for (int i = 0; i < numSamples; ++i)
    {
        alignas(16) float inArr[4]{
            buffers[0] ? buffers[0][i] : 0.0f,
            buffers[1] ? buffers[1][i] : 0.0f,
            buffers[2] ? buffers[2][i] : 0.0f,
            buffers[3] ? buffers[3][i] : 0.0f
        };
        const Float4 dry = Float4::fromRawArray(inArr);
        const Float4 v0 = isDriven ? fastTanhSimd(dry * Float4(driveGain)) : dry;

        const Float4 v3 = v0 - ic2;
        const Float4 v1 = a1V * ic1 + a2V * v3;
        const Float4 v2 = ic2 + a2V * ic1 + a3V * v3;
        ic1 = Float4(2.0f) * v1 - ic1;
        ic2 = Float4(2.0f) * v2 - ic2;
        if (isDriven)
        {
            const Float4 rail(3.0f);
            const Float4 invRail(1.0f / 3.0f);
            ic1 = rail * fastTanhSimd(ic1 * invRail);
            ic2 = rail * fastTanhSimd(ic2 * invRail);
        }

        Float4 wet;
        switch (params.topology)
        {
            case FilterTopology::Lowpass12SVF:
                wet = v2;
                break;
            case FilterTopology::Highpass12SVF:
                wet = v0 - kV * v1 - v2;
                break;
            case FilterTopology::Highpass24SVF:
            {
                Float4 hp1 = v0 - kV * v1 - v2;
                if (isDriven)
                    hp1 = Float4(2.5f) * fastTanhSimd(hp1 * Float4(0.4f));
                const Float4 v3b = hp1 - ic4;
                const Float4 v1b = a1V * ic3 + a2V * v3b;
                const Float4 v2b = ic4 + a2V * ic3 + a3V * v3b;
                ic3 = Float4(2.0f) * v1b - ic3;
                ic4 = Float4(2.0f) * v2b - ic4;
                if (isDriven)
                {
                    const Float4 rail(3.0f);
                    const Float4 invRail(1.0f / 3.0f);
                    ic3 = rail * fastTanhSimd(ic3 * invRail);
                    ic4 = rail * fastTanhSimd(ic4 * invRail);
                }
                wet = hp1 - kV * v1b - v2b;
                break;
            }
            case FilterTopology::Bandpass12SVF:
                wet = v1;
                break;
            case FilterTopology::Notch:
                wet = v0 - kV * v1;
                break;
            case FilterTopology::Peak:
                wet = v0 + Float4(1.5f * params.resonance) * v1;
                break;
            case FilterTopology::Allpass:
                wet = v0 - Float4(2.0f) * kV * v1;
                break;
            default:
                wet = v2;
                break;
        }

        if (isDriven)
            wet = Float4(4.0f) * fastTanhSimd(wet * Float4(0.25f));

        const Float4 out = dry * Float4(dryMix) + wet * Float4(mix);
        alignas(16) float outArr[4]{};
        out.copyToRawArray(outArr);
        for (int l = 0; l < 4; ++l)
        {
            if (buffers[static_cast<size_t>(l)] != nullptr)
                buffers[static_cast<size_t>(l)][i] = outArr[l];
        }
    }

    ic1.copyToRawArray(ic1Arr);
    ic2.copyToRawArray(ic2Arr);
    ic3.copyToRawArray(ic3Arr);
    ic4.copyToRawArray(ic4Arr);
    for (int l = 0; l < 4; ++l)
    {
        if (auto* st = states[static_cast<size_t>(l)])
        {
            st->ic1eq = clampSafe(ic1Arr[l]);
            st->ic2eq = clampSafe(ic2Arr[l]);
            st->ic3eq = clampSafe(ic3Arr[l]);
            st->ic4eq = clampSafe(ic4Arr[l]);
        }
    }
}

void FilterEngine::processSingleVoiceSlot(VoiceFilterSlotState& state,
                                          const FilterSlotParams& params,
                                          float effectiveCutoffHz,
                                          float* audio,
                                          int numSamples,
                                          int combPoolSlotIdx) noexcept
{
    if (params.bypass || audio == nullptr || numSamples <= 0)
        return;

    const float mix = std::clamp(params.mix, 0.0f, 1.0f);
    const float dryMix = 1.0f - mix;
    const float res = std::clamp(params.resonance, 0.0f, 0.99f);
    const float driveGain = 1.0f + params.drive * 3.5f;

    if (params.topology == FilterTopology::Comb)
    {
        const int maxSlot = std::max(1, static_cast<int>(combPool_.size() / VoiceFilterSlotState::kMaxCombSamples));
        const int safeSlot = std::clamp(combPoolSlotIdx, 0, maxSlot - 1);
        float* combBuf = combPool_.data() + static_cast<size_t>(safeSlot) * VoiceFilterSlotState::kMaxCombSamples;

        const double fc = std::clamp(static_cast<double>(effectiveCutoffHz), 30.0, sampleRate_ * 0.45);
        const float delaySamples = std::clamp(static_cast<float>(sampleRate_ / fc),
                                              2.0f,
                                              static_cast<float>(VoiceFilterSlotState::kMaxCombSamples - 2));
        const float fbGain = std::clamp(res * 0.94f, 0.0f, 0.95f);
        const float dampCoeff = 0.25f + 0.55f * (1.0f - params.drive);

        for (int i = 0; i < numSamples; ++i)
        {
            const float dry = audio[i];
            float readPos = static_cast<float>(state.combWriteIdx) - delaySamples;
            if (readPos < 0.0f)
                readPos += static_cast<float>(VoiceFilterSlotState::kMaxCombSamples);

            const int i0 = static_cast<int>(readPos) & (VoiceFilterSlotState::kMaxCombSamples - 1);
            const int i1 = (i0 + 1) & (VoiceFilterSlotState::kMaxCombSamples - 1);
            const float frac = readPos - std::floor(readPos);
            const float delayed = combBuf[i0] + frac * (combBuf[i1] - combBuf[i0]);

            state.combDampState += (1.0f - dampCoeff) * (delayed - state.combDampState);
            const float fb = (params.drive > 0.01f)
                                 ? fastTanh(state.combDampState * (1.0f + params.drive))
                                 : state.combDampState;

            combBuf[state.combWriteIdx] = clampSafe(dry + fbGain * fb);
            state.combWriteIdx = (state.combWriteIdx + 1) & (VoiceFilterSlotState::kMaxCombSamples - 1);

            const float wet = 0.5f * (dry + delayed);
            audio[i] = dry * dryMix + wet * mix;
        }
        return;
    }

    if (params.topology == FilterTopology::FormantVowel)
    {
        const float norm = std::clamp(std::log2(std::max(20.0f, effectiveCutoffHz) / 20.0f) / std::log2(1000.0f), 0.0f, 1.0f);
        const float vPos = norm * 4.0f;
        const int v0 = std::min(3, static_cast<int>(vPos));
        const int v1 = v0 + 1;
        const float vf = vPos - static_cast<float>(v0);

        const float kBand = std::max(0.06f, 0.35f * (1.0f - res * 0.85f));
        const std::array<float, 3> bandGains{1.0f, 0.72f, 0.42f};
        std::array<float, 3> a1{}, a2{}, a3{};

        for (int b = 0; b < 3; ++b)
        {
            const float fHz = kVowelFreqs[static_cast<size_t>(v0)][static_cast<size_t>(b)] * (1.0f - vf) +
                              kVowelFreqs[static_cast<size_t>(v1)][static_cast<size_t>(b)] * vf;
            const double fc = std::clamp(static_cast<double>(fHz), 60.0, sampleRate_ * 0.44);
            const float g = static_cast<float>(std::tan(kPiD * fc / sampleRate_));
            a1[static_cast<size_t>(b)] = 1.0f / (1.0f + g * (g + kBand));
            a2[static_cast<size_t>(b)] = g * a1[static_cast<size_t>(b)];
            a3[static_cast<size_t>(b)] = g * a2[static_cast<size_t>(b)];
        }

        for (int i = 0; i < numSamples; ++i)
        {
            const float dry = audio[i];
            const float in = (params.drive > 0.01f) ? fastTanh(dry * driveGain) : dry;
            float sum = 0.0f;

            for (int b = 0; b < 3; ++b)
            {
                const float v3 = in - state.fmtIc2[static_cast<size_t>(b)];
                const float v1b = a1[static_cast<size_t>(b)] * state.fmtIc1[static_cast<size_t>(b)] + a2[static_cast<size_t>(b)] * v3;
                const float v2b = state.fmtIc2[static_cast<size_t>(b)] + a2[static_cast<size_t>(b)] * state.fmtIc1[static_cast<size_t>(b)] + a3[static_cast<size_t>(b)] * v3;
                state.fmtIc1[static_cast<size_t>(b)] = clampSafe(2.0f * v1b - state.fmtIc1[static_cast<size_t>(b)]);
                state.fmtIc2[static_cast<size_t>(b)] = clampSafe(2.0f * v2b - state.fmtIc2[static_cast<size_t>(b)]);
                sum += v1b * bandGains[static_cast<size_t>(b)];
            }

            audio[i] = dry * dryMix + (sum * 0.65f) * mix;
        }
        return;
    }

    if (params.topology == FilterTopology::Lowpass24Ladder && (params.drive > 0.05f || res > 0.72f))
    {
        const double osRate = sampleRate_ * 2.0;
        const double fc = std::clamp(static_cast<double>(effectiveCutoffHz), 20.0, sampleRate_ * 0.44);
        const float wd = static_cast<float>(std::tan(kPiD * fc / osRate));
        const float g = wd / (1.0f + wd);
        const float g2 = g * g;
        const float g3 = g2 * g;
        const float g4 = g2 * g2;
        const float kFb = res * 3.92f;
        const float invDen = 1.0f / (1.0f + kFb * g4);
        const float comp = 1.0f + 0.35f * res;

        auto stepLadder = [&](float x) noexcept -> float
        {
            const float driven = fastTanh(x * driveGain);
            const float S = g3 * state.ladderS[0] + g2 * state.ladderS[1] + g * state.ladderS[2] + state.ladderS[3];
            const float u = fastTanh((driven * comp - kFb * S) * invDen);

            float sig = u;
            for (int p = 0; p < 4; ++p)
            {
                const float v = (sig - state.ladderS[static_cast<size_t>(p)]) * g;
                const float y = v + state.ladderS[static_cast<size_t>(p)];
                state.ladderS[static_cast<size_t>(p)] = clampSafe(y + v);
                sig = y;
            }
            return sig;
        };

        for (int i = 0; i < numSamples; ++i)
        {
            const float dry = audio[i];
            const float mid = 0.5f * (state.osPrevInput + dry);
            state.osPrevInput = dry;

            const float y0 = stepLadder(mid);
            const float y1 = stepLadder(dry);
            const float decimated = 0.5f * (y0 + y1);
            state.osDownState = decimated;

            audio[i] = dry * dryMix + decimated * mix;
        }
        return;
    }

    std::array<VoiceFilterSlotState*, 4> sPtrs{&state, nullptr, nullptr, nullptr};
    std::array<float, 4> cArr{effectiveCutoffHz, effectiveCutoffHz, effectiveCutoffHz, effectiveCutoffHz};
    std::array<float*, 4> bPtrs{audio, nullptr, nullptr, nullptr};
    FilterSlotParams cleanParams = params;
    if (cleanParams.topology == FilterTopology::Lowpass24Ladder)
    {
        cleanParams.drive = std::min(cleanParams.drive, 0.04f);
        cleanParams.resonance = std::min(cleanParams.resonance, 0.72f);
    }
    processFourVoicesSIMD(sPtrs, cleanParams, cArr, bPtrs, numSamples, {combPoolSlotIdx, 0, 0, 0});
}

float FilterEngine::evaluateMagnitudeResponse(FilterTopology topology,
                                              float cutoffHz,
                                              float resonance,
                                              float mix,
                                              double sampleRate,
                                              double probeFreqHz) noexcept
{
    const double sr = std::max(8000.0, sampleRate);
    const double fc = std::clamp(static_cast<double>(cutoffHz), 20.0, sr * 0.45);
    const double f = std::clamp(probeFreqHz, 10.0, sr * 0.49);
    const float m = std::clamp(mix, 0.0f, 1.0f);
    const float res = std::clamp(resonance, 0.0f, 0.99f);

    const double w = std::tan(kPiD * f / sr) / std::tan(kPiD * fc / sr);
    const std::complex<double> s(0.0, w);
    const double k = std::max(0.02, 2.0 * (1.0 - static_cast<double>(res) * 0.985));

    std::complex<double> H(1.0, 0.0);
    const std::complex<double> denom = s * s + k * s + 1.0;

    switch (topology)
    {
        case FilterTopology::Lowpass12SVF:
            H = 1.0 / denom;
            break;
        case FilterTopology::Lowpass24Ladder:
        {
            const double comp = 1.0 + 0.35 * static_cast<double>(res);
            const double kFb = static_cast<double>(res) * 3.92;
            const std::complex<double> onePole = 1.0 / (s + 1.0);
            const std::complex<double> p4 = onePole * onePole * onePole * onePole;
            H = (comp * p4) / (1.0 + kFb * p4);
            break;
        }
        case FilterTopology::Highpass12SVF:
            H = (s * s) / denom;
            break;
        case FilterTopology::Highpass24SVF:
            H = ((s * s) / denom) * ((s * s) / denom);
            break;
        case FilterTopology::Bandpass12SVF:
            H = s / denom;
            break;
        case FilterTopology::Notch:
            H = (s * s + 1.0) / denom;
            break;
        case FilterTopology::Peak:
            H = 1.0 + (1.5 * static_cast<double>(res)) * (s / denom);
            break;
        case FilterTopology::Allpass:
            H = (s * s - k * s + 1.0) / denom;
            break;
        case FilterTopology::Comb:
        {
            const double delaySamples = std::clamp(sr / fc, 2.0, static_cast<double>(VoiceFilterSlotState::kMaxCombSamples - 2));
            const double fb = std::clamp(static_cast<double>(res) * 0.94, 0.0, 0.95);
            const std::complex<double> zMinusD = std::polar(1.0, -2.0 * kPiD * f * delaySamples / sr);
            H = 0.5 * (1.0 + zMinusD / (1.0 - fb * zMinusD));
            break;
        }
        case FilterTopology::FormantVowel:
        {
            const float norm = std::clamp(std::log2(std::max(20.0f, cutoffHz) / 20.0f) / std::log2(1000.0f), 0.0f, 1.0f);
            const float vPos = norm * 4.0f;
            const int v0 = std::min(3, static_cast<int>(vPos));
            const int v1 = v0 + 1;
            const float vf = vPos - static_cast<float>(v0);
            const double kBand = std::max(0.06, 0.35 * (1.0 - static_cast<double>(res) * 0.85));
            const double gains[3] = {1.0, 0.72, 0.42};
            std::complex<double> sum(0.0, 0.0);
            for (int b = 0; b < 3; ++b)
            {
                const double fb = static_cast<double>(kVowelFreqs[static_cast<size_t>(v0)][static_cast<size_t>(b)] * (1.0f - vf) +
                                                      kVowelFreqs[static_cast<size_t>(v1)][static_cast<size_t>(b)] * vf);
                const double wb = std::tan(kPiD * f / sr) / std::tan(kPiD * std::clamp(fb, 60.0, sr * 0.44) / sr);
                const std::complex<double> sb(0.0, wb);
                sum += gains[b] * (sb / (sb * sb + kBand * sb + 1.0));
            }
            H = sum * 0.65;
            break;
        }
    }

    const std::complex<double> blended = std::complex<double>(1.0 - m, 0.0) + static_cast<double>(m) * H;
    return static_cast<float>(std::abs(blended));
}

} // namespace circular::dsp
