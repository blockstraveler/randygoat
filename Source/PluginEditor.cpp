#include "PluginEditor.h"

namespace
{
namespace Colours
{
    const juce::Colour enclosureTop    { 0xff2f4a3c };   // deep green powder coat
    const juce::Colour enclosureBottom { 0xff1e3128 };
    const juce::Colour ink             { 0xfff1e6c8 };   // cream print
    const juce::Colour inkDim          { 0xffb9ad8e };
    const juce::Colour knob            { 0xff141414 };
    const juce::Colour chrome          { 0xffd9dde0 };
    const juce::Colour ledRed          { 0xffff3b2f };
    const juce::Colour panel           { 0xff15241d };
}

constexpr int kWidth  = 480;
constexpr int kHeight = 620;

// Centres of the controls on the enclosure.
const juce::Point<int> kVolumePos { 92, 214 };
const juce::Point<int> kMixPos    { 92, 334 };
const juce::Point<int> kLpfPos    { 92, 454 };
const juce::Point<int> kFreqPos   { 250, 300 };
const juce::Point<int> kWavePos   { 392, 210 };
const juce::Point<int> kRangePos  { 392, 296 };
const juce::Point<int> kLedPos    { 250, 476 };
const juce::Point<int> kFootPos   { 380, 500 };
constexpr int kSmallKnob = 74;
constexpr int kBigKnob   = 150;

juce::Font printFont (float height, bool bold = true)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain)).withExtraKerningFactor (0.18f);
}

void drawLabel (juce::Graphics& g, const juce::String& text, juce::Point<int> centre, float height = 12.0f,
                juce::Colour colour = Colours::ink)
{
    g.setColour (colour);
    g.setFont (printFont (height));
    g.drawText (text, juce::Rectangle<int> (200, 20).withCentre (centre), juce::Justification::centred, false);
}

void drawScrew (juce::Graphics& g, juce::Point<float> c)
{
    const float r = 7.0f;
    g.setGradientFill (juce::ColourGradient (Colours::chrome, c.x - r, c.y - r, juce::Colour (0xff6d7275), c.x + r, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawLine (c.x - r * 0.7f, c.y - r * 0.7f, c.x + r * 0.7f, c.y + r * 0.7f, 1.6f);
    g.drawLine (c.x - r * 0.7f, c.y + r * 0.7f, c.x + r * 0.7f, c.y - r * 0.7f, 1.6f);
}
} // namespace

//==============================================================================
PedalLookAndFeel::PedalLookAndFeel()
{
    setColour (juce::BubbleComponent::backgroundColourId, Colours::panel);
    setColour (juce::BubbleComponent::outlineColourId, Colours::inkDim);
    setColour (juce::TooltipWindow::backgroundColourId, Colours::panel);
    setColour (juce::TooltipWindow::textColourId, Colours::ink);
    setColour (juce::TooltipWindow::outlineColourId, Colours::inkDim);
    setColour (juce::ComboBox::textColourId, Colours::ink);
    setColour (juce::ComboBox::arrowColourId, Colours::ink);
    setColour (juce::PopupMenu::backgroundColourId, Colours::panel);
    setColour (juce::PopupMenu::textColourId, Colours::ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Colours::enclosureTop.brighter (0.3f));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::Slider::textBoxTextColourId, Colours::ink);
}

void PedalLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                         float startAngle, float endAngle, juce::Slider&)
{
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat();
    const float size   = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto  centre = bounds.getCentre();
    const float radius = size * 0.5f;
    const float angle  = startAngle + pos * (endAngle - startAngle);

    // Scale: 11 ticks round the knob, printed on the enclosure.
    g.setColour (Colours::inkDim);
    for (int i = 0; i <= 10; ++i)
    {
        const float a = startAngle + (float) i / 10.0f * (endAngle - startAngle);
        const auto p1 = centre.getPointOnCircumference (radius * 0.86f, a);
        const auto p2 = centre.getPointOnCircumference (radius * (i % 5 == 0 ? 0.99f : 0.94f), a);
        g.drawLine ({ p1, p2 }, i % 5 == 0 ? 1.8f : 1.0f);
    }

    const float kr = radius * 0.76f;

    // Shadow, skirt, cap.
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (centre.x - kr + 2.5f, centre.y - kr + 4.0f, kr * 2, kr * 2);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3a3a), centre.x, centre.y - kr,
                                             Colours::knob, centre.x, centre.y + kr, false));
    g.fillEllipse (centre.x - kr, centre.y - kr, kr * 2, kr * 2);

    // Knurled edge.
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    for (int i = 0; i < 48; ++i)
    {
        const float a = (float) i / 48.0f * juce::MathConstants<float>::twoPi;
        g.drawLine ({ centre.getPointOnCircumference (kr * 0.84f, a), centre.getPointOnCircumference (kr * 0.99f, a) }, 1.0f);
    }

    const float cr = kr * 0.78f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4a4a), centre.x - cr, centre.y - cr,
                                             juce::Colour (0xff101010), centre.x + cr, centre.y + cr, true));
    g.fillEllipse (centre.x - cr, centre.y - cr, cr * 2, cr * 2);

    // Pointer.
    g.setColour (juce::Colours::white);
    g.drawLine ({ centre.getPointOnCircumference (kr * 0.25f, angle), centre.getPointOnCircumference (kr * 0.92f, angle) },
                juce::jmax (2.0f, size * 0.028f));
}

void PedalLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                         juce::Slider::SliderStyle, juce::Slider&)
{
    // An expression-pedal treadle seen from above: a slot with a cream travel bar.
    const auto r = juce::Rectangle<int> (x, y, w, h).toFloat();
    const auto track = r.withSizeKeepingCentre (r.getWidth(), 8.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (track, 4.0f);
    g.setColour (Colours::ink.withAlpha (0.8f));
    g.fillRoundedRectangle (track.withRight (pos).reduced (1.5f), 3.0f);

    const auto thumb = juce::Rectangle<float> (14.0f, 24.0f).withCentre ({ pos, r.getCentreY() });
    g.setGradientFill (juce::ColourGradient (Colours::chrome, thumb.getX(), thumb.getY(),
                                             juce::Colour (0xff7a7f83), thumb.getRight(), thumb.getBottom(), false));
    g.fillRoundedRectangle (thumb, 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (thumb, 3.0f, 1.0f);
}

void PedalLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    const auto r = juce::Rectangle<int> (w, h).toFloat().reduced (0.5f);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (Colours::inkDim);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);

    juce::Path arrow;
    const float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (Colours::ink);
    g.fillPath (arrow);
}

juce::Font PedalLookAndFeel::getComboBoxFont (juce::ComboBox&) { return printFont (12.0f); }

juce::Label* PedalLookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (printFont (11.0f, false));
    return l;
}

//==============================================================================
void ToggleSwitch::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto c = getLocalBounds().toFloat().getCentre();

    // Hex nut.
    juce::Path nut;
    nut.addPolygon (c, 6, 15.0f, juce::MathConstants<float>::pi / 6.0f);
    g.setGradientFill (juce::ColourGradient (Colours::chrome, c.x - 15, c.y - 15, juce::Colour (0xff60666a), c.x + 15, c.y + 15, false));
    g.fillPath (nut);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.strokePath (nut, juce::PathStrokeType (1.0f));

    g.setColour (juce::Colour (0xff2a2d2f));
    g.fillEllipse (c.x - 7, c.y - 7, 14, 14);

    // The bat leans towards the selected side (left = off, right = on).
    const float dir = getToggleState() ? 1.0f : -1.0f;
    const juce::Point<float> tip { c.x + dir * 20.0f, c.y - 6.0f };
    juce::Path bat;
    bat.startNewSubPath (c);
    bat.lineTo (tip);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.strokePath (bat, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                  juce::AffineTransform::translation (2.0f, 3.0f));
    g.setGradientFill (juce::ColourGradient (juce::Colours::white, tip.x, tip.y - 4, juce::Colour (0xff8a9094), c.x, c.y + 4, false));
    g.strokePath (bat, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.fillEllipse (tip.x - 4.5f, tip.y - 4.5f, 9.0f, 9.0f);

    if (highlighted)
    {
        g.setColour (Colours::ink.withAlpha (0.15f));
        g.drawEllipse (getLocalBounds().toFloat().reduced (2.0f), 1.0f);
    }
}

void FootSwitch::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto b = getLocalBounds().toFloat().reduced (4.0f);
    const auto c = b.getCentre();
    const float r = b.getWidth() * 0.5f;

    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (b.translated (2.0f, 4.0f));

    // Threaded collar and nut.
    g.setGradientFill (juce::ColourGradient (Colours::chrome, c.x - r, c.y - r, juce::Colour (0xff5a5f63), c.x + r, c.y + r, false));
    g.fillEllipse (b);
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    for (int i = 0; i < 3; ++i)
        g.drawEllipse (b.reduced (r * (0.12f + 0.07f * (float) i)), 1.0f);

    // Plunger.
    const float pr = r * (down ? 0.40f : 0.44f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white, c.x - pr, c.y - pr, juce::Colour (0xff7d8286), c.x + pr, c.y + pr, true));
    g.fillEllipse (c.x - pr, c.y - pr, pr * 2, pr * 2);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.drawEllipse (c.x - pr, c.y - pr, pr * 2, pr * 2, 1.0f);

    if (highlighted)
    {
        g.setColour (Colours::ink.withAlpha (0.2f));
        g.drawEllipse (b, 1.5f);
    }
}

