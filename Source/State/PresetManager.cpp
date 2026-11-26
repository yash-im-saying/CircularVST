#include "PresetManager.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace circular::state
{

namespace
{

constexpr int kCurrentSchemaVersion = 1;

nlohmann::json metadataToJson(const PresetMetadata& m, bool isFactoryFlag)
{
    return {
        {"name", m.name},
        {"author", m.author},
        {"category", m.category},
        {"tags", m.tags},
        {"notes", m.notes},
        {"lufsTarget", m.lufsTarget},
        {"isFactory", isFactoryFlag}
    };
}

PresetMetadata metadataFromJson(const nlohmann::json& j, const PresetMetadata& fallback)
{
    PresetMetadata m = fallback;
    if (!j.is_object())
        return m;
    m.name = j.value("name", fallback.name);
    m.author = j.value("author", fallback.author);
    m.category = j.value("category", fallback.category);
    m.notes = j.value("notes", fallback.notes);
    m.lufsTarget = j.value("lufsTarget", fallback.lufsTarget);
    if (j.contains("tags") && j["tags"].is_array())
    {
        m.tags.clear();
        for (const auto& t : j["tags"])
        {
            if (t.is_string())
                m.tags.push_back(t.get<std::string>());
        }
    }
    return m;
}

std::string compressFramesToBase64(const std::vector<float>& rawFrames)
{
    if (rawFrames.empty())
        return {};

    juce::MemoryBlock compressed;
    {
        juce::MemoryOutputStream mos(compressed, false);
        juce::GZIPCompressorOutputStream gz(mos, 6, 0);
        gz.write(rawFrames.data(), rawFrames.size() * sizeof(float));
        gz.flush();
    }
    return juce::Base64::toBase64(compressed.getData(), compressed.getSize()).toStdString();
}

bool decompressBase64ToFrames(const std::string& b64, std::vector<float>& outFrames)
{
    if (b64.empty())
        return false;

    juce::MemoryOutputStream decoded;
    if (!juce::Base64::convertFromBase64(decoded, juce::String(b64)))
        return false;

    const auto& block = decoded.getMemoryBlock();
    if (block.getSize() == 0)
        return false;

    juce::MemoryInputStream mis(block.getData(), block.getSize(), false);
    juce::GZIPDecompressorInputStream gz(mis);

    juce::MemoryOutputStream uncompressed;
    uncompressed.writeFromInputStream(gz, -1);

    const size_t totalBytes = uncompressed.getDataSize();
    if (totalBytes == 0 || (totalBytes % sizeof(float)) != 0)
        return false;

    outFrames.resize(totalBytes / sizeof(float));
    std::memcpy(outFrames.data(), uncompressed.getData(), totalBytes);
    return true;
}

juce::String sanitizeFileComponent(const juce::String& name)
{
    auto clean = juce::File::createLegalFileName(name.trim());
    return clean.isEmpty() ? juce::String("Untitled") : clean;
}

void scanDirectoryRecursive(const juce::File& rootDir,
                            const juce::File& currentDir,
                            bool isFactory,
                            const juce::String& searchLower,
                            const juce::String& categoryFilter,
                            std::vector<PresetEntry>& out)
{
    if (!currentDir.isDirectory())
        return;

    auto files = currentDir.findChildFiles(juce::File::findFiles, false, "*.circ");
    for (const auto& f : files)
    {
        PresetEntry entry;
        entry.file = f;
        entry.name = f.getFileNameWithoutExtension();
        entry.category = "Uncategorized";
        entry.author = "Unknown";
        entry.isFactory = isFactory;
        entry.folderRelativePath = currentDir.getRelativePathFrom(rootDir).replaceCharacter('\\', '/');
        if (entry.folderRelativePath == ".")
            entry.folderRelativePath.clear();

        try
        {
            const auto parsed = nlohmann::json::parse(f.loadFileAsString().toStdString());
            if (parsed.contains("metadata") && parsed["metadata"].is_object())
            {
                const auto& meta = parsed["metadata"];
                entry.name = juce::String::fromUTF8(meta.value("name", entry.name.toStdString()).c_str());
                entry.author = juce::String::fromUTF8(meta.value("author", entry.author.toStdString()).c_str());
                entry.category = juce::String::fromUTF8(meta.value("category", entry.category.toStdString()).c_str());
                if (meta.contains("tags") && meta["tags"].is_array())
                {
                    for (const auto& t : meta["tags"])
                    {
                        if (t.is_string())
                            entry.tags.push_back(t.get<std::string>());
                    }
                }
            }
        }
        catch (...)
        {
            // Keep filename fallback if malformed preview header
        }

        if (categoryFilter.isNotEmpty() && !entry.category.equalsIgnoreCase(categoryFilter))
            continue;

        if (searchLower.isNotEmpty())
        {
            bool matched = entry.name.toLowerCase().contains(searchLower) ||
                           entry.author.toLowerCase().contains(searchLower) ||
                           entry.category.toLowerCase().contains(searchLower) ||
                           entry.folderRelativePath.toLowerCase().contains(searchLower);
            if (!matched)
            {
                for (const auto& t : entry.tags)
                {
                    if (juce::String::fromUTF8(t.c_str()).toLowerCase().contains(searchLower))
                    {
                        matched = true;
                        break;
                    }
                }
            }
            if (!matched)
                continue;
        }

        out.push_back(std::move(entry));
    }

    auto subdirs = currentDir.findChildFiles(juce::File::findDirectories, false);
    for (const auto& sub : subdirs)
        scanDirectoryRecursive(rootDir, sub, isFactory, searchLower, categoryFilter, out);
}

} // namespace

PresetManager::PresetManager(juce::AudioProcessorValueTreeState& apvts, engine::AudioEngine& audioEngine)
    : apvts_(apvts)
    , audioEngine_(audioEngine)
{
}

juce::File PresetManager::getUserPresetsDirectory() const
{
    if (userDirOverride_ != juce::File())
        return userDirOverride_;

    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile("Circular")
        .getChildFile("Presets")
        .getChildFile("User");
}

juce::File PresetManager::getFactoryPresetsDirectory() const
{
    if (factoryDirOverride_ != juce::File())
        return factoryDirOverride_;

    const auto bundleRes = juce::File::getSpecialLocation(juce::File::currentApplicationFile)
                               .getParentDirectory()
                               .getParentDirectory()
                               .getChildFile("Resources")
                               .getChildFile("Presets")
                               .getChildFile("Factory");
    if (bundleRes.isDirectory())
        return bundleRes;

    const auto exeSibling = juce::File::getSpecialLocation(juce::File::currentExecutableFile)
                                .getParentDirectory()
                                .getChildFile("Presets")
                                .getChildFile("Factory");
    if (exeSibling.isDirectory())
        return exeSibling;

    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile("Circular")
        .getChildFile("Presets")
        .getChildFile("Factory");
}

void PresetManager::setUserPresetsDirectoryForTest(const juce::File& dir)
{
    userDirOverride_ = dir;
}

void PresetManager::setFactoryPresetsDirectory(const juce::File& dir)
{
    factoryDirOverride_ = dir;
}

void PresetManager::ensureDirectoriesExist() const
{
    (void)getUserPresetsDirectory().createDirectory();
    (void)getFactoryPresetsDirectory().createDirectory();
}

bool PresetManager::createUserFolder(const juce::String& relativeFolder) const
{
    ensureDirectoriesExist();
    const auto trimmed = relativeFolder.trim().trimCharactersAtStart("/\\");
    if (trimmed.isEmpty())
        return true;
    return getUserPresetsDirectory().getChildFile(trimmed).createDirectory().wasOk();
}

std::vector<PresetEntry> PresetManager::scanPresets(const juce::String& searchQuery,
                                                    const juce::String& categoryFilter,
                                                    bool includeFactory,
                                                    bool includeUser) const
{
    std::vector<PresetEntry> results;
    const auto searchLower = searchQuery.trim().toLowerCase();

    if (includeFactory)
    {
        const auto fDir = getFactoryPresetsDirectory();
        scanDirectoryRecursive(fDir, fDir, true, searchLower, categoryFilter, results);
    }
    if (includeUser)
    {
        const auto uDir = getUserPresetsDirectory();
        scanDirectoryRecursive(uDir, uDir, false, searchLower, categoryFilter, results);
    }

    std::sort(results.begin(), results.end(), [](const PresetEntry& a, const PresetEntry& b)
    {
        if (a.isFactory != b.isFactory)
            return a.isFactory && !b.isFactory;
        const int folderCmp = a.folderRelativePath.compareIgnoreCase(b.folderRelativePath);
        if (folderCmp != 0)
            return folderCmp < 0;
        return a.name.compareIgnoreCase(b.name) < 0;
    });

    return results;
}

nlohmann::json PresetManager::serializeWavetableSlotsJson() const
{
    nlohmann::json arr = nlohmann::json::array();
    const auto& bank = audioEngine_.getWavetableBank();

    for (int slot = 0; slot < kNumOscillators; ++slot)
    {
        const auto tbl = bank.getSlotTable(slot);
        if (tbl == nullptr)
            continue;

        nlohmann::json item;
        item["slot"] = slot;
        item["name"] = tbl->name;
        item["sha256"] = tbl->sha256Hex;
        item["isFactory"] = tbl->isFactory;
        item["sourcePath"] = tbl->sourcePath;
        item["numFrames"] = tbl->numFrames;

        if (!tbl->isFactory && !tbl->rawFrames.empty())
            item["embeddedRawZlibBase64"] = compressFramesToBase64(tbl->rawFrames);

        arr.push_back(std::move(item));
    }
    return arr;
}

void PresetManager::restoreWavetableSlotsJson(const nlohmann::json& arr)
{
    auto& bank = audioEngine_.getWavetableBank();
    if (!arr.is_array())
        return;

    for (const auto& item : arr)
    {
        if (!item.is_object())
            continue;
        const int slot = item.value("slot", -1);
        if (slot < 0 || slot >= kNumOscillators)
            continue;

        const std::string name = item.value("name", std::string{});
        const std::string sha = item.value("sha256", std::string{});
        const bool isFactory = item.value("isFactory", true);
        const std::string sourcePath = item.value("sourcePath", std::string{});

        // Fast check: current slot or factory bank already matches exact SHA-256
        if (const auto cur = bank.getSlotTable(slot); cur != nullptr && cur->sha256Hex == sha)
            continue;

        if (auto found = bank.findTableByNameOrHash(name, sha); found != nullptr && (isFactory || found->sha256Hex == sha))
        {
            bank.setSlotTable(slot, found);
            continue;
        }

        // Rebuild custom wavetable directly from embedded compressed chunk (works even if original .wav was deleted!)
        if (!isFactory && item.contains("embeddedRawZlibBase64") && item["embeddedRawZlibBase64"].is_string())
        {
            std::vector<float> rawFrames;
            if (decompressBase64ToFrames(item["embeddedRawZlibBase64"].get<std::string>(), rawFrames))
            {
                if (auto rebuilt = bank.buildFromRawFrames(name.empty() ? "Embedded WT" : name,
                                                           rawFrames,
                                                           kWavetableFrameSize,
                                                           false,
                                                           sourcePath))
                {
                    bank.setSlotTable(slot, rebuilt);
                    continue;
                }
            }
        }

        // Last-resort fallback to external path or default factory slot
        if (sourcePath.size() > 0)
        {
            if (auto loaded = bank.loadFromWavFile(juce::File(juce::String::fromUTF8(sourcePath.c_str()))))
            {
                bank.setSlotTable(slot, loaded);
                continue;
            }
        }

        bank.setSlotTable(slot, bank.getFactoryTable(slot));
    }
}

nlohmann::json PresetManager::buildPresetJson(const PresetMetadata& meta) const
{
    nlohmann::json paramsObj = nlohmann::json::object();
    for (const auto* param : apvts_.processor.getParameters())
    {
        if (const auto* ranged = dynamic_cast<const juce::RangedAudioParameter*>(param))
            paramsObj[ranged->paramID.toStdString()] = ranged->convertFrom0to1(ranged->getValue());
    }

    return {
        {"schemaVersion", kCurrentSchemaVersion},
        {"plugin", "Circular"},
        {"pluginVersion", "1.0.0"},
        {"metadata", metadataToJson(meta, false)},
        {"parameters", paramsObj},
        {"routingGraph", audioEngine_.getRoutingGraph().toJson()},
        {"fxOrder", audioEngine_.getEffectsChain().orderToJson()},
        {"wavetables", serializeWavetableSlotsJson()}
    };
}

bool PresetManager::applyPresetJson(const nlohmann::json& j, juce::String* outError)
{
    if (!j.is_object())
    {
        if (outError) *outError = "Preset root is not a JSON object.";
        return false;
    }

    const int schema = j.value("schemaVersion", 0);
    if (schema <= 0)
    {
        if (outError) *outError = "Missing or invalid schemaVersion.";
        return false;
    }

    if (!j.contains("parameters") || !j["parameters"].is_object())
    {
        if (outError) *outError = "Missing parameters dictionary in preset.";
        return false;
    }

    const auto& paramsObj = j["parameters"];
    for (auto* param : apvts_.processor.getParameters())
    {
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(param))
        {
            const std::string key = ranged->paramID.toStdString();
            if (paramsObj.contains(key) && paramsObj[key].is_number())
                ranged->setValueNotifyingHost(ranged->convertTo0to1(paramsObj[key].get<float>()));
            else
                ranged->setValueNotifyingHost(ranged->getDefaultValue());
        }
    }

    if (j.contains("routingGraph") && j["routingGraph"].is_object())
    {
        juce::String graphErr;
        if (!audioEngine_.getRoutingGraph().fromJson(j["routingGraph"], &graphErr))
        {
            if (outError) *outError = graphErr;
            audioEngine_.getRoutingGraph().resetPatchToDefault();
        }
    }
    else
    {
        audioEngine_.getRoutingGraph().resetPatchToDefault();
    }

    if (j.contains("fxOrder"))
        (void)audioEngine_.getEffectsChain().orderFromJson(j["fxOrder"]);
    else
        audioEngine_.getEffectsChain().resetOrderToDefault();

    if (j.contains("wavetables"))
        restoreWavetableSlotsJson(j["wavetables"]);

    if (j.contains("metadata"))
        currentMeta_ = metadataFromJson(j["metadata"], currentMeta_);

    return true;
}

