#pragma once

#include "../Core/Types.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <vector>

namespace circular::dsp
{

struct LfoParams
{
    LfoShape shape{LfoShape::Sine};
    float rateHz{1.0f};
    int syncDiv{6};
    bool syncOn{false};
    float startPhase{0.0f};
    float fadeMs{0.0f};
    bool bipolar{true};
    bool retrigger{false};
    bool polyMode{false};
};

struct LfoInstanceState
{
    double phase{0.0};
    float fadeGain{1.0f};
    float sampleAndHold{0.0f};
    float prevRand{0.0f};
    float nextRand{0.0f};
    uint32_t rngSeed{0x13572468u};

    void reset(float initialPhase, float fadeMs, uint32_t seed) noexcept;
};

struct ModRoute
{
    uint32_t id{0};
    ModSource source{ModSource::None};
    ModDest dest{ModDest::None};
    float depth{0.0f};
    bool bipolar{true};
    bool enabled{true};
};

struct ModRouteTable
{
    uint64_t version{1};
    std::array<ModRoute, kMaxMatrixRoutes> routes{};
    int count{0};
    std::array<InputInheritanceState, kNumModDests> destStates{};

    ModRouteTable() noexcept
    {
        destStates.fill(InputInheritanceState::InheritDefault);
    }
};

struct VoiceModInputs
{
    float modEnv1{0.0f};
    float modEnv2{0.0f};
    float ampEnv1{0.0f};
    float ampEnv2{0.0f};
    float ampEnv3{0.0f};
    float ampMasterEnv{0.0f};
    float velocity{0.0f};
    float keyTrack{0.0f};
    const std::array<float, kNumMasterLfos>* voiceLfoValues{nullptr};
};

/**
 * Unified modulation engine shared identically by Tab 2 Mod Matrix and Tab 3 Patchbay.
 * Implements 4 Master/Per-Voice LFOs (7 shapes, tempo sync, fade-in, retrigger, polarity),
 * smoothed MIDI controllers (CC1 ModWheel, Aftertouch, PitchBend), and RCU lock-free route evaluation.
 */
class ModulationEngine
{
public:
    struct AudioReaderGuard
    {
        explicit AudioReaderGuard(const ModulationEngine& eng) noexcept : engine(eng)
        {
            engine.audioReaders_.fetch_add(1, std::memory_order_acq_rel);
        }
        ~AudioReaderGuard() noexcept
        {
            engine.audioReaders_.fetch_sub(1, std::memory_order_release);
        }
        AudioReaderGuard(const AudioReaderGuard&) = delete;
        AudioReaderGuard& operator=(const AudioReaderGuard&) = delete;
        const ModulationEngine& engine;
    };

    ModulationEngine();
    ~ModulationEngine();

    ModulationEngine(const ModulationEngine&) = delete;
    ModulationEngine& operator=(const ModulationEngine&) = delete;

    void prepare(double sampleRate, int maxBlockSize) noexcept;
    void reset() noexcept;

    // Off-thread atomic route swap (called strictly outside processBlock)
    void setRouteTable(const std::vector<ModRoute>& routes,
                       const std::array<InputInheritanceState, kNumModDests>& destStates);

    // MIDI expression updates (audio thread)
    void setModWheel(float normalized01) noexcept;
    void setAftertouch(float normalized01) noexcept;
    void setPitchBend(float normalizedNeg1To1) noexcept;

    // Retriggers any Master LFO configured with retrigger == true
    void triggerMasterLfos(const std::array<LfoParams, kNumMasterLfos>& lfoParams) noexcept;

    // Advances MIDI smoothing & Master LFOs once per control sub-block (kControlBlockSize)
    void advanceControlBlock(int numSamples,
                             const std::array<LfoParams, kNumMasterLfos>& lfoParams,
                             double hostBpm) noexcept;

    // Evaluates a single LFO instance across numSamples (usable both for Master & Per-Voice LFOs)
    [[nodiscard]] static float stepLfoBlock(LfoInstanceState& state,
                                            const LfoParams& params,
                                            double sampleRate,
                                            double hostBpm,
                                            float rateModOctaves,
                                            int numSamples) noexcept;

    // Computes summed modulation deltas [-inf..+inf] per ModDest for a single voice
    void computeVoiceModDeltas(const VoiceModInputs& inputs,
                               const std::array<LfoParams, kNumMasterLfos>& lfoParams,
                               std::array<float, kNumModDests>& outDeltas) const noexcept;

    // Computes master-rate FX & gain modulation offsets
    void computeFxModOffsets(FxModOffsets& outFx) const noexcept;

    // True when Filter slot's CV Env normal (ModEnv1 * env_amt) is active (InheritDefault)
    [[nodiscard]] bool isFilterEnvNormalInherited(int flatFilterSlotIdx) const noexcept;

    // Snapshot inspection helpers
    [[nodiscard]] double getSampleRate() const noexcept { return sampleRate_; }
    [[nodiscard]] std::array<float, kNumMasterLfos> getMasterLfoValues() const noexcept { return masterLfoValues_; }
    [[nodiscard]] std::array<float, kNumMasterLfos> getMasterLfoRateModOctaves() const noexcept;
    [[nodiscard]] float getSmoothedModWheel() const noexcept { return smoothedModWheel_; }
    [[nodiscard]] float getSmoothedAftertouch() const noexcept { return smoothedAftertouch_; }
    [[nodiscard]] uint64_t getTableVersion() const noexcept
    {
        return activeTable_.load(std::memory_order_acquire)->version;
    }
    [[nodiscard]] int getActiveRouteCount() const noexcept
    {
        return activeTable_.load(std::memory_order_acquire)->count;
    }

    [[nodiscard]] static double syncDivToBeats(int syncDivIdx) noexcept;
    [[nodiscard]] static float modDestScale(ModDest dest) noexcept;

private:
    double sampleRate_{48000.0};
    int maxBlockSize_{512};

    std::array<LfoInstanceState, kNumMasterLfos> masterLfos_{};
    std::array<float, kNumMasterLfos> masterLfoValues_{};

    float targetModWheel_{0.0f};
    float smoothedModWheel_{0.0f};
    float targetAftertouch_{0.0f};
    float smoothedAftertouch_{0.0f};
    float targetPitchBend_{0.0f};
    float smoothedPitchBend_{0.0f};

    ModRouteTable defaultTable_{};
    std::atomic<const ModRouteTable*> activeTable_{&defaultTable_};
    mutable std::atomic<uint32_t> audioReaders_{0};
    std::mutex writerMutex_;
    std::vector<ModRouteTable*> retiredTables_;
    uint64_t nextVersion_{1};
};

} // namespace circular::dsp
