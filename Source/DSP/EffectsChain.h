#pragma once

#include "../Core/Types.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <juce_audio_basics/juce_audio_basics.h>
#include <mutex>
#include <nlohmann/json.hpp>
#include <vector>

namespace circular::dsp
{

struct FxChainParams
{
    // EQ
    bool eqBypass{true};
    float eqMix{1.0f};
    float eqHpHz{32.0f};
    float eqLpHz{18000.0f};
    float eqLowDb{0.0f};
    float eqMidHz{900.0f};
    float eqMidDb{0.0f};
    float eqHighDb{0.0f};

    // Crunch
    bool crunchBypass{true};
    float crunchMix{0.45f};
    float crunchGrit{0.35f};
    float crunchBias{0.25f};
    float crunchTone{0.55f};

    // Delay
    bool delayBypass{true};
    float delayMix{0.28f};
    float delayTimeMs{380.0f};
    int delaySyncDiv{5};
    bool delaySyncOn{true};
    float delayFeedback{0.42f};
    float delayDarkHz{3200.0f};
    float delayMod{0.22f};
    float delayWidth{0.75f};

    // Reverb
    bool reverbBypass{true};
    float reverbMix{0.32f};
    ReverbSpace reverbSpace{ReverbSpace::Hall};
    float reverbPredelayMs{24.0f};
    float reverbDecaySec{3.8f};
    float reverbDampHz{3800.0f};
    float reverbWidth{0.85f};

    // Distortion
    bool distBypass{true};
    float distMix{0.50f};
    DistortionMode distMode{DistortionMode::TubeTriode};
    float distDrive{0.40f};
    float distPreTilt{0.0f};
    float distPostTone{0.60f};

    // Vintage VHS / Tape Lo-Fi
    bool vhsBypass{true};
    float vhsMix{0.65f};
    float vhsWow{0.28f};
    float vhsFlutter{0.20f};
    float vhsSat{0.35f};
    float vhsNoise{0.14f};
    float vhsDropout{0.10f};
    float vhsSoftness{0.42f};

    // Chorus
    bool chorusBypass{true};
    float chorusMix{0.45f};
    float chorusRateHz{0.42f};
    float chorusDepth{0.48f};
    float chorusFeedback{0.18f};
    int chorusVoices{4};
    float chorusWidth{0.85f};

    // Signature Bitrate & Sample-Rate Degradation
    bool bitcrushBypass{true};
    float bitcrushMix{0.55f};
    float bitcrushBits{12.0f};
    float bitcrushSampleRateHz{18000.0f};
    float bitcrushPreWarmHz{6500.0f};
    float bitcrushPostWarmHz{4200.0f};
    float bitcrushDither{0.25f};
};

/**
 * Reorderable 8-module global stereo effects chain + final bus headroom limiter.
 * Zero allocations or locks in process(); lock-free atomic FX rack order swapping.
 */
class EffectsChain
{
public:
    static constexpr int kFdnOrder = 8;

    EffectsChain();
    ~EffectsChain() = default;

    EffectsChain(const EffectsChain&) = delete;
    EffectsChain& operator=(const EffectsChain&) = delete;

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    void process(juce::AudioBuffer<float>& stereoBuffer,
                 const FxChainParams& params,
                 double hostBpm,
                 const FxModOffsets& modOffsets,
                 std::array<float, kNumFxModules>* outModuleActivity = nullptr) noexcept;

    void process(juce::AudioBuffer<float>& stereoBuffer,
                 const FxModOffsets& modOffsets = FxModOffsets{}) noexcept;

    // Lock-free FX slot reorder (UI / PresetManager -> Audio thread)
    bool setOrder(const std::array<FxType, kNumFxModules>& order);
    [[nodiscard]] std::array<FxType, kNumFxModules> getOrder() const noexcept;
    void resetOrderToDefault();

    [[nodiscard]] nlohmann::json orderToJson() const;
    bool orderFromJson(const nlohmann::json& j);

    // Analytical EQ curve evaluation for UI response overlay
    [[nodiscard]] static float evaluateEqMagnitudeResponse(const FxChainParams& params,
                                                           double sampleRate,
                                                           double freqHz) noexcept;

    [[nodiscard]] double getSampleRate() const noexcept { return sampleRate_; }

private:
    struct BiquadState
    {
        float z1{0.0f};
        float z2{0.0f};
        void reset() noexcept { z1 = z2 = 0.0f; }
    };

    struct BiquadCoeffs
    {
        float b0{1.0f}, b1{0.0f}, b2{0.0f}, a1{0.0f}, a2{0.0f};
    };