//==============================================================================
RandyGoatEditor::RandyGoatEditor (RandyGoatProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lnf);

    setupKnob (volume, "VOLUME - output level. Unity gain at noon, lots more above it.");
    setupKnob (mix,    "MIX - fully dry to fully wet.");
    setupKnob (lpf,    "LPF - cutoff of the low-pass filter on the modulated signal only.");
    setupKnob (freq,   "FREQ - oscillator frequency within the LO/HI range.");

    waveSwitch.setTooltip ("SQ / SI - square or sine wave into the multiplier.");
    rangeSwitch.setTooltip ("LO / HI - LO: 0.5 Hz - 45 Hz (tremolo, chop). HI: 18 Hz - 2.4 kHz (bells, tuned intervals).");
    footSwitch.setTooltip ("Bypass (true bypass). The LED is lit when the effect is on.");
    addAndMakeVisible (waveSwitch);
    addAndMakeVisible (rangeSwitch);
    addAndMakeVisible (footSwitch);

    expression.setSliderStyle (juce::Slider::LinearHorizontal);
    expression.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    expression.setPopupDisplayEnabled (true, true, this);
    expression.setTooltip ("Expression pedal on the CV jack: heel = knob setting, toe = top of the range.");
    addAndMakeVisible (expression);

    expTarget.addItemList ({ "OFF", "FREQ", "LPF", "FREQ + LPF" }, 1);
    expTarget.setTooltip ("What the expression pedal sweeps (the internal micro-switches).");
    addAndMakeVisible (expTarget);

    auto& s = processor.apvts;
    volumeAtt = std::make_unique<SliderAttachment> (s, ParamIDs::volume, volume);
    mixAtt    = std::make_unique<SliderAttachment> (s, ParamIDs::mix, mix);
    lpfAtt    = std::make_unique<SliderAttachment> (s, ParamIDs::lpf, lpf);
    freqAtt   = std::make_unique<SliderAttachment> (s, ParamIDs::freq, freq);
    expAtt    = std::make_unique<SliderAttachment> (s, ParamIDs::exp, expression);
    waveAtt   = std::make_unique<ButtonAttachment> (s, ParamIDs::sine, waveSwitch);
    rangeAtt  = std::make_unique<ButtonAttachment> (s, ParamIDs::rangeHi, rangeSwitch);
    bypassAtt = std::make_unique<ButtonAttachment> (s, ParamIDs::bypass, footSwitch);
    expTargetAtt = std::make_unique<ComboAttachment> (s, ParamIDs::expDest, expTarget);

    setSize (kWidth, kHeight);
    timerCallback();
    startTimerHz (20);
}

RandyGoatEditor::~RandyGoatEditor()
{
    setLookAndFeel (nullptr);
}

void RandyGoatEditor::setupKnob (juce::Slider& s, const juce::String& tooltip)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    s.setPopupDisplayEnabled (true, true, this);
    s.setVelocityBasedMode (false);
    s.setMouseDragSensitivity (220);
    s.setTooltip (tooltip);
    addAndMakeVisible (s);
}

void RandyGoatEditor::timerCallback()
{
    const auto hz = processor.displayOscHz.load();
    juce::String text;
    if (hz >= 1000.0f)     text = juce::String (hz / 1000.0f, 2) + " kHz";
    else if (hz >= 100.0f) text = juce::String (juce::roundToInt (hz)) + " Hz";
    else if (hz >= 10.0f)  text = juce::String (hz, 1) + " Hz";
    else                   text = juce::String (hz, 2) + " Hz";

    const bool on = ! footSwitch.getToggleState();
    if (text != readout || on != ledOn)
    {
        readout = text;
        ledOn = on;
        repaint();
    }
}

