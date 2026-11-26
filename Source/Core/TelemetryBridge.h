#pragma once

#include "Types.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace circular
{

/**
 * Lock-free SPSC-style atomic telemetry snapshot read by the UI timer at 30-60 FPS
 * and updated once per audio block with zero allocations or mutexes.
 */
struct TelemetrySnapshot
{
    uint8_t leadPad[64]{};
    std::atomic<uint64_t> activeVoiceMask{0};
    std::atomic<uint32_t> activeVoiceCount{0};
    std::atomic<uint32_t> sequenceCounter{0};

    std::atomic<float> masterPeakLeft{0.0f};
    std::atomic<float> masterPeakRight{0.0f};
    std::atomic<float> masterRmsLeft{0.0f};
    std::atomic<float> masterRmsRight{0.0f};

    std::array<std::atomic<float>, kNumOscillators> oscActivity{};
    std::array<std::atomic<float>, kTotalFilterSlotsPerVoice> filterActivity{};
    std::array<std::atomic<float>, kNumOscillators + 1 + kNumModEnvs> envActivity{};
    std::array<std::atomic<float>, kNumMasterLfos> lfoValues{};
    std::array<std::atomic<float>, kNumFxModules> fxActivity{};

    std::atomic<double> lastSampleRate{48000.0};
    std::atomic<int> lastBlockSize{0};
    std::atomic<uint32_t> voiceStealCount{0};

    void reset() noexcept
    {
        activeVoiceMask.store(0, std::memory_order_relaxed);
        activeVoiceCount.store(0, std::memory_order_relaxed);
        masterPeakLeft.store(0.0f, std::memory_order_relaxed);
        masterPeakRight.store(0.0f, std::memory_order_relaxed);
        masterRmsLeft.store(0.0f, std::memory_order_relaxed);
        masterRmsRight.store(0.0f, std::memory_order_relaxed);
        for (auto& a : oscActivity) a.store(0.0f, std::memory_order_relaxed);
        for (auto& a : filterActivity) a.store(0.0f, std::memory_order_relaxed);
        for (auto& a : envActivity) a.store(0.0f, std::memory_order_relaxed);
        for (auto& a : lfoValues) a.store(0.0f, std::memory_order_relaxed);
        for (auto& a : fxActivity) a.store(0.0f, std::memory_order_relaxed);
    }
};

} // namespace circular
