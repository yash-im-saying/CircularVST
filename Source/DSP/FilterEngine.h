#pragma once

#include "../Core/Types.h"

#include <array>
#include <juce_dsp/juce_dsp.h>
#include <vector>

namespace circular::dsp
{

struct FilterSlotParams
{
    bool bypass{false};
    FilterTopology topology{FilterTopology::Lowpass24Ladder};
    float cutoffHz{3200.0f};
    float resonance{0.22f};
    float drive{0.12f};
    float keyTrack{0.35f};
    float envAmt{0.35f};
    float mix{1.0f};
};

struct VoiceFilterSlotState
{
    static constexpr int kMaxCombSamples = 4096;

    // TPT / ZDF SVF 12dB & 24dB states
    float ic1eq{0.0f};
    float ic2eq{0.0f};
    float ic3eq{0.0f};
    float ic4eq{0.0f};

    // 4-pole analog transistor/diode ladder state + 2x oversampling state
    std::array<float, 4> ladderS{};
    float osPrevInput{0.0f};
    float osDownState{0.0f};

    // 3-band Formant / Vowel parallel SVF states
    std::array<float, 3> fmtIc1{};
    std::array<float, 3> fmtIc2{};

    // Comb cursor & damping state (storage owned in FilterEngine::combPool_ to keep stack tiny)
    int combWriteIdx{0};
    float combDampState{0.0f};

    void reset() noexcept;
};

/**
 * Topology-specific 6-slot per-voice FilterEngine:
 * - ZDF TPT State-Variable Filters (LP12, HP12, HP24, BP12, Notch, Peak, Allpass)
 * - 4-Pole Nonlinear Analog Ladder (LP24) with selective 2x oversampling under drive/high Q
 * - Interpolated Feedback Comb with warm damping
 * - 3-Band Parallel Formant/Vowel Bank (A-E-I-O-U morph)
 * - 4-Lane SIMDRegister<float> parallel voice block processing for SVF & Ladder topologies
 */
class FilterEngine
{
public:
    FilterEngine();

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    [[nodiscard]] double getSampleRate() const noexcept { return sampleRate_; }

    // Single-voice slot processing (combPoolSlotIdx = voiceIdx * kTotalFilterSlotsPerVoice + slotIdx)
    void processSingleVoiceSlot(VoiceFilterSlotState& state,
                                const FilterSlotParams& params,
                                float effectiveCutoffHz,
                                float* audio,
                                int numSamples,
                                int combPoolSlotIdx = 0) noexcept;

    // 4-voice SIMD parallel ZDF SVF / 24dB Ladder processing across 4 active lanes simultaneously
    void processFourVoicesSIMD(std::array<VoiceFilterSlotState*, 4> states,
                               const FilterSlotParams& params,
                               const std::array<float, 4>& cutoffsHz,
                               std::array<float*, 4> buffers,
                               int numSamples,
                               const std::array<int, 4>& combPoolSlotIndices = {0, 1, 2, 3}) noexcept;

    // Analytical magnitude response [0..+inf] at probeFreqHz for UI response graphs & DSP unit verification
    [[nodiscard]] static float evaluateMagnitudeResponse(FilterTopology topology,
                                                         float cutoffHz,
                                                         float resonance,
                                                         float mix,
                                                         double sampleRate,
                                                         double probeFreqHz) noexcept;

private:
    double sampleRate_{48000.0};
    int maxBlockSize_{512};
    std::vector<float> combPool_;
};

} // namespace circular::dsp
