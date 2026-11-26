#include "WavetableBank.h"

#include <algorithm>
#include <cmath>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_cryptography/juce_cryptography.h>
#include <juce_dsp/juce_dsp.h>

namespace circular::dsp
{

namespace
{

constexpr float kTwoPi = 6.28318530717958647692f;
constexpr int kFftOrder = 11; // 2^11 = 2048

std::string computeSha256Hex(const float* samples, size_t count)
{
    juce::SHA256 hasher(samples, count * sizeof(float));
    return hasher.toHexString().toStdString();
}

void buildMipmapsForFrame(const float* frameSamples,
                          float* dstMipBase,
                          juce::dsp::FFT& fft,
                          std::vector<float>& fftWorkspace)
{
    // Forward real FFT: fftWorkspace has size 2 * kWavetableFrameSize
    std::fill(fftWorkspace.begin(), fftWorkspace.end(), 0.0f);
    std::copy_n(frameSamples, kWavetableFrameSize, fftWorkspace.data());
    fft.performRealOnlyForwardTransform(fftWorkspace.data(), true);

    // Zero DC bin (real[0], imag[0] / Nyquist real[kWavetableFrameSize])
    fftWorkspace[0] = 0.0f;
    fftWorkspace[1] = 0.0f;

    constexpr int kMaxBins = kWavetableFrameSize / 2;
    std::vector<float> filtered(fftWorkspace.size(), 0.0f);

    for (int mip = 0; mip < MipmappedWavetable::kNumMipLevels; ++mip)
    {
        const int maxHarmonic = MipmappedWavetable::kMipHarmonicLimits[static_cast<size_t>(mip)];
        std::fill(filtered.begin(), filtered.end(), 0.0f);

        // JUCE realOnlyForwardTransform packs complex bins [0..N/2] as interleaved (re, im)
        const int binLimit = std::min(maxHarmonic, kMaxBins - 1);
        for (int bin = 1; bin <= binLimit; ++bin)
        {
            float taper = 1.0f;
            if (bin > binLimit - 2 && binLimit > 6)
                taper = 0.5f * static_cast<float>(binLimit - bin + 1) / 2.0f;
            filtered[static_cast<size_t>(bin) * 2] = fftWorkspace[static_cast<size_t>(bin) * 2] * taper;
            filtered[static_cast<size_t>(bin) * 2 + 1] = fftWorkspace[static_cast<size_t>(bin) * 2 + 1] * taper;
        }

        fft.performRealOnlyInverseTransform(filtered.data());

        float* out = dstMipBase + static_cast<size_t>(mip) * MipmappedWavetable::kPaddedFrameSize;
        // Guard sample [-1] wrapped at index 0, samples [0..2047] at [1..2048], and [+1,+2,+3] wrapped at [2049..2051]
        // Wait: using index [0..2047] directly + [2048..2051] wrapping [0,1,2,3] keeps phase indexing simple!
        for (int i = 0; i < kWavetableFrameSize; ++i)
            out[i] = filtered[static_cast<size_t>(i)];

        // Normalize frame peak gently if mip level 0 exceeds 1.0 slightly
        out[kWavetableFrameSize] = out[0];
        out[kWavetableFrameSize + 1] = out[1];
        out[kWavetableFrameSize + 2] = out[2];
        out[kWavetableFrameSize + 3] = out[3];
    }
}

void addHarmonic(std::vector<float>& dst, int harmonic, float amp, float phaseOffset = 0.0f)
{
    for (int i = 0; i < kWavetableFrameSize; ++i)
    {
        const float p = (static_cast<float>(i) / static_cast<float>(kWavetableFrameSize)) * kTwoPi;
        dst[static_cast<size_t>(i)] += amp * std::sin(p * static_cast<float>(harmonic) + phaseOffset);
    }
}

void normalizeFrames(std::vector<float>& frames, int numFrames)
{
    for (int f = 0; f < numFrames; ++f)
    {
        float* ptr = frames.data() + static_cast<size_t>(f) * kWavetableFrameSize;
        float peak = 0.0f;
        for (int i = 0; i < kWavetableFrameSize; ++i)
            peak = std::max(peak, std::abs(ptr[i]));
        if (peak > 1.0e-5f)
        {
            const float inv = 0.96f / peak;
            for (int i = 0; i < kWavetableFrameSize; ++i)
                ptr[i] *= inv;
        }
    }
}

} // namespace

WavetableBank::WavetableBank()
{
    buildFactoryTables();
    for (int i = 0; i < kNumOscillators; ++i)
        setSlotTable(i, factoryTables_.front());
}

std::shared_ptr<const MipmappedWavetable> WavetableBank::getFactoryTable(int index) const noexcept
{
    if (factoryTables_.empty())
        return {};
    const int clamped = std::clamp(index, 0, static_cast<int>(factoryTables_.size()) - 1);
    return factoryTables_[static_cast<size_t>(clamped)];
}

std::shared_ptr<const MipmappedWavetable> WavetableBank::findTableByNameOrHash(const std::string& name,
                                                                               const std::string& sha256) const noexcept
{
    if (!sha256.empty())
    {
        for (const auto& t : factoryTables_)
        {
            if (t->sha256Hex == sha256)
                return t;
        }
    }
    for (const auto& t : factoryTables_)
    {
        if (t->name == name)
            return t;
    }
    return {};
}

std::shared_ptr<const MipmappedWavetable> WavetableBank::buildFromRawFrames(const std::string& name,
                                                                            const std::vector<float>& monoSamples,
                                                                            int frameSize,
                                                                            bool isFactory,
                                                                            const std::string& sourcePath) const
{
    if (frameSize <= 0 || monoSamples.empty())
        return {};

    int numFrames = std::clamp(static_cast<int>(monoSamples.size()) / frameSize, 1, kMaxWavetableFrames);
    auto table = std::make_shared<MipmappedWavetable>();
    table->name = name;
    table->sourcePath = sourcePath;
    table->isFactory = isFactory;
    table->numFrames = numFrames;
    table->rawFrames.resize(static_cast<size_t>(numFrames) * kWavetableFrameSize, 0.0f);

    // Resample each input frame to canonical 2048 samples if input frameSize != 2048
    for (int f = 0; f < numFrames; ++f)
    {
        const float* src = monoSamples.data() + static_cast<size_t>(f) * static_cast<size_t>(frameSize);
        float* dst = table->rawFrames.data() + static_cast<size_t>(f) * kWavetableFrameSize;

        if (frameSize == kWavetableFrameSize)
        {
            std::copy_n(src, kWavetableFrameSize, dst);
        }
        else
        {
            for (int i = 0; i < kWavetableFrameSize; ++i)
            {
                const double pos = (static_cast<double>(i) / static_cast<double>(kWavetableFrameSize)) * static_cast<double>(frameSize);
                const int idx0 = static_cast<int>(pos) % frameSize;
                const int idx1 = (idx0 + 1) % frameSize;
                const float frac = static_cast<float>(pos - std::floor(pos));
                dst[i] = src[idx0] + frac * (src[idx1] - src[idx0]);
            }
        }
    }

    table->sha256Hex = computeSha256Hex(table->rawFrames.data(), table->rawFrames.size());
    table->data.resize(static_cast<size_t>(numFrames) * MipmappedWavetable::kNumMipLevels * MipmappedWavetable::kPaddedFrameSize, 0.0f);

    juce::dsp::FFT fft(kFftOrder);
    std::vector<float> workspace(static_cast<size_t>(kWavetableFrameSize) * 2, 0.0f);
    for (int f = 0; f < numFrames; ++f)
    {
        const float* srcFrame = table->rawFrames.data() + static_cast<size_t>(f) * kWavetableFrameSize;
        float* dstMipBase = table->data.data() + static_cast<size_t>(f) * MipmappedWavetable::kNumMipLevels * MipmappedWavetable::kPaddedFrameSize;
        buildMipmapsForFrame(srcFrame, dstMipBase, fft, workspace);
    }

    return table;
}

std::shared_ptr<const MipmappedWavetable> WavetableBank::loadFromWavFile(const juce::File& wavFile,
                                                                         std::string* errorOut) const
{
    if (!wavFile.existsAsFile())
    {
        if (errorOut) *errorOut = "Wavetable file does not exist.";
        return {};
    }

    juce::AudioFormatManager mgr;
    mgr.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(mgr.createReaderFor(wavFile));
    if (reader == nullptr || reader->lengthInSamples <= 0)
    {
        if (errorOut) *errorOut = "Unsupported or empty audio file.";
        return {};
    }

    const int64_t totalSamples = std::min<int64_t>(reader->lengthInSamples,
                                                   static_cast<int64_t>(kMaxWavetableFrames) * kWavetableFrameSize);
    juce::AudioBuffer<float> buf(static_cast<int>(reader->numChannels), static_cast<int>(totalSamples));
    if (!reader->read(&buf, 0, static_cast<int>(totalSamples), 0, true, false))
    {
        if (errorOut) *errorOut = "Failed to decode audio samples.";
        return {};
    }

    std::vector<float> mono(static_cast<size_t>(totalSamples), 0.0f);
    const float invCh = 1.0f / static_cast<float>(std::max(1, buf.getNumChannels()));
    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
    {
        const float* src = buf.getReadPointer(ch);
        for (int i = 0; i < static_cast<int>(totalSamples); ++i)
            mono[static_cast<size_t>(i)] += src[i] * invCh;
    }

    // Standard Serum/Vital wavetable convention: 2048 samples per frame if multiple of 2048, else single-cycle
    int frameSize = kWavetableFrameSize;
    if (totalSamples < kWavetableFrameSize)
        frameSize = static_cast<int>(totalSamples);

    return buildFromRawFrames(
        wavFile.getFileNameWithoutExtension().toStdString(),
        mono,
        frameSize,
        false,
        wavFile.getFullPathName().toStdString());
}

void WavetableBank::setSlotTable(int oscIndex, std::shared_ptr<const MipmappedWavetable> table) noexcept
{
    if (oscIndex < 0 || oscIndex >= kNumOscillators)
        return;
    slotTables_[static_cast<size_t>(oscIndex)] = table;
    audioSlotPtrs_[static_cast<size_t>(oscIndex)].store(table.get(), std::memory_order_release);
}

std::shared_ptr<const MipmappedWavetable> WavetableBank::getSlotTable(int oscIndex) const noexcept
{
    if (oscIndex < 0 || oscIndex >= kNumOscillators)
        return {};
    return slotTables_[static_cast<size_t>(oscIndex)];
}

const MipmappedWavetable* WavetableBank::getSlotTableAudioSafe(int oscIndex) const noexcept
{
    if (oscIndex < 0 || oscIndex >= kNumOscillators)
        return nullptr;
    return audioSlotPtrs_[static_cast<size_t>(oscIndex)].load(std::memory_order_acquire);
}

void WavetableBank::buildFactoryTables()
{
    // Canonical exact band-limited Sawtooth used by OscillatorEngine Saw & SquarePWM (Saw(p) - Saw(p - pw))
    {
        std::vector<float> sawSamples(kWavetableFrameSize, 0.0f);
        for (int h = 1; h <= 1020; ++h)
            addHarmonic(sawSamples, h, -0.63661977f / static_cast<float>(h)); // -2/pi * sin(k*2pi*p)/k -> exact unit-peak saw
        bandLimitedSaw_ = buildFromRawFrames("Internal_BL_Saw", sawSamples, kWavetableFrameSize, true);
    }

    constexpr int kFrames = 32;
    auto makeMorph = [&](const std::string& name, auto&& fillFrame)
    {
        std::vector<float> samples(static_cast<size_t>(kFrames) * kWavetableFrameSize, 0.0f);
        for (int f = 0; f < kFrames; ++f)
        {
            const float t = static_cast<float>(f) / static_cast<float>(kFrames - 1);
            std::vector<float> frame(kWavetableFrameSize, 0.0f);
            fillFrame(frame, t);
            std::copy_n(frame.data(), kWavetableFrameSize, samples.data() + static_cast<size_t>(f) * kWavetableFrameSize);
        }
        normalizeFrames(samples, kFrames);
        factoryTables_.push_back(buildFromRawFrames(name, samples, kWavetableFrameSize, true));
    };

    // 1. Glass Harmonics (signature dark ambient bell/key wavetable)
    makeMorph("Glass Harmonics", [](std::vector<float>& frame, float t) {
        addHarmonic(frame, 1, 1.0f);
        addHarmonic(frame, 2, 0.35f * t, 0.4f);
        addHarmonic(frame, 3, 0.45f * (0.2f + 0.8f * t), 1.1f);
        addHarmonic(frame, 5, 0.30f * t * t, 0.7f);
        addHarmonic(frame, 7, 0.22f * t * t, 2.0f);
        addHarmonic(frame, 11, 0.16f * std::pow(t, 1.8f), 0.2f);
    });

    // 2. Analog Tri-to-Saw Morph
    makeMorph("Analog Tri-Saw", [](std::vector<float>& frame, float t) {
        for (int h = 1; h <= 36; ++h)
        {
            const float triAmp = (h % 2 == 1) ? (1.0f / static_cast<float>(h * h)) * ((h % 4 == 3) ? -1.0f : 1.0f) : 0.0f;
            const float sawAmp = 0.65f / static_cast<float>(h);
            addHarmonic(frame, h, triAmp * (1.0f - t) + sawAmp * t);
        }
    });

    // 3. Warm Brass Harmonics
    makeMorph("Warm Brass", [](std::vector<float>& frame, float t) {
        const float cutoffH = 2.0f + 28.0f * t;
        for (int h = 1; h <= 36; ++h)
        {
            const float rolloff = 1.0f / (1.0f + std::pow(static_cast<float>(h) / cutoffH, 3.0f));
            addHarmonic(frame, h, rolloff / std::sqrt(static_cast<float>(h)));
        }
    });

    // 4. Dark Bowed String
    makeMorph("Dark Bowed String", [](std::vector<float>& frame, float t) {
        for (int h = 1; h <= 40; ++h)
        {
            const float notch = (h % 5 == 0) ? 0.15f : 1.0f;
            const float tilt = std::exp(-0.08f * (1.5f - t) * static_cast<float>(h));
            addHarmonic(frame, h, notch * tilt / static_cast<float>(h), 0.12f * static_cast<float>(h) * t);
        }
    });

    // 5. Vintage Drawbar Organ
    makeMorph("Drawbar Organ", [](std::vector<float>& frame, float t) {
        const int bars[] = {1, 2, 3, 4, 6, 8, 10, 12, 16};
        for (int i = 0; i < 9; ++i)
        {
            const float active = std::clamp(1.0f - std::abs(t * 8.0f - static_cast<float>(i)) * 0.15f, 0.2f, 1.0f);
            addHarmonic(frame, bars[i], active * (i < 3 ? 0.8f : 0.35f));
        }
    });

    // 6. Hollow Bell FM
    makeMorph("Hollow Bell FM", [](std::vector<float>& frame, float t) {
        const float index = 0.2f + 3.2f * t;
        for (int i = 0; i < kWavetableFrameSize; ++i)
        {
            const float p = (static_cast<float>(i) / static_cast<float>(kWavetableFrameSize)) * kTwoPi;
            frame[static_cast<size_t>(i)] = std::sin(p + index * std::sin(3.0f * p)) + 0.35f * std::sin(2.0f * p);
        }
    });

    // 7. Vocal Formant Choir
    makeMorph("Vocal Formant", [](std::vector<float>& frame, float t) {
        const float f1 = 2.0f + 5.0f * t;
        const float f2 = 12.0f - 4.0f * t;
        for (int h = 1; h <= 24; ++h)
        {
            const float d1 = std::exp(-0.25f * std::pow(static_cast<float>(h) - f1, 2.0f));
            const float d2 = 0.65f * std::exp(-0.15f * std::pow(static_cast<float>(h) - f2, 2.0f));
            addHarmonic(frame, h, 0.2f / static_cast<float>(h) + d1 + d2);
        }
    });

    // 8. Sub Octave Growl
    makeMorph("Sub Octave Growl", [](std::vector<float>& frame, float t) {
        addHarmonic(frame, 1, 1.0f);
        addHarmonic(frame, 2, 0.6f * (0.4f + 0.6f * t));
        for (int h = 3; h <= 20; h += 2)
            addHarmonic(frame, h, 0.45f * t / static_cast<float>(h));
    });

    // 9. Gritty PWM Sweep
    makeMorph("PWM Sweep", [](std::vector<float>& frame, float t) {
        const float pw = 0.08f + 0.42f * t;
        for (int h = 1; h <= 42; ++h)
        {
            const float amp = std::sin(kTwoPi * 0.5f * static_cast<float>(h) * pw) / static_cast<float>(h);
            addHarmonic(frame, h, amp);
        }
    });

    // 10. Resonant Acid Sweep
    makeMorph("Resonant Sweep", [](std::vector<float>& frame, float t) {
        const float peakH = 2.0f + 22.0f * t;
        for (int h = 1; h <= 36; ++h)
        {
            const float res = std::exp(-0.18f * std::pow(static_cast<float>(h) - peakH, 2.0f));
            const float lp = (static_cast<float>(h) <= peakH + 3.0f) ? (1.0f / static_cast<float>(h)) : 0.04f / static_cast<float>(h);
            addHarmonic(frame, h, lp + 0.8f * res);
        }
    });

    // 11. Metallic Mallet
    makeMorph("Metallic Mallet", [](std::vector<float>& frame, float t) {
        addHarmonic(frame, 1, 1.0f);
        addHarmonic(frame, 4, 0.55f * (1.0f - 0.5f * t), 0.7f);
        addHarmonic(frame, 7, 0.45f * t, 1.5f);
        addHarmonic(frame, 13, 0.35f * t, 2.4f);
        addHarmonic(frame, 19, 0.25f * t * t, 0.4f);
    });

    // 12. Submerged Tape Choir
    makeMorph("Submerged Tape", [](std::vector<float>& frame, float t) {
        for (int h = 1; h <= 16; ++h)
        {
            const float soft = std::exp(-0.18f * static_cast<float>(h));
            addHarmonic(frame, h, soft * (0.5f + 0.5f * std::sin(t * 3.14159f + static_cast<float>(h))), 0.3f * h);
        }
    });

    // 13. Prophet Sync Sweep
    makeMorph("Prophet Sync", [](std::vector<float>& frame, float t) {
        const float ratio = 1.0f + 4.5f * t;
        for (int i = 0; i < kWavetableFrameSize; ++i)
        {
            const float p = static_cast<float>(i) / static_cast<float>(kWavetableFrameSize);
            const float slave = std::fmod(p * ratio, 1.0f);
            const float win = 0.5f - 0.5f * std::cos(kTwoPi * p);
            frame[static_cast<size_t>(i)] = (2.0f * slave - 1.0f) * win;
        }
    });

    // 14. Evolving Spectral Pad
    makeMorph("Spectral Pad", [](std::vector<float>& frame, float t) {
        for (int h = 1; h <= 28; ++h)
        {
            const float wave = 0.5f + 0.5f * std::cos(kTwoPi * (t * 2.0f + static_cast<float>(h) * 0.14f));
            addHarmonic(frame, h, wave / std::pow(static_cast<float>(h), 0.85f), 0.5f * t * h);
        }
    });
}

} // namespace circular::dsp
