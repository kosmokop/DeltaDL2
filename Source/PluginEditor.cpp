#include "PluginEditor.h"

using namespace juce;
using namespace admui;

namespace
{
    constexpr int topY = 36, knobY = 150, botY = 262;
}

template <typename T, typename... A>
T& ADM2Panel::add (Rectangle<int> b, A&&... a)
{
    auto c = std::make_unique<T> (std::forward<A> (a)...);
    auto& ref = *c;
    c->setBounds (b);
    addAndMakeVisible (*c);
    controls.push_back (std::move (c));
    return ref;
}

void ADM2Panel::knob (int x, int y, const String& id, const String& label, String lo, String hi, String mid, int size)
{
    add<Knob> ({ x - size / 2 - 18, y - size / 2, size + 36, size + 8 }, proc.apvts, id, label, lo, hi, mid);
}

void ADM2Panel::sel (int x, int y, const String& id, const String& label, float span)
{
    add<Selector> ({ x - 56, y - 40, 112, 86 }, proc.apvts, id, label, span);
}

ADM2Panel::ADM2Panel (ADM2Processor& p) : proc (p)
{
    const String aob = String::fromUTF8 ("A\xc3\x98" "B");
    setLookAndFeel (&lnf);
    setSize (baseW, baseH);

    // ---------------- HEADROOM (LEDs only; drawn in paint)
    groups.push_back ({ { 52, topY, 118, 210 }, "HEADROOM" });
    for (int i = 0; i < 4; ++i)
    {
        peakLeds[(size_t) i] = Rectangle<float> (78, 96 + 30.f * i, 12, 12);
        slewLeds[(size_t) i] = Rectangle<float> (134, 96 + 30.f * i, 12, 12);
    }

    // ---------------- INPUT
    groups.push_back ({ { 178, topY, 176, 210 }, "INPUT" });
    knob (222, knobY, "inLevel", "LEVEL", "-24", "+12", "0");
    knob (310, knobY, "inImage", "IMAGE", "NORM", "REV", aob);

    // ---------------- PROGRAM
    groups.push_back ({ { 362, topY, 300, 210 }, "PROGRAM" });
    add<SlideSwitch> ({ 378, 82, 64, 54 }, proc.apvts, "sustain", StringArray { "OFF", "ON", "SAMPLE" });
    add<SlideSwitch> ({ 378, 170, 70, 38 }, proc.apvts, "mode", StringArray { "PARALLEL", "SERIAL" });
    for (int i = 0; i < 4; ++i) progLeds[(size_t) i] = Rectangle<float> (470, 84 + 28.f * i, 11, 11);
    sustainLed = Rectangle<float> (430, 70, 8, 8);
    sel (556, 104, "progMode", "REVERB", 150);
    sel (628, 186, "program", "HOLD PROG", 300);
    knob (548, 196, "randomSpeed", "RANDOM", "SLOW", "FAST", {}, 54);

    // ---------------- DELAY
    groups.push_back ({ { 670, topY, 330, 210 }, "DELAY (ms)" });
    add<DelayRange> ({ 682, 70, 310, 62 }, proc.apvts, "delayA", "A",
                     StringArray { "2", "8", "16", "32", "60", "88", "120", "152" },
                     StringArray { ".5", "2", "4", "8", "15", "22", "30", "38" });
    add<DelayRange> ({ 682, 160, 310, 62 }, proc.apvts, "delayB", "B",
                     StringArray { "1", "4", "12", "20", "36", "60", "72", "88" },
                     StringArray { ".25", "1", "3", "5", "9", "15", "18", "22" });

    // ---------------- REVERBERATION
    groups.push_back ({ { 1008, topY, 330, 210 }, "REVERBERATION" });
    knob (1050, knobY, "revMix", "REVERB MIX", "SHORT", "LONG", "EQUAL");
    knob (1130, knobY, "lowEq", "LOW EQ", "CUT", "FLAT");
    knob (1210, knobY, "highEq", "HIGH EQ", "CUT", "FLAT");
    knob (1292, knobY, "feedback", "FEEDBACK", "MAX-", "MAX+", "0");

    // ---------------- TIME BASE GENERATOR
    groups.push_back ({ { 1346, topY, 248, 116 }, "TIME BASE GENERATOR" });
    knob (1388, 82, "delayFactor", "DELAY FACTOR", "X1", "X4", {}, 62);
    knob (1470, 82, "vcoDepth", "VCO DEPTH", "0", "MAX", {}, 62);
    knob (1552, 82, "vcoRate", "VCO RATE", "0", "10Hz", {}, 62);

    // ---------------- OUTPUT
    groups.push_back ({ { 1346, 156, 248, 106 }, "OUTPUT" });
    knob (1388, 198, "outImage", "IMAGE", "NORM", "REV", aob, 62);
    knob (1470, 198, "mix", "MIX", "SRC", "DLY", "EQUAL", 62);
    add<PanelButton> ({ 1528, 180, 48, 50 }, proc.apvts, "bypass", "BYPASS", false);
    bypassLed = Rectangle<float> (1572, 172, 9, 9);

    // ---------------- REAR PANEL / CALIBRATION strip
    knob (250, botY + 52, "outLevel", "OUTPUT LEVEL", "-24", "+14", "0", 58);
    knob (360, botY + 52, "trim", "CODEC TRIM", "MIN", "MAX", {}, 58);
    knob (470, botY + 52, "tracking", "DEC TRACKING", "MATCH", "DRAWN", {}, 58);

    startTimerHz (30);
}

