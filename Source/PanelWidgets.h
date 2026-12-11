// PanelWidgets.h — controls drawn in the style of a 1980 rack-mount effects panel:
// black panel, white silkscreen, black skirted knobs, toggle switches, red LED rows.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

namespace admui {

using namespace juce;

namespace col {
    const Colour panel   { 0xff141414 };
    const Colour silk    { 0xffe9e6dc };
    const Colour silkDim { 0xff9c9a92 };
    const Colour knob    { 0xff0b0b0b };
    const Colour knobHi  { 0xff3a3a3a };
    const Colour led     { 0xffff3a24 };
    const Colour ledOff  { 0xff4a1410 };
}

inline Font silkFont (float h, bool bold = true) { return Font (FontOptions (h, bold ? Font::bold : Font::plain)); }

// Small waveform glyphs used on the MOD FUNCTION selectors and wave switches.
inline void drawGlyph (Graphics& g, const String& name, Rectangle<float> r, float thick = 1.2f)
{
    Path p;
    const float x0 = r.getX(), x1 = r.getRight(), y0 = r.getY(), y1 = r.getBottom(), xm = r.getCentreX();
    if (name == "Sine")
    {
        p.startNewSubPath (x0, r.getCentreY());
        for (int i = 1; i <= 24; ++i)
            p.lineTo (x0 + r.getWidth() * i / 24.0f, r.getCentreY() - std::sin (MathConstants<float>::twoPi * i / 24.0f) * r.getHeight() * 0.5f);
    }
    else if (name == "Saw" || name == "VCO1 Saw" || name == "VCO2 Saw") { p.startNewSubPath (x0, y1); p.lineTo (x0, y0); p.lineTo (x1, y1); }
    else if (name == "Saw Up")  { p.startNewSubPath (x0, y1); p.lineTo (x1, y0); p.lineTo (x1, y1); }
    else if (name == "Square" || name == "VCO1 Pulse" || name == "VCO2 Pulse")
    { p.startNewSubPath (x0, y1); p.lineTo (x0, y0); p.lineTo (xm, y0); p.lineTo (xm, y1); p.lineTo (x1, y1); }
    else
    {
        g.setFont (silkFont (7.5f));
        g.drawText (name, r.withSizeKeepingCentre (44, 10), Justification::centred, false);
        return;
    }
    g.strokePath (p, PathStrokeType (thick));
}

//------------------------------------------------------------------------------
class PanelLookAndFeel : public LookAndFeel_V4
{
public:
    PanelLookAndFeel()
    {
        setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (PopupMenu::backgroundColourId, col::panel);
        setColour (PopupMenu::textColourId, col::silk);
    }

    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override
    {
        const bool stepped = s.getInterval() >= 1.0;
        auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
        const float rad = jmin (r.getWidth(), r.getHeight()) * 0.5f;
        const auto c = r.getCentre();

        // scale ticks (continuous knobs only; selectors draw their own position marks)
        g.setColour (col::silk);
        if (! stepped)
            for (int i = 0; i <= 10; ++i)
            {
                const float a = a0 + (a1 - a0) * i / 10.0f;
                const float r0 = rad * 0.98f, r1 = rad * (i % 5 == 0 ? 1.18f : 1.1f);
                g.drawLine (c.x + r0 * std::sin (a), c.y - r0 * std::cos (a), c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), 1.0f);
            }

        // knurled black cap
        const float kr = rad * 0.86f;
        g.setColour (Colours::black.withAlpha (0.6f));
        g.fillEllipse (c.x - kr + 1.5f, c.y - kr + 2.5f, kr * 2, kr * 2);
        ColourGradient grad (col::knobHi, c.x - kr, c.y - kr, col::knob, c.x + kr, c.y + kr, false);
        g.setGradientFill (grad);
        g.fillEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2);
        g.setColour (Colour (0xff2a2a2a));
        for (int i = 0; i < 36; ++i)
        {
            const float a = MathConstants<float>::twoPi * i / 36.0f;
            g.drawLine (c.x + kr * 0.82f * std::sin (a), c.y - kr * 0.82f * std::cos (a),
                        c.x + kr * std::sin (a), c.y - kr * std::cos (a), 0.8f);
        }
        g.setColour (Colour (0xff1c1c1c));
        g.fillEllipse (c.x - kr * 0.72f, c.y - kr * 0.72f, kr * 1.44f, kr * 1.44f);

