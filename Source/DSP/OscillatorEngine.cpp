#include "OscillatorEngine.h"

#include <algorithm>
#include <cmath>

namespace circular::dsp
{

namespace
{

constexpr double kTwoPiD = 6.28318530717958647692;

inline float nextWhiteNoise(uint32_t& seed) noexcept
{
    seed = seed * 1664525u + 1013904223u;
    return static_cast<float>(static_cast<int32_t>(seed)) * 4.65661287e-10f; // [-1, 1)
}

inline float cubicHermite(float ym1, float y0, float y1, float y2, float t) noexcept
{
    const float c0 = y0;
    const float c1 = 0.5f * (y1 - ym1);
    const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
    const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
    return ((c3 * t + c2) * t + c1) * t + c0;
}

inline float readMipSample(const float* framePtr, float indexFloat) noexcept
{
    int idx0 = static_cast<int>(indexFloat);
    const float frac = indexFloat - static_cast<float>(idx0);
    idx0 &= (kWavetableFrameSize - 1);
    const int idxm1 = (idx0 - 1) & (kWavetableFrameSize - 1);
    // Guard samples at [kWavetableFrameSize..kWavetableFrameSize+3] allow fast branchless +1/+2 reads
    return cubicHermite(framePtr[idxm1], framePtr[idx0], framePtr[idx0 + 1], framePtr[idx0 + 2], frac);
}

inline void selectStrictBandLimitedMip(double dt, int& mip0, int& mip1, float& mipFrac) noexcept
{
    const double maxSafeHarmonic = std::max(1.0, 0.45 / std::max(dt, 1.0e-6));
    int chosen = MipmappedWavetable::kNumMipLevels - 1;
    for (int m = 0; m < MipmappedWavetable::kNumMipLevels; ++m)
    {
        if (static_cast<double>(MipmappedWavetable::kMipHarmonicLimits[static_cast<size_t>(m)]) <= maxSafeHarmonic)
        {
            chosen = m;
            break;
        }
    }
    mip0 = chosen;
    mip1 = std::min(chosen + 1, MipmappedWavetable::kNumMipLevels - 1);
    if (mip0 > 0 && mip0 == chosen)
    {
        const double hi = static_cast<double>(MipmappedWavetable::kMipHarmonicLimits[static_cast<size_t>(mip0 - 1)]);
        const double lo = static_cast<double>(MipmappedWavetable::kMipHarmonicLimits[static_cast<size_t>(mip0)]);
        // Smooth blend strictly between guaranteed-safe chosen mip and softer mip1, never exceeding maxSafeHarmonic
        const double ratio = std::clamp((maxSafeHarmonic - lo) / std::max(1.0, hi - lo), 0.0, 1.0);
        mipFrac = static_cast<float>(1.0 - ratio) * 0.35f;
    }
    else
    {
        mipFrac = 0.0f;
    }
}

} // namespace

void VoiceOscillatorState::reset(float initialPhase, uint32_t seed) noexcept
{
    phase = static_cast<double>(std::clamp(initialPhase, 0.0f, 0.999999f));
    smoothedGain = 0.0f;
    smoothedShape = 0.5f;
    driftRandomState = 0.0f;
    rngSeed = seed != 0u ? seed : 0x9E3779B9u;
}

void OscillatorEngine::prepare(double sampleRate, int maxBlockSize) noexcept
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    invSampleRate_ = 1.0 / sampleRate_;
    maxBlockSize_ = std::max(1, maxBlockSize);
}

void OscillatorEngine::reset() noexcept
{
}

float OscillatorEngine::polyBlep(double t, double dt) noexcept
{
    if (dt <= 0.0)
        return 0.0f;
    if (t < dt)
    {
        const double x = t / dt;
        return static_cast<float>(x + x - x * x - 1.0);
    }
    if (t > 1.0 - dt)
    {
        const double x = (t - 1.0) / dt;
        return static_cast<float>(x * x + x + x + 1.0);
    }
    return 0.0f;
}

float OscillatorEngine::polyBlamp(double t, double dt) noexcept
{
    if (dt <= 0.0)
        return 0.0f;
    if (t < dt)
    {
        const double u = t / dt;
        const double r = 1.0 - u;
        return static_cast<float>(0.25 * dt * r * r);
    }
    if (t > 1.0 - dt)
    {
        const double u = (t - 1.0) / dt;
        const double r = 1.0 + u;
        return static_cast<float>(0.25 * dt * r * r);
    }
    return 0.0f;
}

