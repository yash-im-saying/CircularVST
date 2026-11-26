#include "EnvelopeEngine.h"

#include <algorithm>
#include <cmath>

namespace circular::dsp
{

float AdsrInstance::shapeProgress(float t01, float curve) noexcept
{
    const float t = std::clamp(t01, 0.0f, 1.0f);
    if (std::abs(curve) < 1.0e-4f)
        return t;

    // Monotonic normalized power/exp shaping in [0, 1] -> [0, 1]
    // curve > 0 -> convex fast initial rise / fast initial decay (classic analog capacitor discharge)
    const float p = std::pow(2.0f, std::clamp(curve, -1.0f, 1.0f) * 2.0f);
    return 1.0f - std::pow(1.0f - t, p);
}

void AdsrInstance::reset() noexcept
{
    stage_ = Stage::Idle;
    phase_ = 0.0f;
    currentLevel_ = 0.0f;
    stageStartLevel_ = 0.0f;
}

void AdsrInstance::noteOn(bool preserveLevel) noexcept
{
    stageStartLevel_ = preserveLevel ? currentLevel_ : 0.0f;
    if (!preserveLevel)
        currentLevel_ = 0.0f;
    phase_ = 0.0f;
    stage_ = Stage::Attack;
}

void AdsrInstance::noteOff() noexcept
{
    if (stage_ == Stage::Idle || stage_ == Stage::Release)
        return;
    stageStartLevel_ = currentLevel_;
    phase_ = 0.0f;
    stage_ = Stage::Release;
}

float AdsrInstance::processBlock(const AdsrParams& params, double sampleRate, int numSamples, float& outStartLevel) noexcept
{
    outStartLevel = currentLevel_;
    if (stage_ == Stage::Idle || numSamples <= 0)
        return currentLevel_;

    const double sr = std::max(8000.0, sampleRate);
    double remainingSamples = static_cast<double>(numSamples);

    while (remainingSamples > 0.0 && stage_ != Stage::Idle)
    {
        switch (stage_)
        {
            case Stage::Attack:
            {
                const double durSamples = std::max(1.0, static_cast<double>(params.attackMs) * 0.001 * sr);
                const double step = remainingSamples / durSamples;
                if (static_cast<double>(phase_) + step >= 1.0)
                {
                    const double used = (1.0 - static_cast<double>(phase_)) * durSamples;
                    remainingSamples = std::max(0.0, remainingSamples - used);
                    currentLevel_ = 1.0f;
                    stageStartLevel_ = 1.0f;
                    phase_ = 0.0f;
                    stage_ = Stage::Decay;
                }
                else
                {
                    phase_ += static_cast<float>(step);
                    remainingSamples = 0.0;
                    const float shaped = shapeProgress(phase_, params.curve * 0.65f);
                    currentLevel_ = stageStartLevel_ + (1.0f - stageStartLevel_) * shaped;
                }
                break;
            }

            case Stage::Decay:
            {
                const float sus = std::clamp(params.sustain, 0.0f, 1.0f);
                const double durSamples = std::max(1.0, static_cast<double>(params.decayMs) * 0.001 * sr);
                const double step = remainingSamples / durSamples;
                if (static_cast<double>(phase_) + step >= 1.0)
                {
                    const double used = (1.0 - static_cast<double>(phase_)) * durSamples;
                    remainingSamples = std::max(0.0, remainingSamples - used);
                    currentLevel_ = sus;
                    stageStartLevel_ = sus;
                    phase_ = 0.0f;
                    stage_ = Stage::Sustain;
                }
                else
                {
                    phase_ += static_cast<float>(step);
                    remainingSamples = 0.0;
                    const float shaped = shapeProgress(phase_, params.curve);
                    currentLevel_ = stageStartLevel_ + (sus - stageStartLevel_) * shaped;
                }
                break;
            }

            case Stage::Sustain:
            {
                currentLevel_ = std::clamp(params.sustain, 0.0f, 1.0f);
                remainingSamples = 0.0;
                break;
            }

            case Stage::Release:
            {
                const double durSamples = std::max(1.0, static_cast<double>(params.releaseMs) * 0.001 * sr);
                const double step = remainingSamples / durSamples;
                if (static_cast<double>(phase_) + step >= 1.0)
                {
                    currentLevel_ = 0.0f;
                    stageStartLevel_ = 0.0f;
                    phase_ = 0.0f;
                    stage_ = Stage::Idle;
                    remainingSamples = 0.0;
                }
                else
                {
                    phase_ += static_cast<float>(step);
                    remainingSamples = 0.0;
                    const float shaped = shapeProgress(phase_, params.curve);
                    currentLevel_ = std::max(0.0f, stageStartLevel_ * (1.0f - shaped));
                }
                break;
            }

            case Stage::Idle:
                remainingSamples = 0.0;
                break;
        }
    }

    return currentLevel_;
}

void VoiceEnvelopeBank::reset() noexcept
{
    for (auto& e : ampOscEnvs) e.reset();
    ampMasterEnv.reset();
    for (auto& e : modEnvs) e.reset();
}

void VoiceEnvelopeBank::noteOn(bool preserveLevel) noexcept
{
    for (auto& e : ampOscEnvs) e.noteOn(preserveLevel);
    ampMasterEnv.noteOn(preserveLevel);
    for (auto& e : modEnvs) e.noteOn(preserveLevel);
}

void VoiceEnvelopeBank::noteOff() noexcept
{
    for (auto& e : ampOscEnvs) e.noteOff();
    ampMasterEnv.noteOff();
    for (auto& e : modEnvs) e.noteOff();
}

bool VoiceEnvelopeBank::isVoiceFinished(AmpEnvMode mode,
                                        const std::array<bool, kNumOscillators>& oscBypassed) const noexcept
{
    if (mode == AmpEnvMode::Master)
        return !ampMasterEnv.isActive();

    for (int i = 0; i < kNumOscillators; ++i)
    {
        if (!oscBypassed[static_cast<size_t>(i)] && ampOscEnvs[static_cast<size_t>(i)].isActive())
            return false;
    }
    return true;
}

void EnvelopeEngine::prepare(double sampleRate) noexcept
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
}

void EnvelopeEngine::reset() noexcept
{
}

} // namespace circular::dsp