bool PresetManager::savePreset(const juce::File& targetFile, const PresetMetadata& meta, juce::String* outError)
{
    auto parent = targetFile.getParentDirectory();
    if (!parent.createDirectory().wasOk())
    {
        if (outError) *outError = "Failed to create preset directory.";
        return false;
    }

    PresetMetadata finalMeta = meta;
    if (finalMeta.name.empty())
        finalMeta.name = targetFile.getFileNameWithoutExtension().toStdString();

    const auto j = buildPresetJson(finalMeta);
    const juce::String text(j.dump(2));
    if (!targetFile.replaceWithText(text))
    {
        if (outError) *outError = "Failed writing .circ preset file.";
        return false;
    }

    currentMeta_ = finalMeta;
    return true;
}

bool PresetManager::saveUserPreset(const juce::String& relativeFolder,
                                   const juce::String& presetName,
                                   const PresetMetadata& meta,
                                   juce::File* outSavedFile,
                                   juce::String* outError)
{
    ensureDirectoriesExist();
    juce::File targetDir = getUserPresetsDirectory();
    const auto folderClean = relativeFolder.trim().trimCharactersAtStart("/\\");
    if (folderClean.isNotEmpty())
        targetDir = targetDir.getChildFile(folderClean);

    const auto safeName = sanitizeFileComponent(presetName);
    const auto targetFile = targetDir.getChildFile(safeName + ".circ");
    PresetMetadata metaCopy = meta;
    if (metaCopy.name.empty())
        metaCopy.name = safeName.toStdString();

    if (outSavedFile != nullptr)
        *outSavedFile = targetFile;

    return savePreset(targetFile, metaCopy, outError);
}