bool OscillatorEngine::renderOscillator(VoiceOscillatorState& state,
                                        const OscillatorParams& params,
                                        const MipmappedWavetable* wavetable,
                                        const MipmappedWavetable* bandLimitedSaw,
                                        float voiceMidiNote,
                                        float calPitchDriftNorm,
                                        float calAgeNorm,
                                        float voiceToleranceCents,
                                        float* monoOut,
                                        int numSamples) noexcept
{
    if (params.bypass || numSamples <= 0)
        return false;

    const float targetGain = params.levelGain;
    if (targetGain <= 1.0e-5f && state.smoothedGain <= 1.0e-5f)
        return false;

    // Update slow analog thermal random walk once per block
    const float noiseStep = nextWhiteNoise(state.rngSeed) * 0.08f;
    state.driftRandomState = std::clamp(state.driftRandomState * 0.992f + noiseStep, -1.0f, 1.0f);

    const float totalDriftCents =
        voiceToleranceCents * (0.35f + 0.65f * calAgeNorm) +
        state.driftRandomState * 16.0f * params.driftAmount * calPitchDriftNorm;

    const double effectiveMidi = static_cast<double>(voiceMidiNote) +
                                 static_cast<double>(params.octave * 12 + params.semi) +
                                 static_cast<double>(params.fineCents + totalDriftCents) * 0.01;

    const double freqHz = std::clamp(440.0 * std::pow(2.0, (effectiveMidi - 69.0) / 12.0),
                                     1.0,
                                     sampleRate_ * 0.48);
    const double dt = freqHz * invSampleRate_;

    const float gainStep = (targetGain - state.smoothedGain) / static_cast<float>(numSamples);
    const float targetShape = std::clamp(params.shapePos, 0.0f, 1.0f);
    const float shapeStep = (targetShape - state.smoothedShape) / static_cast<float>(numSamples);

    float g = state.smoothedGain;
    float shape = state.smoothedShape;
    double p = state.phase;

    switch (params.waveform)
    {
        case OscWaveform::Sine:
        {
            const float ageHarmonic = 0.015f * calAgeNorm;
            for (int i = 0; i < numSamples; ++i)
            {
                const float s = static_cast<float>(std::sin(kTwoPiD * p));
                // Subtle even/odd analog warmth when Component Aging > 0
                const float warm = s + ageHarmonic * (s * s - 0.5f);
                monoOut[i] = warm * g;
                g += gainStep;
                p += dt;
                if (p >= 1.0) p -= 1.0;
            }
            break;
        }

        case OscWaveform::Saw:
        {
            if (bandLimitedSaw != nullptr && bandLimitedSaw->numFrames > 0)
            {
                int mip0 = 0;
                int mip1 = 0;
                float mipFrac = 0.0f;
                selectStrictBandLimitedMip(dt, mip0, mip1, mipFrac);
                const float* ptr0 = bandLimitedSaw->getFrameMipPtr(0, mip0);
                const float* ptr1 = bandLimitedSaw->getFrameMipPtr(0, mip1);
                for (int i = 0; i < numSamples; ++i)
                {
                    const float samplePos = static_cast<float>(p * static_cast<double>(kWavetableFrameSize));
                    const float s0 = readMipSample(ptr0, samplePos);
                    const float s1 = readMipSample(ptr1, samplePos);
                    monoOut[i] = (s0 + mipFrac * (s1 - s0)) * g;
                    g += gainStep;
                    p += dt;
                    if (p >= 1.0) p -= 1.0;
                }
            }
            else
            {
                for (int i = 0; i < numSamples; ++i)
                {
                    float s = static_cast<float>(2.0 * p - 1.0);
                    s -= polyBlep(p, dt);
                    monoOut[i] = s * g;
                    g += gainStep;
                    p += dt;
                    if (p >= 1.0) p -= 1.0;
                }
            }
            break;
        }

        case OscWaveform::Triangle:
        {
            for (int i = 0; i < numSamples; ++i)
            {
                const float naive = (p < 0.5) ? static_cast<float>(1.0 - 4.0 * p) : static_cast<float>(4.0 * p - 3.0);
                const double pHalf = (p >= 0.5) ? (p - 0.5) : (p + 0.5);
                const float corrected = naive - 8.0f * polyBlamp(p, dt) + 8.0f * polyBlamp(pHalf, dt);
                monoOut[i] = corrected * g;
                g += gainStep;
                p += dt;
                if (p >= 1.0) p -= 1.0;
            }
            break;
        }

        case OscWaveform::SquarePWM:
        {
            if (bandLimitedSaw != nullptr && bandLimitedSaw->numFrames > 0)
            {
                int mip0 = 0;
                int mip1 = 0;
                float mipFrac = 0.0f;
                selectStrictBandLimitedMip(dt, mip0, mip1, mipFrac);
                const float* ptr0 = bandLimitedSaw->getFrameMipPtr(0, mip0);
                const float* ptr1 = bandLimitedSaw->getFrameMipPtr(0, mip1);
                for (int i = 0; i < numSamples; ++i)
                {
                    const double pw = static_cast<double>(std::clamp(0.05f + 0.90f * shape, 0.05f, 0.95f));
                    double pShift = p - pw;
                    if (pShift < 0.0) pShift += 1.0;

                    const float posA = static_cast<float>(p * static_cast<double>(kWavetableFrameSize));
                    const float posB = static_cast<float>(pShift * static_cast<double>(kWavetableFrameSize));
                    const float sawA = readMipSample(ptr0, posA) + mipFrac * (readMipSample(ptr1, posA) - readMipSample(ptr0, posA));
                    const float sawB = readMipSample(ptr0, posB) + mipFrac * (readMipSample(ptr1, posB) - readMipSample(ptr0, posB));
                    // Saw(p) - Saw(p - pw) yields exact band-limited PWM; dcComp centers pulse
                    const float dcComp = static_cast<float>(2.0 * pw - 1.0);
                    monoOut[i] = ((sawA - sawB) - dcComp) * g;
                    g += gainStep;
                    shape += shapeStep;
                    p += dt;
                    if (p >= 1.0) p -= 1.0;
                }
            }
            else
            {
                for (int i = 0; i < numSamples; ++i)
                {
                    const double pw = static_cast<double>(std::clamp(0.05f + 0.90f * shape, 0.05f, 0.95f));
                    float s = (p < pw) ? 1.0f : -1.0f;
                    s += polyBlep(p, dt);
                    double pFall = p - pw;
                    if (pFall < 0.0) pFall += 1.0;
                    s -= polyBlep(pFall, dt);
                    const float dcComp = static_cast<float>(2.0 * pw - 1.0);
                    monoOut[i] = (s - dcComp) * g;
                    g += gainStep;
                    shape += shapeStep;
                    p += dt;
                    if (p >= 1.0) p -= 1.0;
                }
            }
            break;
        }

        case OscWaveform::Wavetable:
        {
            if (wavetable == nullptr || wavetable->numFrames <= 0)
            {
                for (int i = 0; i < numSamples; ++i)
                {
                    monoOut[i] = static_cast<float>(std::sin(kTwoPiD * p)) * g;
                    g += gainStep;
                    p += dt;
                    if (p >= 1.0) p -= 1.0;
                }
                break;
            }

            int mip0 = 0;
            int mip1 = 0;
            float mipFrac = 0.0f;
            selectStrictBandLimitedMip(dt, mip0, mip1, mipFrac);

            const float maxFrameIdx = static_cast<float>(std::max(0, wavetable->numFrames - 1));
            for (int i = 0; i < numSamples; ++i)
            {
                const float fPos = std::clamp(shape, 0.0f, 1.0f) * maxFrameIdx;
                const int f0 = static_cast<int>(fPos);
                const int f1 = std::min(f0 + 1, wavetable->numFrames - 1);
                const float fFrac = fPos - static_cast<float>(f0);

                const float samplePos = static_cast<float>(p * static_cast<double>(kWavetableFrameSize));

                const float s00 = readMipSample(wavetable->getFrameMipPtr(f0, mip0), samplePos);
                const float s01 = readMipSample(wavetable->getFrameMipPtr(f0, mip1), samplePos);
                const float frame0Val = s00 + mipFrac * (s01 - s00);

                float val = frame0Val;
                if (f1 != f0)
                {
                    const float s10 = readMipSample(wavetable->getFrameMipPtr(f1, mip0), samplePos);
                    const float s11 = readMipSample(wavetable->getFrameMipPtr(f1, mip1), samplePos);
                    const float frame1Val = s10 + mipFrac * (s11 - s10);
                    val = frame0Val + fFrac * (frame1Val - frame0Val);
                }

                monoOut[i] = val * g;
                g += gainStep;
                shape += shapeStep;
                p += dt;
                if (p >= 1.0) p -= 1.0;
            }
            break;
        }
    }

    state.phase = p;
    state.smoothedGain = targetGain;
    state.smoothedShape = targetShape;
    return true;
}

} // namespace circular::dsp