        // white pointer line
        const float a = a0 + pos * (a1 - a0);
        g.setColour (col::silk);
        g.drawLine (c.x + kr * 0.15f * std::sin (a), c.y - kr * 0.15f * std::cos (a),
                    c.x + kr * 0.92f * std::sin (a), c.y - kr * 0.92f * std::cos (a), 2.2f);
    }

    void drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float,
                           Slider::SliderStyle, Slider& s) override
    {
        auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const float cx = r.getCentreX();
        const float top = r.getY() + 8, bot = r.getBottom() - 8;
        // tick ladder
        g.setColour (col::silk);
        for (int i = 0; i <= 10; ++i)
        {
            const float yy = top + (bot - top) * i / 10.0f, len = (i % 5 == 0) ? 8.0f : 5.0f;
            g.drawLine (cx - w * 0.5f + 1, yy, cx - w * 0.5f + 1 + len, yy, 1.0f);
            g.drawLine (cx + w * 0.5f - 1 - len, yy, cx + w * 0.5f - 1, yy, 1.0f);
        }
        // slot
        g.setColour (Colours::black);
        g.fillRoundedRectangle (cx - 2.5f, top - 4, 5, bot - top + 8, 2);
        // white cap with black index line
        const float capH = 16, capW = jmin (24.0f, (float) w - 6);
        const float cy = s.isHorizontal() ? r.getCentreY() : pos;
        auto cap = Rectangle<float> (capW, capH).withCentre ({ cx, cy });
        g.setColour (Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (cap.translated (1, 2), 2);
        g.setGradientFill (ColourGradient (Colour (0xfff6f3ea), cap.getX(), cap.getY(), Colour (0xffb9b5aa), cap.getX(), cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 2);
        g.setColour (Colours::black); g.drawLine (cap.getX() + 2, cy, cap.getRight() - 2, cy, 1.6f);
    }

    void drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.5f);
        g.setColour (Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (r.translated (1, 2), 2);
        const bool on = b.getToggleState() || down;
        g.setGradientFill (ColourGradient (on ? Colour (0xffd8d4c8) : Colour (0xfff1eee4), r.getX(), r.getY(),
                                           on ? Colour (0xff8e8a80) : Colour (0xffb5b1a6), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 2);
        if (over) { g.setColour (Colours::white.withAlpha (0.15f)); g.fillRoundedRectangle (r, 2); }
        g.setColour (Colours::black.withAlpha (0.5f)); g.drawRoundedRectangle (r, 2, 1);
    }
    void drawButtonText (Graphics&, TextButton&, bool, bool) override {}
};

//------------------------------------------------------------------------------
// Continuous knob with label + scale captions (e.g. "0","10" or "L","H").
class Knob : public Component
{
public:
    Knob (AudioProcessorValueTreeState& st, const String& id, String labelText, String lo = "0", String hi = "10", String mid = {})
        : label (std::move (labelText)), loText (std::move (lo)), hiText (std::move (hi)), midText (std::move (mid))
    {
        slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
        slider.setPopupDisplayEnabled (true, true, nullptr);
        addAndMakeVisible (slider);
        att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (st, id, slider);
    }
    void resized() override
    {
        auto b = getLocalBounds().withTrimmedBottom (14).reduced (6, 6);
        slider.setBounds (b.withSizeKeepingCentre (jmin (b.getWidth(), b.getHeight()), b.getHeight()));
    }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (col::silk);
        g.setFont (silkFont (8.5f));
        g.drawFittedText (label, getLocalBounds().removeFromBottom (14), Justification::centred, 2, 0.8f);
        g.setFont (silkFont (7.5f, false));
        const auto sb = slider.getBounds().toFloat();
        const auto c = sb.getCentre();
        const float rad = jmin (sb.getWidth(), sb.getHeight()) * 0.5f - 4.0f;
        const float dx = rad * 0.86f, dy = rad * 0.98f;
        g.drawText (loText, Rectangle<float> (c.x - dx - 44, c.y + dy - 5, 44, 10), Justification::centredRight);
        g.drawText (hiText, Rectangle<float> (c.x + dx, c.y + dy - 5, 44, 10), Justification::centredLeft);
        if (midText.isNotEmpty()) g.drawText (midText, Rectangle<float> (44, 9).withCentre ({ c.x, sb.getY() - 1 }), Justification::centred);
        (void) r;
    }
    Slider slider;
private:
    String label, loText, hiText, midText;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att;
};

