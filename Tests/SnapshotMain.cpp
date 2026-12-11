// Renders the editor to a PNG (for README / visual checks):  ADM2Snapshot out.png [scale]
// Also runs a processBlock smoke test through the real plugin wrapper.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "adm2_panel.png");
    const float scale = argc > 2 ? (float) std::atof (argv[2]) : 1.0f;

    ADM2Processor proc;
    proc.prepareToPlay (48000.0, 512);
    {   // smoke test: a tone through processBlock must come back (mix = DELAY)
        proc.apvts.getParameter ("mix")->setValueNotifyingHost (1.0f);
        proc.apvts.getParameter ("feedback")->setValueNotifyingHost (0.8f);
        proc.apvts.getParameter ("progMode")->setValueNotifyingHost (1.0f / 3.0f);
        juce::AudioBuffer<float> buf (2, 512);
        double sum = 0; int t = 0;
        for (int b = 0; b < 200; ++b)
        {
            for (int i = 0; i < 512; ++i, ++t)
                buf.setSample (0, i, b < 20 ? 0.25f * std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * t / 48000.0) : 0.0f),
                buf.setSample (1, i, buf.getSample (0, i));
            juce::MidiBuffer midi;
            proc.processBlock (buf, midi);
            if (b >= 20) sum += buf.getRMSLevel (0, 0, 512);
        }
        std::printf ("processBlock smoke test: mean tail RMS %.5f %s, latency %d samples\n",
                     sum / 180, sum > 0.001 ? "OK" : "SILENT!", proc.getLatencySamples());
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setSize (ADM2Panel::baseW, ADM2Panel::baseH);

    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scale);
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("wrote %s (%dx%d)\n", out.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
    return 0;
}
