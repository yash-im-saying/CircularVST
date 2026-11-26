#pragma once

#include "../Core/Types.h"
#include "WavetableBank.h"

#include <array>
#include <cstdint>

namespace circular::dsp
{

struct OscillatorParams
{
    OscWaveform waveform{OscWaveform::Saw};
    int octave{0};
    int semi{0};
    float fineCents{0.0f};
    float levelGain{1.0f};
    float pan{-0.0f}; // -1..+1
    float startPhase{0.0f};
    float shapePos{0.5f}; // PWM duty (SquarePWM) or Wavetable frame norm (Wavetable)
    float driftAmount{0.25f};
    bool bypass{false};
};

struct VoiceOscillatorState
{
    double phase{0.0};
    float smoothedGain{0.0f};
    float smoothedShape{0.5f};
    float driftRandomState{0.0f};
    uint32_t rngSeed{0x1234567u};

    void reset(float initialPhase, uint32_t seed) noexcept;
};

/**
 * Band-limited oscillator engine supporting PolyBLEP Saw/SquarePWM, PolyBLAMP Triangle,
 * Sine, and Mipmapped Cubic-Interpolated Wavetable synthesis with per-voice organic drift.
 */
class OscillatorEngine
{
public:
    void prepare(double sampleRate, int maxBlockSize) noexcept;
    void reset() noexcept;

    [[nodiscard]] double getSampleRate() const noexcept { return sampleRate_; }
    [[nodiscard]] int getMaxBlockSize() const noexcept { return maxBlockSize_; }

    /**
     * Renders one oscillator channel for a single voice into monoOut[0..numSamples-1],
     * returning false if the oscillator was zero-cost bypassed.
     */
    bool renderOscillator(VoiceOscillatorState& state,
                          const OscillatorParams& params,
                          const MipmappedWavetable* wavetable,
                          const MipmappedWavetable* bandLimitedSaw,
                          float voiceMidiNote,
                          float calPitchDriftNorm,
                          float calAgeNorm,
                          float voiceToleranceCents,
                          float* monoOut,
                          int numSamples) noexcept;

    // Pure sample helpers exposed for unit testing
    [[nodiscard]] static float polyBlep(double t, double dt) noexcept;
    [[nodiscard]] static float polyBlamp(double t, double dt) noexcept;

private:
    double sampleRate_{48000.0};
    double invSampleRate_{1.0 / 48000.0};
    int maxBlockSize_{512};
};

} // namespace circular::dsp
