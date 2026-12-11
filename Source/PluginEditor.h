#pragma once

#include "PluginProcessor.h"
#include "PanelWidgets.h"

//==============================================================================
// Front panel, laid out after the 1U panel drawing in the owner's manual:
// HEADROOM | INPUT | PROGRAM | DELAY (ms) | REVERBERATION | TIME BASE GENERATOR | OUTPUT
// plus a strip for the rear-panel OUTPUT LEVEL and the internal codec trims.
//==============================================================================
class ADM2Panel : public juce::Component, private juce::Timer
{
public:
    static constexpr int baseW = 1600, baseH = 380;
    explicit ADM2Panel (ADM2Processor&);
    ~ADM2Panel() override;
    void paint (juce::Graphics&) override;

private:
    struct Group { juce::Rectangle<int> r; juce::String title; };

    ADM2Processor& proc;
    admui::PanelLookAndFeel lnf;
    std::vector<std::unique_ptr<juce::Component>> controls;
    std::vector<Group> groups;

    std::array<juce::Rectangle<float>, 4> peakLeds, slewLeds, progLeds;
    juce::Rectangle<float> bypassLed, sustainLed;
    float shownPeak = -100, shownSlew = -100; int shownProg = 0; bool shownBypass = false, shownSustain = false;

    template <typename T, typename... A> T& add (juce::Rectangle<int> b, A&&... a);
    void knob (int x, int y, const juce::String& id, const juce::String& label, juce::String lo, juce::String hi, juce::String mid = {}, int size = 76);
    void sel (int x, int y, const juce::String& id, const juce::String& label, float span = 210.0f);
    void timerCallback() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ADM2Panel)
};

class ADM2Editor : public juce::AudioProcessorEditor
{
public:
    explicit ADM2Editor (ADM2Processor&);
    void resized() override;
private:
    ADM2Panel panel;
};