ADM2Panel::~ADM2Panel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void ADM2Panel::timerCallback()
{
    const float pk = proc.peakDb.load(), sl = proc.slewDb.load();
    shownPeak = jmax (pk, shownPeak - 3.0f);   // ~90 dB/s fall
    shownSlew = jmax (sl, shownSlew - 3.0f);
    shownProg = proc.programShown.load();
    shownBypass = proc.apvts.getRawParameterValue ("bypass")->load() > 0.5f;
    shownSustain = proc.sustainLit.load();
    repaint();
}

void ADM2Panel::paint (Graphics& g)
{
    // panel + rack ears
    g.fillAll (Colour (0xff0e0e0e));
    {
        auto face = getLocalBounds().toFloat().reduced (36, 6).withTrimmedBottom (110);
        g.setGradientFill (ColourGradient (Colour (0xff1c1c1c), face.getX(), face.getY(), Colour (0xff0b0b0b), face.getX(), face.getBottom(), false));
        g.fillRoundedRectangle (face, 4);
        g.setColour (Colour (0xff2c2c2c)); g.drawRoundedRectangle (face, 4, 1.2f);
        for (float x : { 18.f, (float) baseW - 18.f })
            for (float y : { 50.f, 214.f })
            {
                g.setColour (Colour (0xff2a2a2a)); g.fillRoundedRectangle (x - 9, y - 6, 18, 12, 6);
                g.setColour (Colours::black);      g.fillRoundedRectangle (x - 7, y - 4, 14, 8, 4);
            }
    }

    // top-left caption, as on the panel
    g.setColour (col::silk);
    g.setFont (silkFont (13.0f).withExtraKerningFactor (0.18f));
    g.drawText ("- ADAPTIVE DELTA MODULATION -", Rectangle<int> (52, 12, 330, 18), Justification::centredLeft);

    // group brackets
    for (auto& gr : groups)
    {
        auto r = gr.r.toFloat();
        g.setColour (col::silk);
        g.setFont (silkFont (10.5f).withExtraKerningFactor (0.08f));
        const float tw = (float) GlyphArrangement::getStringWidthInt (g.getCurrentFont(), gr.title) + 14.0f;
        const float yb = r.getBottom() - 6;
        g.drawLine (r.getX() + 4, yb - 6, r.getX() + 4, yb, 1.0f);
        g.drawLine (r.getRight() - 4, yb - 6, r.getRight() - 4, yb, 1.0f);
        g.drawLine (r.getX() + 4, yb, r.getCentreX() - tw / 2, yb, 1.0f);
        g.drawLine (r.getCentreX() + tw / 2, yb, r.getRight() - 4, yb, 1.0f);
        g.drawText (gr.title, Rectangle<float> (r.getCentreX() - tw / 2, yb - 7, tw, 14), Justification::centred);
    }

    auto led = [&] (Rectangle<float> r, bool on)
    {
        if (on) { g.setColour (col::led.withAlpha (0.35f)); g.fillEllipse (r.expanded (3)); }
        g.setColour (on ? col::led : col::ledOff); g.fillEllipse (r);
    };

    // HEADROOM: two columns, 0/10/20/40 dB
    {
        const float thr[4] { 0.f, -10.f, -20.f, -40.f };
        g.setColour (col::silk);
        g.setFont (silkFont (8.5f));
        g.drawText ("dB", Rectangle<float> (98, 70, 30, 12), Justification::centred);
        for (int i = 0; i < 4; ++i)
        {
            led (peakLeds[(size_t) i], shownPeak >= thr[i]);
            led (slewLeds[(size_t) i], shownSlew >= thr[i]);
            g.setColour (col::silk);
            g.drawText (String ((int) -thr[i]), Rectangle<float> (98, peakLeds[(size_t) i].getY(), 30, 12), Justification::centred);
        }
        g.drawText ("PEAK", Rectangle<float> (62, 214, 44, 12), Justification::centred);
        g.drawText ("SLEW", Rectangle<float> (118, 214, 44, 12), Justification::centred);
    }

    // PROGRAM: binary counter LEDs 8 4 2 1 + sustain lamp
    {
        g.setColour (col::silk); g.setFont (silkFont (8.5f));
        const int bits[4] { 8, 4, 2, 1 };
        for (int i = 0; i < 4; ++i)
        {
            led (progLeds[(size_t) i], (shownProg & bits[i]) != 0);
            g.setColour (col::silk);
            g.drawText (String (bits[i]), Rectangle<float> (482, progLeds[(size_t) i].getY() - 1, 16, 12), Justification::centred);
        }
        g.drawText ("SUSTAIN", Rectangle<float> (372, 54, 60, 12), Justification::centredLeft);
        g.drawText ("MODE", Rectangle<float> (378, 152, 50, 12), Justification::centredLeft);
        led (sustainLed, shownSustain);
    }

    led (bypassLed, shownBypass);

    // brand badge (in place of the original maker's logo)
    {
        auto badge = Rectangle<float> (1300, 12, 294, 18);
        g.setColour (col::silk);
        g.setFont (silkFont (12.5f).withExtraKerningFactor (0.14f));
        g.drawText ("ALIEN ENTERPRISE   ADM-2", badge, Justification::centredRight);
    }

    // rear-panel strip
    {
        auto strip = Rectangle<float> (36, (float) baseH - 104, (float) baseW - 72, 96);
        g.setColour (Colour (0xff1a1a1a)); g.fillRoundedRectangle (strip, 4);
        g.setColour (Colour (0xff2c2c2c)); g.drawRoundedRectangle (strip, 4, 1.0f);
        g.setColour (col::silkDim);
        g.setFont (silkFont (9.5f).withExtraKerningFactor (0.1f));
        g.drawText ("REAR PANEL / INTERNAL TRIMS", Rectangle<float> (52, strip.getY() + 6, 180, 14), Justification::centredLeft);
        g.setFont (silkFont (8.5f, false));
        g.drawFittedText ("CODEC TRIM sets the idle step size of all seven ADM codecs (RT9/RT15-style trims).\n"
                          "DEC TRACKING: MATCH = decoders track the encoder (flat response, as specified);\n"
                          "DRAWN = step-size loading exactly as the schematic draws it (breathing, LF lift, unstable regen).",
                          Rectangle<int> (540, (int) strip.getY() + 18, 1000, 60), Justification::centredLeft, 3);
    }
}

//==============================================================================
ADM2Editor::ADM2Editor (ADM2Processor& p)
    : AudioProcessorEditor (&p), panel (p)
{
    addAndMakeVisible (panel);
    setResizable (true, true);
    setResizeLimits (ADM2Panel::baseW / 2, ADM2Panel::baseH / 2, ADM2Panel::baseW * 2, ADM2Panel::baseH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) ADM2Panel::baseW / ADM2Panel::baseH);
    setSize (ADM2Panel::baseW * 3 / 4, ADM2Panel::baseH * 3 / 4);
}

void ADM2Editor::resized()
{
    const float s = (float) getWidth() / (float) ADM2Panel::baseW;
    panel.setTransform (AffineTransform::scale (s));
}
