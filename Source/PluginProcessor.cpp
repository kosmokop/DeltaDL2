#include "PluginProcessor.h"
#include "PluginEditor.h"

ADM2Processor::ADM2Processor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ADM2", admparams::createLayout())
{
}

bool ADM2Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    const auto in = layouts.getMainInputChannelSet();
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void ADM2Processor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (engine.getLatency());
    scratch.setSize (2, samplesPerBlock);
}

void ADM2Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    const int n = buffer.getNumSamples();
    const int inCh  = getTotalNumInputChannels();
    const int outCh = getTotalNumOutputChannels();

    // Both DL-2 inputs are always driven: a mono source feeds A and B (manual 5.0).
    scratch.setSize (2, n, false, false, true);
    scratch.copyFrom (0, 0, buffer, 0, 0, n);
    scratch.copyFrom (1, 0, buffer, inCh > 1 ? 1 : 0, 0, n);

    binder.apply (engine.p);

    float* L = buffer.getWritePointer (0);
    float* R = outCh > 1 ? buffer.getWritePointer (1) : scratch.getWritePointer (1);
    engine.process (scratch.getReadPointer (0), scratch.getReadPointer (1), L, R, n);

    for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);

    peakDb = engine.meters.peakDb;
    slewDb = engine.meters.slewDb;
    programShown = engine.meters.program;
    sustainLit = engine.meters.sustainOn;
}

void ADM2Processor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void ADM2Processor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* ADM2Processor::createEditor() { return new ADM2Editor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ADM2Processor(); }