bool PresetManager::loadPreset(const juce::File& sourceFile, juce::String* outError)
{
    if (!sourceFile.existsAsFile())
    {
        if (outError) *outError = "Preset file does not exist.";
        return false;
    }

    try
    {
        const auto parsed = nlohmann::json::parse(sourceFile.loadFileAsString().toStdString());
        return applyPresetJson(parsed, outError);
    }
    catch (const std::exception& e)
    {
        if (outError) *outError = juce::String(e.what());
        return false;
    }
    catch (...)
    {
        if (outError) *outError = "Invalid .circ JSON file.";
        return false;
    }
}

bool PresetManager::deletePreset(const juce::File& targetFile)
{
    if (!targetFile.existsAsFile())
        return false;
    return targetFile.deleteFile();
}

bool PresetManager::importPresetFile(const juce::File& externalCircFile,
                                     const juce::String& relativeDestFolder,
                                     juce::File* outImportedFile,
                                     juce::String* outError)
{
    if (!externalCircFile.existsAsFile())
    {
        if (outError) *outError = "Source .circ file not found.";
        return false;
    }

    try
    {
        const auto parsed = nlohmann::json::parse(externalCircFile.loadFileAsString().toStdString());
        if (!parsed.contains("parameters"))
        {
            if (outError) *outError = "File is not a valid Circular preset.";
            return false;
        }
    }
    catch (...)
    {
        if (outError) *outError = "Malformed JSON in imported preset.";
        return false;
    }

    ensureDirectoriesExist();
    juce::File destDir = getUserPresetsDirectory();
    const auto cleanRel = relativeDestFolder.trim().trimCharactersAtStart("/\\");
    if (cleanRel.isNotEmpty())
        destDir = destDir.getChildFile(cleanRel);
    (void)destDir.createDirectory();

    const juce::File destFile = destDir.getChildFile(externalCircFile.getFileName());
    if (!externalCircFile.copyFileTo(destFile))
    {
        if (outError) *outError = "Failed copying imported preset to User directory.";
        return false;
    }

    if (outImportedFile != nullptr)
        *outImportedFile = destFile;
    return true;
}

