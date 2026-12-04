#include "PluginEditor.h"

namespace
{
namespace Colours
{
    // Black and white: a white enclosure with black print, black knobs, and
    // black boxes with white text for readouts, menus and tooltips.
    const juce::Colour enclosureTop    { 0xfffafafa };   // white powder coat
    const juce::Colour enclosureBottom { 0xffe9e9e9 };
    const juce::Colour ink             { 0xff111111 };   // black print
    const juce::Colour inkDim          { 0xff6e6e6e };
    const juce::Colour knob            { 0xff141414 };
    const juce::Colour chrome          { 0xffdedede };
    const juce::Colour chromeDark      { 0xff6a6a6a };
    const juce::Colour panel           { 0xff111111 };   // black boxes
    const juce::Colour panelText       { 0xfff5f5f5 };
}

constexpr int kWidth  = 900;
constexpr int kHeight = 660;

// The two pedal panels; control positions inside a panel are relative to its top-left.
const juce::Rectangle<int> kPanels[2] { { 30, 128, 410, 400 }, { 460, 128, 410, 400 } };
const juce::Point<int> kVolumePos { 62, 76 };
const juce::Point<int> kMixPos    { 62, 196 };
const juce::Point<int> kLpfPos    { 62, 316 };
const juce::Point<int> kFreqPos   { 222, 166 };
const juce::Point<int> kWavePos   { 340, 76 };
const juce::Point<int> kRangePos  { 340, 300 };
constexpr int kSmallKnob = 74;
constexpr int kBigKnob   = 150;

// Top strip (CV / EXP and stereo controls) and the footer.
const juce::Point<int> kLinkPos  { 568, 76 };
const juce::Point<int> kSyncPos  { 712, 76 };
const juce::Point<int> kPhasePos { 818, 70 };
const juce::Point<int> kLedPos   { 560, 592 };
const juce::Point<int> kFootPos  { 790, 590 };

juce::Point<int> inPanel (int side, juce::Point<int> p) { return kPanels[side].getPosition() + p; }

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
    g.setGradientFill (juce::ColourGradient (Colours::chrome, c.x - r, c.y - r, Colours::chromeDark, c.x + r, c.y + r, false));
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
    setColour (juce::BubbleComponent::outlineColourId, Colours::panel);
    setColour (juce::TooltipWindow::backgroundColourId, Colours::panel);
    setColour (juce::TooltipWindow::textColourId, Colours::panelText);
    setColour (juce::TooltipWindow::outlineColourId, Colours::panel);
    setColour (juce::ComboBox::textColourId, Colours::panelText);
    setColour (juce::ComboBox::arrowColourId, Colours::panelText);
    setColour (juce::PopupMenu::backgroundColourId, Colours::panel);
    setColour (juce::PopupMenu::textColourId, Colours::panelText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colours::white);
    setColour (juce::PopupMenu::highlightedTextColourId, Colours::panel);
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
    g.setColour (juce::Colours::black.withAlpha (0.12f));
    g.fillRoundedRectangle (track, 4.0f);
    g.setColour (Colours::ink);
    g.fillRoundedRectangle (track.withRight (pos).reduced (1.5f), 3.0f);

    const auto thumb = juce::Rectangle<float> (14.0f, 24.0f).withCentre ({ pos, r.getCentreY() });
    g.setGradientFill (juce::ColourGradient (Colours::chrome, thumb.getX(), thumb.getY(),
                                             Colours::chromeDark, thumb.getRight(), thumb.getBottom(), false));
    g.fillRoundedRectangle (thumb, 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (thumb, 3.0f, 1.0f);
}

void PedalLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    const auto r = juce::Rectangle<int> (w, h).toFloat().reduced (0.5f);
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (r, 4.0f);

    juce::Path arrow;
    const float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (Colours::panelText);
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
    g.setGradientFill (juce::ColourGradient (Colours::chrome, c.x - 15, c.y - 15, Colours::chromeDark, c.x + 15, c.y + 15, false));
    g.fillPath (nut);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.strokePath (nut, juce::PathStrokeType (1.0f));

