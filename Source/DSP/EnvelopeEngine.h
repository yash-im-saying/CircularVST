#pragma once

#include "../Core/Types.h"

#include <array>

namespace circular::dsp
{

struct AdsrParams
{
    float attackMs{12.0f};
    float decayMs{650.0f};
    float sustain{0.80f};
    float releaseMs{520.0f};
    float curve{0.25f}; // [-1..+1]: 0 = linear, >0 = fast exp analog curve, <0 = slow log curve
};

/**
 * Single click-free ADSR generator with normalized stage phase + analog curve tension.
 * Retriggering starts smoothly from currentLevel; release decays smoothly from currentLevel.
 */
class AdsrInstance
{
public:
    enum class Stage : uint8_t
    {
        Idle = 0,
        Attack,
        Decay,
        Sustain,
        Release
    };

    void reset() noexcept;
    void noteOn(bool preserveLevel) noexcept;
    void noteOff() noexcept;

    // Advances envelope by numSamples and returns end level (also stores startLevel for block interpolation)
    float processBlock(const AdsrParams& params, double sampleRate, int numSamples, float& outStartLevel) noexcept;

    [[nodiscard]] Stage getStage() const noexcept { return stage_; }
    [[nodiscard]] bool isActive() const noexcept { return stage_ != Stage::Idle; }
    [[nodiscard]] float getCurrentLevel() const noexcept { return currentLevel_; }

    // Pure curve shaping helper shared with UI interactive curve display
    [[nodiscard]] static float shapeProgress(float t01, float curve) noexcept;

private:
    Stage stage_{Stage::Idle};
    float phase_{0.0f};
    float currentLevel_{0.0f};
    float stageStartLevel_{0.0f};
};

struct VoiceEnvelopeBank
{
    std::array<AdsrInstance, kNumOscillators> ampOscEnvs{};
    AdsrInstance ampMasterEnv{};
    std::array<AdsrInstance, kNumModEnvs> modEnvs{};

    void reset() noexcept;
    void noteOn(bool preserveLevel) noexcept;
    void noteOff() noexcept;

    [[nodiscard]] bool isVoiceFinished(AmpEnvMode mode,
                                       const std::array<bool, kNumOscillators>& oscBypassed) const noexcept;
};

/**
 * Dual-mode amplitude ADSR engine (Per-Osc vs Master) + 2 Mod/Filter ADSRs.
 */
class EnvelopeEngine
{
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    [[nodiscard]] double getSampleRate() const noexcept { return sampleRate_; }

private:
    double sampleRate_{48000.0};
};

} // namespace circular::dsp