bool PresetManager::exportPresetFile(const juce::File& sourceFile, const juce::File& destFile) const
{
    if (!sourceFile.existsAsFile())
        return false;
    (void)destFile.getParentDirectory().createDirectory();
    return sourceFile.copyFileTo(destFile);
}

void PresetManager::initDefaultPatch()
{
    for (auto* param : apvts_.processor.getParameters())
    {
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(param))
            ranged->setValueNotifyingHost(ranged->getDefaultValue());
    }
    audioEngine_.getRoutingGraph().resetPatchToDefault();
    audioEngine_.getEffectsChain().resetOrderToDefault();

    auto& bank = audioEngine_.getWavetableBank();
    for (int slot = 0; slot < kNumOscillators; ++slot)
        bank.setSlotTable(slot, bank.getFactoryTable(slot));

    currentMeta_ = PresetMetadata{};
}

juce::MemoryBlock PresetManager::serializeDawState() const
{
    auto state = apvts_.copyState();
    auto xml = state.createXml();

    nlohmann::json envelopeJson;
    envelopeJson["schemaVersion"] = kCurrentSchemaVersion;
    envelopeJson["pluginVersion"] = "1.0.0";
    envelopeJson["apvtsXml"] = xml != nullptr ? xml->toString().toStdString() : std::string{};
    envelopeJson["metadata"] = metadataToJson(currentMeta_, false);
    envelopeJson["routingGraph"] = audioEngine_.getRoutingGraph().toJson();
    envelopeJson["fxOrder"] = audioEngine_.getEffectsChain().orderToJson();
    envelopeJson["wavetables"] = serializeWavetableSlotsJson();

    const auto dump = envelopeJson.dump();
    juce::MemoryBlock block;
    block.append(dump.data(), dump.size());
    return block;
}