    g.setColour (juce::Colour (0xff2a2a2a));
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
    g.setGradientFill (juce::ColourGradient (juce::Colours::white, tip.x, tip.y - 4, juce::Colour (0xff8c8c8c), c.x, c.y + 4, false));
    g.strokePath (bat, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.fillEllipse (tip.x - 4.5f, tip.y - 4.5f, 9.0f, 9.0f);

    if (highlighted)
    {
        g.setColour (Colours::ink.withAlpha (0.25f));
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
    g.setGradientFill (juce::ColourGradient (Colours::chrome, c.x - r, c.y - r, Colours::chromeDark, c.x + r, c.y + r, false));
    g.fillEllipse (b);
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    for (int i = 0; i < 3; ++i)
        g.drawEllipse (b.reduced (r * (0.12f + 0.07f * (float) i)), 1.0f);

    // Plunger.
    const float pr = r * (down ? 0.40f : 0.44f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white, c.x - pr, c.y - pr, juce::Colour (0xff808080), c.x + pr, c.y + pr, true));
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
    auto& s = processor.apvts;

    for (int ch = 0; ch < 2; ++ch)
    {
        auto& side = sides[ch];
        const juce::String which = ch == 0 ? "LEFT" : "RIGHT";
        setupKnob (side.volume, which + " VOLUME - output level. Unity gain at noon, lots more above it.");
        setupKnob (side.mix,    which + " MIX - fully dry to fully wet.");
        setupKnob (side.lpf,    which + " LPF - cutoff of the low-pass filter on the modulated signal only.");
        setupKnob (side.freq,   which + " FREQ - oscillator frequency within the LO/HI range.");
        side.wave.setTooltip (which + " SQ / SI - square or sine wave into the multiplier.");
        side.range.setTooltip (which + " LO / HI - LO: 0.5 Hz - 45 Hz (tremolo, chop). HI: 18 Hz - 2.4 kHz (bells, tuned intervals).");
        addAndMakeVisible (side.wave);
        addAndMakeVisible (side.range);

        side.volumeAtt = std::make_unique<SliderAttachment> (s, ParamIDs::side (ParamIDs::volume, ch), side.volume);
        side.mixAtt    = std::make_unique<SliderAttachment> (s, ParamIDs::side (ParamIDs::mix, ch), side.mix);
        side.lpfAtt    = std::make_unique<SliderAttachment> (s, ParamIDs::side (ParamIDs::lpf, ch), side.lpf);
        side.freqAtt   = std::make_unique<SliderAttachment> (s, ParamIDs::side (ParamIDs::freq, ch), side.freq);
        side.waveAtt   = std::make_unique<ButtonAttachment> (s, ParamIDs::side (ParamIDs::sine, ch), side.wave);
        side.rangeAtt  = std::make_unique<ButtonAttachment> (s, ParamIDs::side (ParamIDs::rangeHi, ch), side.range);
    }

    expression.setSliderStyle (juce::Slider::LinearHorizontal);
    expression.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    expression.setPopupDisplayEnabled (true, true, this);
    expression.setTooltip ("Expression pedal on the CV jack, for both sides: heel = knob setting, toe = top of the range.");
    addAndMakeVisible (expression);

    expTarget.addItemList ({ "OFF", "FREQ", "LPF", "FREQ + LPF" }, 1);
    expTarget.setTooltip ("What the expression pedal sweeps (the internal micro-switches).");
    addAndMakeVisible (expTarget);

    linkSwitch.setTooltip ("SPLIT: each side has its own controls. LINK: the right side uses the left side's controls.");
    syncSwitch.setTooltip ("FREE: two independent oscillators that drift and beat against each other. "
                           "LOCK: the right oscillator follows the left one's frequency, offset by PHASE.");
    addAndMakeVisible (linkSwitch);
    addAndMakeVisible (syncSwitch);

    setupKnob (phase, "PHASE - the right oscillator's phase offset from the left when locked. "
                      "180 deg: opposite polarity. 90 deg on LO: an auto-panner.");

    footSwitch.setTooltip ("Bypass (true bypass) for both sides. The LED is lit when the effect is on.");
    addAndMakeVisible (footSwitch);

    expAtt       = std::make_unique<SliderAttachment> (s, ParamIDs::exp, expression);
    phaseAtt     = std::make_unique<SliderAttachment> (s, ParamIDs::phase, phase);
    linkAtt      = std::make_unique<ButtonAttachment> (s, ParamIDs::link, linkSwitch);
    syncAtt      = std::make_unique<ButtonAttachment> (s, ParamIDs::sync, syncSwitch);
    bypassAtt    = std::make_unique<ButtonAttachment> (s, ParamIDs::bypass, footSwitch);
    expTargetAtt = std::make_unique<ComboAttachment> (s, ParamIDs::expDest, expTarget);

    setSize (kWidth, kHeight);
    updateEnablement();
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

void RandyGoatEditor::updateEnablement()
{
    // LINK: the right side's controls do nothing, so grey them out.
    // LOCK: the right FREQ and LO/HI do nothing (the left oscillator sets the rate).
    auto& r = sides[1];
    for (juce::Component* c : { (juce::Component*) &r.volume, (juce::Component*) &r.mix, (juce::Component*) &r.lpf, (juce::Component*) &r.wave })
    {
        c->setEnabled (! linked);
        c->setAlpha (linked ? 0.35f : 1.0f);
    }
    const bool rateActive = ! linked && ! locked;
    for (juce::Component* c : { (juce::Component*) &r.freq, (juce::Component*) &r.range })
    {
        c->setEnabled (rateActive);
        c->setAlpha (rateActive ? 1.0f : 0.35f);
    }
    phase.setEnabled (locked);
    phase.setAlpha (locked ? 1.0f : 0.4f);
}

void RandyGoatEditor::timerCallback()
{
    bool changed = false;

    for (int ch = 0; ch < 2; ++ch)
    {
        const auto hz = processor.displayOscHz[ch].load();
        juce::String text;
        if (hz >= 1000.0f)     text = juce::String (hz / 1000.0f, 2) + " kHz";
        else if (hz >= 100.0f) text = juce::String (juce::roundToInt (hz)) + " Hz";
        else if (hz >= 10.0f)  text = juce::String (hz, 1) + " Hz";
        else                   text = juce::String (hz, 2) + " Hz";
        changed = changed || text != sides[ch].readout;
        sides[ch].readout = text;
    }

    const bool on = ! footSwitch.getToggleState();
    const bool nowLinked = linkSwitch.getToggleState();
    const bool nowLocked = syncSwitch.getToggleState();
    if (on != ledOn || nowLinked != linked || nowLocked != locked)
    {
        ledOn = on;
        linked = nowLinked;
        locked = nowLocked;
        updateEnablement();
        changed = true;
    }

    if (changed)
        repaint();
}

void RandyGoatEditor::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    g.fillAll (juce::Colours::black);

    // Enclosure.
    const auto box = bounds.reduced (10.0f);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.fillRoundedRectangle (box.translated (0.0f, 4.0f), 22.0f);
    g.setGradientFill (juce::ColourGradient (Colours::enclosureTop, box.getX(), box.getY(),
                                             Colours::enclosureBottom, box.getRight(), box.getBottom(), false));
    g.fillRoundedRectangle (box, 22.0f);
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.drawRoundedRectangle (box.reduced (1.0f), 21.0f, 1.5f);

    for (auto p : { juce::Point<float> (box.getX() + 22, box.getY() + 22), juce::Point<float> (box.getRight() - 22, box.getY() + 22),
                    juce::Point<float> (box.getX() + 22, box.getBottom() - 22), juce::Point<float> (box.getRight() - 22, box.getBottom() - 22) })
        drawScrew (g, p);

    // Top strip: CV / EXP on the left, the stereo controls on the right.
    const auto strip = juce::Rectangle<float> (40.0f, 30.0f, (float) kWidth - 80.0f, 84.0f);
    g.setColour (juce::Colours::black.withAlpha (0.035f));
    g.fillRoundedRectangle (strip, 8.0f);
    g.setColour (Colours::ink.withAlpha (0.6f));
    g.drawRoundedRectangle (strip, 8.0f, 1.0f);
    g.drawVerticalLine (488, strip.getY() + 10.0f, strip.getBottom() - 10.0f);

    g.setColour (Colours::ink);
    g.setFont (printFont (11.0f));
    g.drawText ("CV / EXP", juce::Rectangle<float> (54.0f, 38.0f, 120.0f, 20.0f), juce::Justification::centredLeft);
    g.setColour (Colours::inkDim);
    g.setFont (printFont (9.0f, false));
    g.drawText ("HEEL", juce::Rectangle<float> (60.0f, 94.0f, 60.0f, 14.0f), juce::Justification::centredLeft);
    g.drawText ("TOE", juce::Rectangle<float> (242.0f, 94.0f, 60.0f, 14.0f), juce::Justification::centredRight);
    g.drawText ("TARGET", juce::Rectangle<float> (322.0f, 42.0f, 120.0f, 14.0f), juce::Justification::centredLeft);

    drawLabel (g, "CONTROLS", kLinkPos.translated (0, -28), 9.0f, Colours::inkDim);
    drawLabel (g, "SPLIT", kLinkPos.translated (-50, 0), 10.0f);
    drawLabel (g, "LINK",  kLinkPos.translated (46, 0), 10.0f);
    drawLabel (g, "OSC SYNC", kSyncPos.translated (0, -28), 9.0f, Colours::inkDim);
    drawLabel (g, "FREE", kSyncPos.translated (-48, 0), 10.0f);
    drawLabel (g, "LOCK", kSyncPos.translated (48, 0), 10.0f);
    drawLabel (g, "PHASE", kPhasePos.translated (0, 34), 9.0f, locked ? Colours::ink : Colours::inkDim);

    // The two pedal panels.
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto panel = kPanels[ch].toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.035f));
        g.fillRoundedRectangle (panel, 12.0f);
        g.setColour (Colours::ink.withAlpha (0.6f));
        g.drawRoundedRectangle (panel, 12.0f, 1.0f);

        g.setColour (Colours::ink);
        g.setFont (printFont (13.0f));
        g.drawText (ch == 0 ? "L" : "R", panel.withSize (40.0f, 26.0f).translated (12.0f, 8.0f), juce::Justification::centredLeft);

        const float dim = (ch == 1 && linked) ? 0.4f : 1.0f;
        const float rateDim = (ch == 1 && (linked || locked)) ? 0.4f : 1.0f;
        const auto ink = Colours::ink.withMultipliedAlpha (dim);

        drawLabel (g, "VOLUME", inPanel (ch, kVolumePos.translated (0, kSmallKnob / 2 + 12)), 12.0f, ink);
        drawLabel (g, "MIX",    inPanel (ch, kMixPos.translated (0, kSmallKnob / 2 + 12)), 12.0f, ink);
        drawLabel (g, "LPF",    inPanel (ch, kLpfPos.translated (0, kSmallKnob / 2 + 12)), 12.0f, ink);
        drawLabel (g, "FREQ",   inPanel (ch, kFreqPos.translated (0, kBigKnob / 2 + 14)), 14.0f, Colours::ink.withMultipliedAlpha (rateDim));

        drawLabel (g, "SQ", inPanel (ch, kWavePos.translated (-38, 0)), 11.0f, ink);
        drawLabel (g, "SI", inPanel (ch, kWavePos.translated (38, 0)), 11.0f, ink);
        drawLabel (g, "LO", inPanel (ch, kRangePos.translated (-38, 0)), 11.0f, Colours::ink.withMultipliedAlpha (rateDim));
        drawLabel (g, "HI", inPanel (ch, kRangePos.translated (38, 0)), 11.0f, Colours::ink.withMultipliedAlpha (rateDim));

        // Oscillator readout.
        const auto readoutBox = juce::Rectangle<float> (112.0f, 24.0f).withCentre (inPanel (ch, kFreqPos.translated (0, kBigKnob / 2 + 42)).toFloat());
        g.setColour (Colours::panel);
        g.fillRoundedRectangle (readoutBox, 5.0f);
        g.setColour (Colours::panelText);
        g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 14.0f, juce::Font::bold)));
        g.drawText (sides[ch].readout, readoutBox, juce::Justification::centred);

        if (ch == 1 && (linked || locked))
        {
            juce::String note = linked && locked ? "LINKED + LOCKED TO L" : linked ? "LINKED TO L" : "LOCKED TO L";
            if (locked)
                note << "  " << juce::roundToInt (phase.getValue()) << juce::String::fromUTF8 ("\xc2\xb0");
            drawLabel (g, note, inPanel (ch, kFreqPos.translated (0, kBigKnob / 2 + 72)), 10.0f, Colours::ink);
        }
    }

    // LED: on = lit (black lens, white glint, soft halo); off = an empty bezel.
    const auto led = kLedPos.toFloat();
    if (ledOn)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.28f), led.x, led.y,
                                                 juce::Colours::black.withAlpha (0.0f), led.x + 24.0f, led.y, true));
        g.fillEllipse (led.x - 24.0f, led.y - 24.0f, 48.0f, 48.0f);
    }
    g.setGradientFill (juce::ColourGradient (Colours::chrome, led.x - 10.0f, led.y - 10.0f, Colours::chromeDark, led.x + 10.0f, led.y + 10.0f, false));
    g.fillEllipse (led.x - 10.0f, led.y - 10.0f, 20.0f, 20.0f);
    g.setColour (ledOn ? Colours::ink : juce::Colours::white);
    g.fillEllipse (led.x - 6.5f, led.y - 6.5f, 13.0f, 13.0f);
    if (ledOn)
    {
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        g.fillEllipse (led.x - 3.5f, led.y - 3.5f, 3.5f, 3.5f);
    }
    else
    {
        g.setColour (Colours::ink.withAlpha (0.5f));
        g.drawEllipse (led.x - 6.5f, led.y - 6.5f, 13.0f, 13.0f, 1.0f);
    }

    // Name plate.
    g.setColour (Colours::ink);
    g.setFont (printFont (26.0f));
    g.drawText ("RANDYGOAT", juce::Rectangle<int> (44, 566, 300, 30), juce::Justification::centredLeft);
    g.setColour (Colours::inkDim);
    g.setFont (printFont (11.0f, false));
    g.drawText ("STEREO RING MODULATOR", juce::Rectangle<int> (46, 596, 300, 16), juce::Justification::centredLeft);
}

void RandyGoatEditor::resized()
{
    const auto place = [] (juce::Component& c, juce::Point<int> centre, int size)
    {
        c.setBounds (juce::Rectangle<int> (size, size).withCentre (centre));
    };

    for (int ch = 0; ch < 2; ++ch)
    {
        auto& side = sides[ch];
        place (side.volume, inPanel (ch, kVolumePos), kSmallKnob);
        place (side.mix,    inPanel (ch, kMixPos),    kSmallKnob);
        place (side.lpf,    inPanel (ch, kLpfPos),    kSmallKnob);
        place (side.freq,   inPanel (ch, kFreqPos),   kBigKnob);
        place (side.wave,   inPanel (ch, kWavePos),   48);
        place (side.range,  inPanel (ch, kRangePos),  48);
    }

    expression.setBounds (60, 66, 242, 28);
    expTarget.setBounds (322, 60, 130, 26);
    place (linkSwitch, kLinkPos, 48);
    place (syncSwitch, kSyncPos, 48);
    place (phase, kPhasePos, 54);
    place (footSwitch, kFootPos, 88);
}