//------------------------------------------------------------------------------
// Rotary selector switch (stepped) with its positions printed around it.
class Selector : public Component
{
public:
    Selector (AudioProcessorValueTreeState& st, const String& id, String labelText, float spanDegrees = 210.0f)
        : label (std::move (labelText)), span (degreesToRadians (spanDegrees))
    {
        if (auto* p = dynamic_cast<AudioParameterChoice*> (st.getParameter (id))) positions = p->choices;
        else if (auto* pi = dynamic_cast<AudioParameterInt*> (st.getParameter (id)))
            for (int i = pi->getRange().getStart(); i <= pi->getRange().getEnd(); ++i) positions.add (String (i));
        slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (MathConstants<float>::twoPi - span * 0.5f, MathConstants<float>::twoPi + span * 0.5f, true);
        slider.setMouseDragSensitivity (120);
        addAndMakeVisible (slider);
        att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (st, id, slider);
    }
    void resized() override { slider.setBounds (getLocalBounds().withTrimmedBottom (14).reduced (13, 10)); }
    void paint (Graphics& g) override
    {
        g.setColour (col::silk);
        g.setFont (silkFont (8.5f));
        g.drawFittedText (label, getLocalBounds().removeFromBottom (14), Justification::centred, 2, 0.8f);
        const auto sb = slider.getBounds().toFloat();
        const auto c = sb.getCentre();
        const float rad = jmin (sb.getWidth(), sb.getHeight()) * 0.5f;
        const int n = positions.size();
        for (int i = 0; i < n; ++i)
        {
            const float a = (n > 1 ? -span * 0.5f + span * i / (n - 1) : 0.0f);
            g.drawLine (c.x + rad * 0.95f * std::sin (a), c.y - rad * 0.95f * std::cos (a),
                        c.x + rad * 1.12f * std::sin (a), c.y - rad * 1.12f * std::cos (a), 1.0f);
            const auto tc = Point<float> (c.x + rad * 1.42f * std::sin (a), c.y - rad * 1.42f * std::cos (a));
            auto tr = Rectangle<float> (14, 7).withCentre (tc);
            drawGlyph (g, positions[i], tr, 1.0f);
        }
    }
    Slider slider;
private:
    String label; float span; StringArray positions;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att;
};

//------------------------------------------------------------------------------
// Slide switch: white-outlined slot, black actuator, labels to the right.
class SlideSwitch : public Component
{
public:
    SlideSwitch (AudioProcessorValueTreeState& st, const String& id, StringArray labelsIn = {})
        : labels (std::move (labelsIn))
    {
        param = st.getParameter (id);
        if (labels.isEmpty())
            if (auto* p = dynamic_cast<AudioParameterChoice*> (param)) labels = p->choices;
        if (labels.isEmpty()) labels = { "OFF", "ON" };
        att = std::make_unique<ParameterAttachment> (*param, [this] (float) { repaint(); });
        att->sendInitialUpdate();
    }
    int numPos() const { return jmax (2, labels.size()); }
    int index() const { return roundToInt (param->getValue() * (numPos() - 1)); }

