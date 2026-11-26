#pragma once

#include "../Core/Types.h"
#include "../DSP/EnvelopeEngine.h"
#include "../DSP/FilterEngine.h"
#include "../DSP/ModulationEngine.h"
#include "../DSP/OscillatorEngine.h"

#include <array>
#include <cstdint>

namespace circular::engine
{

struct VoiceState
{
    bool active{false};
    bool releasing{false};
    bool sustained{false};
    bool justRetriggered{false};

    int midiNote{60};
    float velocity{0.0f};
    float currentPitchMidi{60.0f};
    float targetPitchMidi{60.0f};

    float lastPeakEnv{0.0f};
    float lastSampleL{0.0f};
    float lastSampleR{0.0f};
    float feedbackDelayZ1{0.0f};
    uint64_t triggerAge{0};

    // Per-voice deterministic hardware tolerances (calibrated via Naked View trimpots)
    float tolerancePitchCents{0.0f};
    float tolerancePan{0.0f};
    float toleranceFilterRatio{0.0f};

    std::array<dsp::VoiceOscillatorState, kNumOscillators> oscStates{};
    dsp::VoiceEnvelopeBank envelopes{};
    std::array<dsp::VoiceFilterSlotState, kTotalFilterSlotsPerVoice> filterStates{};
    std::array<dsp::LfoInstanceState, kNumMasterLfos> voiceLfoStates{};
};

struct GhostDeclickTail
{
    bool active{false};
    float sampleL{0.0f};
    float sampleR{0.0f};
};

/**
 * Polyphonic / Mono / Legato voice allocator with zero-cost idle gating,
 * deterministic note priority (Last/Low/High), CC64 sustain, pitch glide, and click-free stealing.
 */
class VoiceManager
{
public:
    VoiceManager();

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    void setMaxVoices(int voices) noexcept;
    void setPlayMode(PlayMode mode) noexcept;
    void setNotePriority(NotePriority priority) noexcept;
    void setGlideMs(float glideMs) noexcept;
    void setPitchBendSemitones(float bendSemis) noexcept { pitchBendSemitones_ = bendSemis; }

    void noteOn(int midiNote, float velocity, const std::array<float, kNumOscillators>& startPhases) noexcept;
    void noteOff(int midiNote) noexcept;
    void setSustainPedal(bool down) noexcept;
    void allNotesOff() noexcept;

    // Updates pitch glide and retires active voices whose Amp Envelopes reached Idle
    void advanceVoiceControls(int numSamples,
                              AmpEnvMode envMode,
                              const std::array<bool, kNumOscillators>& oscBypassed) noexcept;

    // Standalone envelope advancement helper for headless VoiceManager tests
    void advanceEnvelopesAndControlsForTest(int numSamples, const dsp::AdsrParams& params) noexcept;

    // De-click ghost tail rendering (2.5 ms exponential fade when a voice is stolen/retriggered)
    void renderGhostTails(float* leftOut, float* rightOut, int numSamples) noexcept;
    void pushGhostTail(float sampleL, float sampleR) noexcept;
    [[nodiscard]] bool hasAnyGhostTails() const noexcept
    {
        for (const auto& gt : ghostTails_)
            if (gt.active) return true;
        return false;
    }

    [[nodiscard]] int getMaxVoices() const noexcept { return maxVoices_; }
    [[nodiscard]] PlayMode getPlayMode() const noexcept { return playMode_; }
    [[nodiscard]] int getActiveVoiceCount() const noexcept { return activeCount_; }
    [[nodiscard]] uint64_t getActiveVoiceMask() const noexcept { return activeMask_; }
    [[nodiscard]] uint32_t getStealCount() const noexcept { return stealCount_; }
    [[nodiscard]] float getPitchBendSemitones() const noexcept { return pitchBendSemitones_; }

    [[nodiscard]] const int* getActiveVoiceIndices() const noexcept { return activeIndices_.data(); }
    [[nodiscard]] VoiceState& getVoice(int index) noexcept { return voices_[static_cast<size_t>(index)]; }
    [[nodiscard]] const VoiceState& getVoice(int index) const noexcept { return voices_[static_cast<size_t>(index)]; }

private:
    struct HeldNote
    {
        int midiNote{60};
        float velocity{0.0f};
    };

    void rebuildActiveList() noexcept;
    int findStealCandidate() const noexcept;
    int selectMonoPriorityIndex() const noexcept;
    void initDeterministicVoiceTolerances() noexcept;

    double sampleRate_{48000.0};
    int maxVoices_{kDefaultVoices};
    PlayMode playMode_{PlayMode::Poly};
    NotePriority notePriority_{NotePriority::Last};
    float glideMs_{0.0f};
    float pitchBendSemitones_{0.0f};
    bool sustainPedalDown_{false};

    uint64_t monotonicAge_{0};
    uint32_t stealCount_{0};

    std::array<VoiceState, kMaxVoices> voices_{};
    std::array<int, kMaxVoices> activeIndices_{};
    int activeCount_{0};
    uint64_t activeMask_{0};

    std::array<HeldNote, 64> heldNotes_{};
    int heldCount_{0};

    static constexpr int kMaxGhostTails = 8;
    std::array<GhostDeclickTail, kMaxGhostTails> ghostTails_{};
    int nextGhostTailSlot_{0};
};

} // namespace circular::engine
