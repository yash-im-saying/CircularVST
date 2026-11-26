#pragma once

#include "../Core/Types.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <juce_core/juce_core.h>
#include <memory>
#include <string>
#include <vector>

namespace circular::dsp
{

/**
 * Immutable mipmapped wavetable asset. Built strictly off the audio thread
 * and shared lock-free with voices via atomic pointer/shared_ptr publication.
 */
struct MipmappedWavetable
{
    static constexpr int kNumMipLevels = 20;
    static constexpr std::array<int, kNumMipLevels> kMipHarmonicLimits{
        1024, 724, 512, 362, 256, 181, 128, 90, 64, 48, 36, 27, 21, 16, 12, 9, 6, 4, 2, 1};

    std::string name;
    std::string sourcePath;
    std::string sha256Hex;
    bool isFactory{true};
    int numFrames{1};

    // Layout: [frame][mipLevel][sample (with 4 wrap-around guard samples: kWavetableFrameSize + 4)]
    static constexpr int kPaddedFrameSize = kWavetableFrameSize + 4;
    std::vector<float> data;

    // Raw single-precision source frames (numFrames * kWavetableFrameSize) for self-contained DAW state serialization
    std::vector<float> rawFrames;

    [[nodiscard]] inline const float* getFrameMipPtr(int frameIdx, int mipLevel) const noexcept
    {
        const int f = std::clamp(frameIdx, 0, numFrames - 1);
        const int m = std::clamp(mipLevel, 0, kNumMipLevels - 1);
        const size_t offset = (static_cast<size_t>(f) * kNumMipLevels + static_cast<size_t>(m)) * kPaddedFrameSize;
        return data.data() + offset;
    }
};

/**
 * Manages curated factory wavetables and off-thread .wav wavetable import (2048-sample frames, <=256 frames)
 * with FFT mipmap pyramid generation for alias-free playback across 20 Hz..20 kHz.
 */
class WavetableBank
{
public:
    WavetableBank();

    [[nodiscard]] int getNumFactoryTables() const noexcept { return static_cast<int>(factoryTables_.size()); }
    [[nodiscard]] std::shared_ptr<const MipmappedWavetable> getFactoryTable(int index) const noexcept;
    [[nodiscard]] std::shared_ptr<const MipmappedWavetable> findTableByNameOrHash(const std::string& name,
                                                                                   const std::string& sha256) const noexcept;

    // Off-thread loaders (call only from message/background thread)
    [[nodiscard]] std::shared_ptr<const MipmappedWavetable> loadFromWavFile(const juce::File& wavFile,
                                                                            std::string* errorOut = nullptr) const;
    [[nodiscard]] std::shared_ptr<const MipmappedWavetable> buildFromRawFrames(const std::string& name,
                                                                               const std::vector<float>& monoSamples,
                                                                               int frameSize,
                                                                               bool isFactory,
                                                                               const std::string& sourcePath = {}) const;

    // Active per-oscillator slot publication (lock-free read on audio thread)
    void setSlotTable(int oscIndex, std::shared_ptr<const MipmappedWavetable> table) noexcept;
    [[nodiscard]] std::shared_ptr<const MipmappedWavetable> getSlotTable(int oscIndex) const noexcept;
    [[nodiscard]] const MipmappedWavetable* getSlotTableAudioSafe(int oscIndex) const noexcept;
    [[nodiscard]] const MipmappedWavetable* getBandLimitedSawTable() const noexcept { return bandLimitedSaw_.get(); }

private:
    void buildFactoryTables();

    std::shared_ptr<const MipmappedWavetable> bandLimitedSaw_;
    std::vector<std::shared_ptr<const MipmappedWavetable>> factoryTables_;
    std::array<std::shared_ptr<const MipmappedWavetable>, kNumOscillators> slotTables_;
    std::array<std::atomic<const MipmappedWavetable*>, kNumOscillators> audioSlotPtrs_{};
};

} // namespace circular::dsp