    void paint (Graphics& g) override
    {
        auto slot = getLocalBounds().toFloat().removeFromLeft (12).reduced (0, 1);
        g.setColour (col::silk); g.drawRect (slot, 1.0f);
        const float ph = slot.getHeight() / numPos();
        auto act = Rectangle<float> (slot.getX() + 2, slot.getY() + ph * index() + 2, slot.getWidth() - 4, ph - 4);
        g.setGradientFill (ColourGradient (Colour (0xffd9d6cc), act.getX(), act.getY(), Colour (0xff8d8a82), act.getX(), act.getBottom(), false));
        g.fillRect (act);
        g.setColour (Colours::black); g.drawLine (act.getX() + 1, act.getCentreY(), act.getRight() - 1, act.getCentreY(), 1.0f);
        g.setColour (col::silk);
        g.setFont (silkFont (7.5f));
        for (int i = 0; i < labels.size(); ++i)
        {
            auto lr = Rectangle<float> (slot.getRight() + 3, slot.getY() + ph * i, (float) getWidth() - 15, ph);
            if (StringArray { "VCO1 Saw", "VCO1 Pulse", "VCO2 Saw", "VCO2 Pulse" }.contains (labels[i]))
            {
                drawGlyph (g, labels[i], lr.withWidth (10).withSizeKeepingCentre (10, jmin (7.0f, ph - 2)), 1.0f);
                const auto num = labels[i].containsChar ('1') ? "1" : (labels[i].containsChar ('2') ? "2" : "");
                g.drawText (num, lr.withTrimmedLeft (12), Justification::centredLeft);
            }
            else
                g.drawText (labels[i], lr, Justification::centredLeft);
        }
    }
    void mouseDown (const MouseEvent& e) override
    {
        const int pos = jlimit (0, numPos() - 1, (int) (e.position.y / ((float) getHeight() / numPos())));
        const int next = e.position.x <= 14 ? (index() + 1) % numPos() : pos;
        att->setValueAsCompleteGesture ((float) next);
    }
private:
    StringArray labels;
    RangedAudioParameter* param = nullptr;
    std::unique_ptr<ParameterAttachment> att;
};

//------------------------------------------------------------------------------
class Fader : public Component
{
public:
    Fader (AudioProcessorValueTreeState& st, const String& id, String labelText, bool springToCentre = false)
        : label (std::move (labelText)), spring (springToCentre)
    {
        slider.setSliderStyle (Slider::LinearVertical);
        slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        slider.setPopupDisplayEnabled (true, true, nullptr);
        addAndMakeVisible (slider);
        att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (st, id, slider);
        if (spring) slider.onDragEnd = [this] { slider.setValue (0.0, sendNotificationSync); };
    }
    void resized() override { slider.setBounds (getLocalBounds().withTrimmedBottom (label.isEmpty() ? 0 : 22)); }
    void paint (Graphics& g) override
    {
        g.setColour (col::silk); g.setFont (silkFont (7.5f));
        g.drawFittedText (label, getLocalBounds().removeFromBottom (22).expanded (2, 0), Justification::centredTop, 2, 1.0f);
    }
    Slider slider;
private:
    String label; bool spring;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att;
};

//------------------------------------------------------------------------------
class PanelButton : public Component
{
public:
    PanelButton (AudioProcessorValueTreeState& st, const String& id, String labelText, bool momentary)
        : label (std::move (labelText))
    {
        button.setClickingTogglesState (! momentary);
        addAndMakeVisible (button);
        att = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (st, id, button);
        if (momentary)
        {
            button.onStateChange = [this] { const bool d = button.isDown(); if (d != button.getToggleState()) button.setToggleState (d, sendNotificationSync); };
        }
    }
    void resized() override { button.setBounds (getLocalBounds().removeFromTop (getHeight() - 14).withSizeKeepingCentre (24, 24)); }
    void paint (Graphics& g) override
    {
        g.setColour (col::silk); g.setFont (silkFont (7.5f));
        g.drawFittedText (label, getLocalBounds().removeFromBottom (14), Justification::centred, 2, 0.8f);
    }
    TextButton button;
private:
    String label;
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> att;
};