void RandyGoatEditor::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    // Background behind the enclosure.
    g.fillAll (juce::Colour (0xff0d0f0e));

    // Enclosure.
    const auto box = bounds.reduced (10.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (box.translated (0.0f, 4.0f), 22.0f);
    g.setGradientFill (juce::ColourGradient (Colours::enclosureTop, box.getX(), box.getY(),
                                             Colours::enclosureBottom, box.getRight(), box.getBottom(), false));
    g.fillRoundedRectangle (box, 22.0f);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawRoundedRectangle (box.reduced (1.0f), 21.0f, 1.5f);

    for (auto p : { juce::Point<float> (box.getX() + 22, box.getY() + 22), juce::Point<float> (box.getRight() - 22, box.getY() + 22),
                    juce::Point<float> (box.getX() + 22, box.getBottom() - 22), juce::Point<float> (box.getRight() - 22, box.getBottom() - 22) })
        drawScrew (g, p);

    // CV strip along the top edge, where the jacks are.
    const auto strip = juce::Rectangle<float> (40.0f, 34.0f, (float) kWidth - 80.0f, 70.0f);
    g.setColour (Colours::panel.withAlpha (0.7f));
    g.fillRoundedRectangle (strip, 8.0f);
    g.setColour (Colours::inkDim.withAlpha (0.5f));
    g.drawRoundedRectangle (strip, 8.0f, 1.0f);
    g.setColour (Colours::ink);
    g.setFont (printFont (11.0f));
    g.drawText ("CV / EXP", strip.withTrimmedLeft (14.0f).withHeight (24.0f).translated (0.0f, 4.0f), juce::Justification::centredLeft);
    g.setColour (Colours::inkDim);
    g.setFont (printFont (9.0f, false));
    g.drawText ("HEEL", juce::Rectangle<float> (60.0f, 82.0f, 60.0f, 14.0f), juce::Justification::centredLeft);
    g.drawText ("TOE", juce::Rectangle<float> (232.0f, 82.0f, 60.0f, 14.0f), juce::Justification::centredRight);
    g.drawText ("TARGET", juce::Rectangle<float> (310.0f, 38.0f, 120.0f, 14.0f), juce::Justification::centredLeft);

    // Knob legends.
    drawLabel (g, "VOLUME", kVolumePos.translated (0, kSmallKnob / 2 + 12));
    drawLabel (g, "MIX",    kMixPos.translated (0, kSmallKnob / 2 + 12));
    drawLabel (g, "LPF",    kLpfPos.translated (0, kSmallKnob / 2 + 12));
    drawLabel (g, "FREQ",   kFreqPos.translated (0, kBigKnob / 2 + 14), 14.0f);

    // Oscillator readout under FREQ.
    const auto readoutBox = juce::Rectangle<float> (112.0f, 24.0f).withCentre (kFreqPos.translated (0, kBigKnob / 2 + 40).toFloat());
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (readoutBox, 5.0f);
    g.setColour (juce::Colour (0xffffb347));
    g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 14.0f, juce::Font::bold)));
    g.drawText (readout, readoutBox, juce::Justification::centred);

    // Switch legends.
    drawLabel (g, "SQ", kWavePos.translated (-38, 0), 11.0f);
    drawLabel (g, "SI", kWavePos.translated (38, 0), 11.0f);
    drawLabel (g, "LO", kRangePos.translated (-38, 0), 11.0f);
    drawLabel (g, "HI", kRangePos.translated (38, 0), 11.0f);

    // LED.
    const auto led = kLedPos.toFloat();
    if (ledOn)
    {
        g.setGradientFill (juce::ColourGradient (Colours::ledRed.withAlpha (0.55f), led.x, led.y,
                                                 Colours::ledRed.withAlpha (0.0f), led.x + 26.0f, led.y, true));
        g.fillEllipse (led.x - 26.0f, led.y - 26.0f, 52.0f, 52.0f);
    }
    g.setColour (juce::Colour (0xff8a8f92));
    g.fillEllipse (led.x - 10.0f, led.y - 10.0f, 20.0f, 20.0f);
    g.setGradientFill (juce::ColourGradient (ledOn ? juce::Colour (0xffffc2b8) : juce::Colour (0xff5a1a16), led.x - 3.0f, led.y - 3.0f,
                                             ledOn ? Colours::ledRed : juce::Colour (0xff2a0b09), led.x + 6.0f, led.y + 6.0f, true));
    g.fillEllipse (led.x - 6.5f, led.y - 6.5f, 13.0f, 13.0f);

    // Name plate.
    g.setColour (Colours::ink);
    g.setFont (printFont (26.0f));
    g.drawText ("RANDYGOAT", juce::Rectangle<int> (40, 530, 240, 30), juce::Justification::centredLeft);
    g.setColour (Colours::inkDim);
    g.setFont (printFont (11.0f, false));
    g.drawText ("RING MODULATOR  -  RM", juce::Rectangle<int> (42, 560, 240, 16), juce::Justification::centredLeft);
}

void RandyGoatEditor::resized()
{
    const auto place = [] (juce::Component& c, juce::Point<int> centre, int size)
    {
        c.setBounds (juce::Rectangle<int> (size, size).withCentre (centre));
    };

    place (volume, kVolumePos, kSmallKnob);
    place (mix,    kMixPos,    kSmallKnob);
    place (lpf,    kLpfPos,    kSmallKnob);
    place (freq,   kFreqPos,   kBigKnob);
    place (waveSwitch,  kWavePos,  48);
    place (rangeSwitch, kRangePos, 48);
    place (footSwitch,  kFootPos,  88);

    expression.setBounds (60, 56, 232, 28);
    expTarget.setBounds (310, 56, 130, 26);
}
