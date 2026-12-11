#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"

//==============================================================================
// ADM-2 — Alien Enterprise model of a 1980 adaptive-delta-modulation stereo
// delay / effects processor (DeltaLab DL-2 Acousticomputer style).
// The sound engine lives in dsp/ADMEngine.h (JUCE-free, built from the
// schematics). This class handles parameters, host I/O, latency and meters.
//==============================================================================
class ADM2Processor : public juce::AudioProcessor
{
public:
    ADM2Processor();
    ~ADM2Processor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "ADM-2"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 15.0; }

    int getNumPrograms() override    { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // --- UI state (written on the audio thread)
    std::atomic<float> peakDb { -100.0f }, slewDb { -100.0f };
    std::atomic<int>   programShown { 0 };
    std::atomic<bool>  sustainLit { false };

private:
    adm::Engine engine;
    admparams::Binder binder { apvts };
    juce::AudioBuffer<float> scratch;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ADM2Processor)
};