//------------------------------------------------------------------------------
// DELAY A / B range: a centre-off toggle (left = down, right = up) driving a row
// of 8 LEDs, with the x4 legend above and the x1 legend below (as on the panel).
class DelayRange : public Component
{
public:
    DelayRange (AudioProcessorValueTreeState& st, const String& id, String nameIn, StringArray x4In, StringArray x1In)
        : name (std::move (nameIn)), x4 (std::move (x4In)), x1 (std::move (x1In))
    {
        param = st.getParameter (id);
        att = std::make_unique<ParameterAttachment> (*param, [this] (float) { repaint(); });
        att->sendInitialUpdate();
    }
    int index() const { return roundToInt (param->convertFrom0to1 (param->getValue())); }
    void step (int d) { att->setValueAsCompleteGesture ((float) jlimit (0, 7, index() + d)); }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        // toggle bat
        auto tog = r.removeFromLeft (46.f);
        const auto c = tog.getCentre();
        g.setColour (col::silk); g.setFont (silkFont (13.f));
        g.drawText (name, tog.withWidth (14).withX (tog.getX()), Justification::centred);
        auto bez = Rectangle<float> (22, 22).withCentre ({ c.x + 8, c.y });
        g.setGradientFill (ColourGradient (Colour (0xffd0d0d0), bez.getX(), bez.getY(), Colour (0xff6a6a6a), bez.getRight(), bez.getBottom(), false));
        g.fillEllipse (bez);
        const float lean = held < 0 ? -1.f : (held > 0 ? 1.f : 0.f);
        g.setColour (Colour (0xffe8e8e8));
        g.drawLine (bez.getCentreX(), bez.getCentreY(), bez.getCentreX() + lean * 11.f, bez.getCentreY() - (lean == 0 ? 0.f : 3.f), 5.f);
        g.setColour (Colours::black); g.fillEllipse (bez.withSizeKeepingCentre (6, 6));
        g.setColour (col::silkDim); g.setFont (silkFont (7.5f));
        g.drawText ("<", bez.translated (-15, 0).withWidth (8), Justification::centred);
        g.drawText (">", bez.translated (17, 0).withWidth (8), Justification::centred);

        // LED row with legends
        r.removeFromLeft (8);
        const float cell = r.getWidth() / 8.f;
        const int sel = index();
        g.setFont (silkFont (8.5f, false));
        for (int i = 0; i < 8; ++i)
        {
            auto col_ = Rectangle<float> (r.getX() + cell * i, r.getY(), cell, r.getHeight());
            g.setColour (col::silk);
            g.drawText (x4[i], col_.withHeight (12), Justification::centred);
            g.drawText (x1[i], col_.withY (col_.getBottom() - 12).withHeight (12), Justification::centred);
            auto led = Rectangle<float> (10, 10).withCentre (col_.getCentre());
            const bool on = i == sel;
            if (on) { g.setColour (col::led.withAlpha (0.35f)); g.fillEllipse (led.expanded (3)); }
            g.setColour (on ? col::led : col::ledOff); g.fillEllipse (led);
        }
        g.setColour (col::silkDim); g.setFont (silkFont (7.f));
        g.drawText ("(X4)", Rectangle<float> (r.getX() - 34, r.getY(), 30, 12), Justification::centredRight);
        g.drawText ("(X1)", Rectangle<float> (r.getX() - 34, r.getBottom() - 12, 30, 12), Justification::centredRight);
    }
    void mouseDown (const MouseEvent& e) override
    {
        if (e.position.x < 46.f) { held = e.position.x < 31.f ? -1 : 1; step (held); repaint(); return; }
        const float cell = ((float) getWidth() - 54.f) / 8.f;
        att->setValueAsCompleteGesture ((float) jlimit (0, 7, (int) ((e.position.x - 54.f) / cell)));
    }
    void mouseUp (const MouseEvent&) override { held = 0; repaint(); }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override { step (w.deltaY > 0 ? 1 : -1); }
private:
    String name; StringArray x4, x1;
    RangedAudioParameter* param = nullptr;
    std::unique_ptr<ParameterAttachment> att;
    int held = 0;
};

//------------------------------------------------------------------------------
// Small screwdriver trimmer (rear panel / internal trims).
class Trimmer : public Knob
{
public:
    using Knob::Knob;
};

} // namespace admui