    void runEq(float* left, float* right, int numSamples, const FxChainParams& p, float& activity) noexcept;
    void runCrunch(float* left, float* right, int numSamples, const FxChainParams& p, float& activity) noexcept;
    void runDelay(float* left, float* right, int numSamples, const FxChainParams& p, double hostBpm, const FxModOffsets& mod, float& activity) noexcept;
    void runReverb(float* left, float* right, int numSamples, const FxChainParams& p, const FxModOffsets& mod, float& activity) noexcept;
    void runDistortion(float* left, float* right, int numSamples, const FxChainParams& p, const FxModOffsets& mod, float& activity) noexcept;
    void runVhs(float* left, float* right, int numSamples, const FxChainParams& p, const FxModOffsets& mod, float& activity) noexcept;
    void runChorus(float* left, float* right, int numSamples, const FxChainParams& p, const FxModOffsets& mod, float& activity) noexcept;
    void runBitCrusher(float* left, float* right, int numSamples, const FxChainParams& p, const FxModOffsets& mod, float& activity) noexcept;
    void runMasterLimiter(float* left, float* right, int numSamples) noexcept;

    double sampleRate_{48000.0};
    int maxBlockSize_{512};

    // Double-buffered lock-free FX order packing all 8 indices into atomic uint64_t
    std::atomic<uint64_t> packedOrder_{0};
    mutable std::mutex orderMutex_;

    // Preallocated scratch buffers (sized in prepare())
    std::vector<float> dryScratchL_;
    std::vector<float> dryScratchR_;

    // 1. EQ states (5 cascaded biquads per channel: HP, LP, LowShelf, MidBell, HighShelf)
    std::array<std::array<BiquadState, 2>, 5> eqStates_{};

    // 2. Crunch states (DC blocker + post-tone 1-pole)
    std::array<float, 2> crunchDcX_{};
    std::array<float, 2> crunchDcY_{};
    std::array<float, 2> crunchToneState_{};

    // 3. Stereo BBD/Tape Delay circular buffers
    std::vector<float> delayBufL_;
    std::vector<float> delayBufR_;
    int delayBufLen_{131072};
    int delayWriteIdx_{0};
    float smoothedDelaySamples_{18000.0f};
    std::array<float, 2> delayDarkState_{};
    double delayModPhase_{0.0};

    // 4. 8-Channel Hadamard FDN Reverb + Pre-Delay
    std::vector<float> revPredelayL_;
    std::vector<float> revPredelayR_;
    int revPredelayLen_{48000};
    int revPredelayWriteIdx_{0};
    std::array<std::vector<float>, kFdnOrder> fdnLines_{};
    std::array<int, kFdnOrder> fdnLineLens_{};
    std::array<int, kFdnOrder> fdnWriteIdx_{};
    std::array<float, kFdnOrder> fdnDampState_{};
    std::array<float, 2> revDcX_{};
    std::array<float, 2> revDcY_{};
    double fdnModPhase_{0.0};

    // 5. Distortion states (Pre-tilt, 2x oversampler prev, Post-tone, DC blocker)
    std::array<float, 2> distTiltState_{};
    std::array<float, 2> distPrevIn_{};
    std::array<float, 2> distPostState_{};
    std::array<float, 2> distDcX_{};
    std::array<float, 2> distDcY_{};

    // 6. Vintage VHS / Tape Lo-Fi states
    std::array<std::vector<float>, 2> vhsDelayBufs_{};
    int vhsDelayLen_{4096};
    int vhsWriteIdx_{0};
    double vhsWowPhase_{0.0};
    double vhsFlutterPhase_{0.27};
    float vhsNoisePink_{0.0f};
    float vhsDropoutEnv_{1.0f};
    float vhsDropoutTimer_{0.0f};
    uint32_t vhsRng_{0x517CC1B7u};
    std::array<float, 2> vhsSoftState_{};
    std::array<float, 2> vhsDcX_{};
    std::array<float, 2> vhsDcY_{};

    // 7. Chorus BBD lines
    std::array<std::vector<float>, 2> chorusBufs_{};
    int chorusBufLen_{8192};
    int chorusWriteIdx_{0};
    double chorusPhase_{0.0};
    std::array<float, 2> chorusFbState_{};

    // 8. Signature BitCrusher / Sample-Rate Degrader
    std::array<BiquadState, 2> bitPreFilter_{};
    std::array<BiquadState, 2> bitPostFilter_{};
    std::array<float, 2> bitHoldSample_{};
    std::array<float, 2> bitPrevHoldSample_{};
    double bitSrPhase_{0.0};
    uint32_t bitDitherRng_{0x9E3779B9u};

    // Master Limiter envelope & crossfade transition
    float limiterEnv_{0.0f};
};

} // namespace circular::dsp
