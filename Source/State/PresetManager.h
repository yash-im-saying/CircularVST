#pragma once

#include "../Core/Types.h"
#include "../Engine/AudioEngine.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_core/juce_core.h>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace circular::state
{

struct PresetMetadata
{
    std::string name{"Init"};
    std::string author{"Circular Audio"};
    std::string category{"Init"};
    std::vector<std::string> tags;
    std::string notes;
    double lufsTarget{-14.0};
};

struct PresetEntry
{
    juce::File file;
    juce::String name;
    juce::String author;
    juce::String category;
    juce::String folderRelativePath;
    std::vector<std::string> tags;
    bool isFactory{false};
};

/**
 * Versioned .circ JSON preset manager & self-contained DAW state serializer.
 * Embeds compressed custom user wavetables by SHA-256 so DAW sessions and presets
 * recall identically even if original external .wav files are moved or deleted.
 */
class PresetManager
{
public:
    PresetManager(juce::AudioProcessorValueTreeState& apvts, engine::AudioEngine& audioEngine);

    // Preset Root Paths (User: %USERPROFILE%/Documents/Circular/Presets/User)
    [[nodiscard]] juce::File getUserPresetsDirectory() const;
    [[nodiscard]] juce::File getFactoryPresetsDirectory() const;
    void setUserPresetsDirectoryForTest(const juce::File& dir);
    void setFactoryPresetsDirectory(const juce::File& dir);
    [[nodiscard]] bool hasFactoryDirOverride() const noexcept { return factoryDirOverride_ != juce::File(); }
    void ensureDirectoriesExist() const;

    // Nested folder & library CRUD
    bool createUserFolder(const juce::String& relativeFolder) const;
    [[nodiscard]] std::vector<PresetEntry> scanPresets(const juce::String& searchQuery = {},
                                                       const juce::String& categoryFilter = {},
                                                       bool includeFactory = true,
                                                       bool includeUser = true) const;

    bool savePreset(const juce::File& targetFile, const PresetMetadata& meta, juce::String* outError = nullptr);
    bool saveUserPreset(const juce::String& relativeFolder,
                        const juce::String& presetName,
                        const PresetMetadata& meta,
                        juce::File* outSavedFile = nullptr,
                        juce::String* outError = nullptr);
    bool loadPreset(const juce::File& sourceFile, juce::String* outError = nullptr);
    bool deletePreset(const juce::File& targetFile);
    bool importPresetFile(const juce::File& externalCircFile,
                          const juce::String& relativeDestFolder = {},
                          juce::File* outImportedFile = nullptr,
                          juce::String* outError = nullptr);
    bool exportPresetFile(const juce::File& sourceFile, const juce::File& destFile) const;

    // Resets APVTS + RoutingGraph + FxOrder + Factory Wavetables cleanly
    void initDefaultPatch();

    // JSON preset builders (also usable directly for factory preset generation & state validation)
    [[nodiscard]] nlohmann::json buildPresetJson(const PresetMetadata& meta) const;
    bool applyPresetJson(const nlohmann::json& j, juce::String* outError = nullptr);

    // Full DAW session state (APVTS XML + RoutingGraph + FxOrder + Embedded Wavetables + Metadata)
    [[nodiscard]] juce::MemoryBlock serializeDawState() const;
    bool restoreDawState(const void* data, int sizeInBytes);

    [[nodiscard]] const PresetMetadata& getCurrentMetadata() const noexcept { return currentMeta_; }
    void setCurrentMetadata(const PresetMetadata& meta) { currentMeta_ = meta; }

private:
    [[nodiscard]] nlohmann::json serializeWavetableSlotsJson() const;
    void restoreWavetableSlotsJson(const nlohmann::json& arr);

    juce::AudioProcessorValueTreeState& apvts_;
    engine::AudioEngine& audioEngine_;
    PresetMetadata currentMeta_;

    juce::File userDirOverride_;
    juce::File factoryDirOverride_;
};

} // namespace circular::state