bool PresetManager::restoreDawState(const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return false;

    const std::string raw(static_cast<const char*>(data), static_cast<size_t>(sizeInBytes));
    try
    {
        const auto parsed = nlohmann::json::parse(raw);
        if (!parsed.contains("apvtsXml") || !parsed["apvtsXml"].is_string())
            return false;

        const juce::String xmlText(parsed["apvtsXml"].get<std::string>());
        if (auto xml = juce::XmlDocument::parse(xmlText))
        {
            auto tree = juce::ValueTree::fromXml(*xml);
            if (!tree.isValid())
                return false;
            apvts_.replaceState(tree);
        }
        else
        {
            return false;
        }

        if (parsed.contains("routingGraph") && parsed["routingGraph"].is_object())
            (void)audioEngine_.getRoutingGraph().fromJson(parsed["routingGraph"]);

        if (parsed.contains("fxOrder"))
            (void)audioEngine_.getEffectsChain().orderFromJson(parsed["fxOrder"]);

        if (parsed.contains("wavetables"))
            restoreWavetableSlotsJson(parsed["wavetables"]);

        if (parsed.contains("metadata"))
            currentMeta_ = metadataFromJson(parsed["metadata"], currentMeta_);

        return true;
    }
    catch (...)
    {
        return false;
    }
}

} // namespace circular::state
