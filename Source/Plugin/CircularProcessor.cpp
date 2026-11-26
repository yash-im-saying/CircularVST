#include "CircularProcessor.h"
#include "../Core/ParameterInterface.h"
#include "../UI/CircularEditor.h"

namespace circular
{

CircularProcessor::CircularProcessor()
    : AudioProcessor(BusesProperties()
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true))
    , apvts_(*this, &undoManager_, "CircularState", ParameterInterface::createParameterLayout())
    , audioEngine_(apvts_, telemetry_)
    , presetManager_(apvts_, audioEngine_)
{
}

void CircularProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    audioEngine_.prepare(sampleRate, samplesPerBlock);
}

void CircularProcessor::releaseResources()
{
    audioEngine_.releaseResources();
}

bool CircularProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void CircularProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    double hostBpm = 120.0;
    if (auto* ph = getPlayHead())
    {
        if (const auto pos = ph->getPosition())
        {
            if (const auto bpm = pos->getBpm())
                hostBpm = *bpm;
        }
    }
    audioEngine_.processBlock(buffer, midiMessages, hostBpm);
}

juce::AudioProcessorEditor* CircularProcessor::createEditor()
{
    return new ui::CircularEditor(*this);
}

void CircularProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    destData = presetManager_.serializeDawState();
}

void CircularProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    presetManager_.restoreDawState(data, sizeInBytes);
}

} // namespace circular

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new circular::CircularProcessor();
}
