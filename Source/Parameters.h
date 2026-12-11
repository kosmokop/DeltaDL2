// Parameters.h — every DL-2-style front-panel control (plus the rear-panel output
// level and the codec trims) as APVTS parameters.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/ADMEngine.h"

namespace admparams {

using juce::String;
using juce::StringArray;

inline const StringArray sustainChoices { "OFF", "ON", "SAMPLE" };
inline const StringArray modeChoices    { "PARALLEL", "SERIAL" };
inline const StringArray progChoices    { "MANUAL", "HOLD", "SELECT", "RANDOM" };

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> v;
    const int ver = 1;
    auto f = [&] (const String& id, const String& name, float lo, float hi, float def, const String& unit = {})
    {
        v.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, ver }, name, NormalisableRange<float> (lo, hi), def,
                                                            AudioParameterFloatAttributes().withLabel (unit)));
    };
    auto c = [&] (const String& id, const String& name, const StringArray& ch, int def)
    { v.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, ver }, name, ch, def)); };
    auto b = [&] (const String& id, const String& name, bool def)
    { v.push_back (std::make_unique<AudioParameterBool> (ParameterID { id, ver }, name, def)); };
    auto i = [&] (const String& id, const String& name, int lo, int hi, int def)
    { v.push_back (std::make_unique<AudioParameterInt> (ParameterID { id, ver }, name, lo, hi, def)); };

    // INPUT
    f ("inLevel", "Input Level", -24.f, 12.f, 0.f, "dB");
    f ("inImage", "Input Image", 0.f, 1.f, 0.f);
    // PROGRAM
    c ("sustain", "Sustain", sustainChoices, 0);
    c ("mode", "Mode", modeChoices, 0);
    c ("progMode", "Reverb Program Mode", progChoices, 0);
    i ("program", "Reverb Program", 0, 15, 0);
    f ("randomSpeed", "Random Speed", 0.f, 1.f, 0.4f);
    // DELAY
    i ("delayA", "Delay A Range", 0, 7, 4);
    i ("delayB", "Delay B Range", 0, 7, 3);
    // REVERBERATION
    f ("revMix", "Reverb Mix", 0.f, 1.f, 0.75f);
    f ("lowEq", "Low Equalization", 0.f, 1.f, 1.f);
    f ("highEq", "High Equalization", 0.f, 1.f, 1.f);
    f ("feedback", "Feedback", -1.f, 1.f, 0.f);
    // TIME BASE GENERATOR
    f ("delayFactor", "Delay Factor", 1.f, 4.f, 1.f, "x");
    f ("vcoDepth", "VCO Depth", 0.f, 1.f, 0.f);
    f ("vcoRate", "VCO Rate", 0.f, 1.f, 0.f);
    // OUTPUT
    f ("outImage", "Output Image", 0.f, 1.f, 0.f);
    f ("mix", "Output Mix", 0.f, 1.f, 0.5f);
    b ("bypass", "Bypass", false);
    // REAR PANEL / CALIBRATION
    f ("outLevel", "Output Level", -24.f, 14.f, 0.f, "dB");
    f ("trim", "Codec Idle Trim", 0.f, 1.f, 0.25f);
    f ("tracking", "Decoder Tracking", 0.f, 1.f, 0.f);
    return { v.begin(), v.end() };
}

// Reads all parameters into the engine's Params struct (audio thread, once per block).
class Binder
{
public:
    explicit Binder (juce::AudioProcessorValueTreeState& s) : st (s) {}

    float get (const char* id) const { return st.getRawParameterValue (id)->load(); }
    int   geti (const char* id) const { return (int) std::lround (get (id)); }

    void apply (adm::Params& p) const
    {
        p.inLevelDb   = get ("inLevel");
        p.inImage     = get ("inImage");
        p.sustain     = (adm::Sustain) juce::jlimit (0, 2, geti ("sustain"));
        p.serial      = geti ("mode") == 1;
        p.progMode    = (adm::ProgMode) juce::jlimit (0, 3, geti ("progMode"));
        p.program     = geti ("program");
        p.randomSpeed = get ("randomSpeed");
        p.tapA        = geti ("delayA");
        p.tapB        = geti ("delayB");
        p.revMix      = get ("revMix");
        p.lowEq       = get ("lowEq");
        p.highEq      = get ("highEq");
        p.feedback    = get ("feedback");
        p.delayFactor = get ("delayFactor");
        p.vcoDepth    = get ("vcoDepth");
        p.vcoRate     = get ("vcoRate");
        p.outImage    = get ("outImage");
        p.mix         = get ("mix");
        p.bypass      = get ("bypass") > 0.5f;
        p.outLevelDb  = get ("outLevel");
        p.trim        = get ("trim");
        p.tracking    = get ("tracking");
    }

private:
    juce::AudioProcessorValueTreeState& st;
};

} // namespace admparams
