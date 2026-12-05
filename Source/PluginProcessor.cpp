#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::String formatHz (double hz)
{
    if (hz >= 1000.0) return juce::String (hz / 1000.0, 2) + " kHz";
    if (hz >= 100.0)  return juce::String (juce::roundToInt (hz)) + " Hz";
    if (hz >= 10.0)   return juce::String (hz, 1) + " Hz";
    return juce::String (hz, 2) + " Hz";
}

/** Knobs read 0-10, like the markings on a pedal. */
juce::String formatDial (float v, int) { return juce::String (v * 10.0f, 1); }
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout RandyGoatProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    const auto dial = [] (const String& id, const String& name, float def, std::function<String (float, int)> toText)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def,
                                                      AudioParameterFloatAttributes().withStringFromValueFunction (std::move (toText)));
    };

    for (int ch = 0; ch < 2; ++ch)
    {
        const String prefix = ch == 0 ? "L " : "R ";
        auto group = std::make_unique<AudioProcessorParameterGroup> (ch == 0 ? "left" : "right", ch == 0 ? "Left" : "Right", " | ");

        group->addChild (dial (ParamIDs::side (ParamIDs::volume, ch), prefix + "Volume", 0.5f, [] (float v, int)
        {
            const auto g = rg::volumeGain (v);
            return g <= 0.0 ? String ("-inf dB") : String (Decibels::gainToDecibels (g, -100.0), 1) + " dB";
        }));
        group->addChild (dial (ParamIDs::side (ParamIDs::mix, ch),  prefix + "Mix",  1.0f, [] (float v, int) { return String (roundToInt (v * 100.0f)) + " % wet"; }));
        group->addChild (dial (ParamIDs::side (ParamIDs::lpf, ch),  prefix + "LPF",  0.75f, [] (float v, int) { return formatHz (rg::lpfFreqHz (v)); }));
        group->addChild (dial (ParamIDs::side (ParamIDs::freq, ch), prefix + "Freq", 0.5f, formatDial));
        group->addChild (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::side (ParamIDs::sine, ch), 1 }, prefix + "Wave (SQ/SI)", true,
                            AudioParameterBoolAttributes().withStringFromValueFunction ([] (bool b, int) { return b ? "Sine" : "Square"; })));
        group->addChild (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::side (ParamIDs::rangeHi, ch), 1 }, prefix + "Range (LO/HI)", true,
                            AudioParameterBoolAttributes().withStringFromValueFunction ([] (bool b, int) { return b ? "HI 18 Hz-2.4 kHz" : "LO 0.5-45 Hz"; })));
        layout.add (std::move (group));
    }

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::link, 1 }, "Link L/R", false,
                    AudioParameterBoolAttributes().withStringFromValueFunction ([] (bool b, int) { return b ? "Linked" : "Separate"; })));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::sync, 1 }, "Osc Sync", false,
                    AudioParameterBoolAttributes().withStringFromValueFunction ([] (bool b, int) { return b ? "Lock" : "Free"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::phase, 1 }, "Sync Phase",
                    NormalisableRange<float> (0.0f, 360.0f), 90.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " deg"; })
                                                   .withLabel ("deg")));

    layout.add (dial (ParamIDs::exp, "Expression", 0.0f, formatDial));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::jack, 1 }, "CV Jack",
                    StringArray { "Nothing plugged in", "Expression pedal", "CV in: tip + ring", "CV in: ring (tip free)",
                                  "CV in: tip (ring free)", "Tip-ring jumper" }, 1));

    // The micro-switches: 1-3 connect the tip, 4-6 the ring. Default: 1 and 6 (expression pedal -> oscillator).
    const char* dipNames[] = { "Switch 1: Tip-CVO", "Switch 2: Tip-CVF", "Switch 3: Tip-OSC",
                               "Switch 4: Ring-CVO", "Switch 5: Ring-CVF", "Switch 6: Ring-REF" };
    auto dips = std::make_unique<AudioProcessorParameterGroup> ("switches", "Switch program", " | ");
    for (int i = 0; i < rg::numDips; ++i)
        dips->addChild (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::dip (i + 1), 1 }, dipNames[i], i == 0 || i == 5,
                            AudioParameterBoolAttributes().withStringFromValueFunction ([] (bool b, int) { return b ? "On" : "Off"; })));
    layout.add (std::move (dips));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::bypass, 1 }, "Bypass", false));
    return layout;
}

RandyGoatProcessor::RandyGoatProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withInput  ("CV In (sidechain)", juce::AudioChannelSet::stereo(), true)   // L = tip, R = ring
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("CV Out", juce::AudioChannelSet::stereo(), false)),            // L = tip, R = ring
      apvts (*this, nullptr, "RandyGoat", createLayout())
{
    for (int ch = 0; ch < 2; ++ch)
    {
        auto& sp = sides[ch];
        sp.freq    = apvts.getRawParameterValue (ParamIDs::side (ParamIDs::freq, ch));
        sp.rangeHi = apvts.getRawParameterValue (ParamIDs::side (ParamIDs::rangeHi, ch));
        sp.sine    = apvts.getRawParameterValue (ParamIDs::side (ParamIDs::sine, ch));
        sp.lpf     = apvts.getRawParameterValue (ParamIDs::side (ParamIDs::lpf, ch));
        sp.mix     = apvts.getRawParameterValue (ParamIDs::side (ParamIDs::mix, ch));
        sp.volume  = apvts.getRawParameterValue (ParamIDs::side (ParamIDs::volume, ch));
    }
    pExp     = apvts.getRawParameterValue (ParamIDs::exp);
    pJack    = apvts.getRawParameterValue (ParamIDs::jack);
    for (int i = 0; i < rg::numDips; ++i)
        pDip[i] = apvts.getRawParameterValue (ParamIDs::dip (i + 1));
    pLink    = apvts.getRawParameterValue (ParamIDs::link);
    pSync    = apvts.getRawParameterValue (ParamIDs::sync);
    pPhase   = apvts.getRawParameterValue (ParamIDs::phase);
    bypassParam = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (ParamIDs::bypass));
    jassert (bypassParam != nullptr);
}

bool RandyGoatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Main: mono -> mono (left side only), mono -> stereo (one input into both sides), stereo -> stereo.
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    const bool mainOk = out == juce::AudioChannelSet::stereo()
                            ? (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono())
                            : (out == juce::AudioChannelSet::mono() && in == juce::AudioChannelSet::mono());
    if (! mainOk)
        return false;

    // CV in / CV out: off, mono (tip only) or stereo (tip, ring).
    const auto cvOk = [] (const juce::AudioChannelSet& set)
    {
        return set.isDisabled() || set == juce::AudioChannelSet::mono() || set == juce::AudioChannelSet::stereo();
    };
    return (layouts.inputBuses.size() < 2 || cvOk (layouts.getChannelSet (true, 1)))
        && (layouts.outputBuses.size() < 2 || cvOk (layouts.getChannelSet (false, 1)));
}

void RandyGoatProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto numChannels = static_cast<size_t> (juce::jlimit (1, 2, getMainBusNumOutputChannels()));

    // Run the analogue model at >= 176 kHz: the multiplier makes sum frequencies,
    // the square carrier has edges, and the saturating stages add harmonics.
    const size_t factorLog2 = sampleRate <= 50000.0 ? 2 : (sampleRate <= 100000.0 ? 1 : 0);
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        numChannels, factorLog2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    oversampling->initProcessing (static_cast<size_t> (samplesPerBlock));

    // The CV jack runs at the same rate and with the same filters, so CV lines up with audio.
    cvOversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        2, factorLog2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    cvOversampling->initProcessing (static_cast<size_t> (samplesPerBlock));
    cvBuffer.setSize (2, samplesPerBlock);
    cvBuffer.clear();

    core.prepare (sampleRate * static_cast<double> (oversampling->getOversamplingFactor()), static_cast<int> (numChannels));

    latency = juce::roundToInt (oversampling->getLatencyInSamples());
    setLatencySamples (latency);

    // The bypass path is delayed by the same amount so that switching is click-free
    // and the host's latency compensation holds either way.
    dryDelay.setMaximumDelayInSamples (juce::jmax (1, latency + 1));
    dryDelay.prepare ({ sampleRate, static_cast<juce::uint32> (samplesPerBlock), static_cast<juce::uint32> (numChannels) });
    dryDelay.setDelay (static_cast<float> (latency));
    dryCopy.setSize (static_cast<int> (numChannels), samplesPerBlock);

    bypassFade.reset (sampleRate, 0.01);
    bypassFade.setCurrentAndTargetValue (bypassParam->get() ? 1.0f : 0.0f);
}

rg::Params RandyGoatProcessor::readParams() const
{
    rg::Params p;
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto& sp = sides[ch];
        auto& c = p.ch[ch];
        c.freq    = sp.freq->load();
        c.rangeHi = sp.rangeHi->load() >= 0.5f;
        c.sine    = sp.sine->load() >= 0.5f;
        c.lpf     = sp.lpf->load();
        c.mix     = sp.mix->load();
        c.volume  = sp.volume->load();
    }
    p.exp      = pExp->load();
    p.jack     = static_cast<rg::JackPlug> (juce::jlimit (0, 5, juce::roundToInt (pJack->load())));
    for (int i = 0; i < rg::numDips; ++i)
        p.dip[i] = pDip[i]->load() >= 0.5f;
    p.link     = pLink->load() >= 0.5f;
    p.sync     = pSync->load() >= 0.5f ? rg::OscSync::lock : rg::OscSync::free;
    p.phaseDeg = pPhase->load();
    return p;
}

void RandyGoatProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples  = buffer.getNumSamples();
    const int mainIn      = getMainBusNumInputChannels();
    const int numChannels = juce::jmin (getMainBusNumOutputChannels(), 2, buffer.getNumChannels());

    if (numSamples == 0 || numChannels == 0 || oversampling == nullptr)
        return;

    core.setParams (readParams());
    bypassFade.setTargetValue (bypassParam->get() ? 1.0f : 0.0f);

    // Hosts may send more samples than promised in prepareToPlay: work in chunks.
    const int chunkSize = dryCopy.getNumSamples();
    for (int start = 0; start < numSamples; start += chunkSize)
    {
        const int n = juce::jmin (chunkSize, numSamples - start);
        juce::AudioBuffer<float> chunk (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), start, n);

        // Read the sidechain (CV in) before anything writes over the shared channels.
        readSidechain (chunk, n);

        // Mono in, stereo out: the one input feeds both sides.
        if (mainIn == 1 && numChannels == 2 && buffer.getNumChannels() >= 2)
            chunk.copyFrom (1, 0, chunk, 0, 0, n);

        processChunk (chunk, numChannels, 0, n);
        writeCvOut (chunk, n);
    }

    for (int ch = 0; ch < 2; ++ch)
    {
        displayOscHz[ch].store (static_cast<float> (core.getOscHz (ch)));
        displayLpfHz[ch].store (static_cast<float> (core.getLpfHz (ch)));
    }
    displayCarrier.store (static_cast<int> (core.getCarrierKind()));
}

void RandyGoatProcessor::readSidechain (juce::AudioBuffer<float>& buffer, int numSamples)
{
    // Sidechain left = tip, right = ring. A mono sidechain feeds both. Sample 1.0 = 5 V.
    // Hosts don't always pass channels for every bus, so only read what is really there.
    cvBuffer.clear (0, numSamples);
    if (getBusCount (true) < 2)
        return;
    auto* bus = getBus (true, 1);
    if (bus == nullptr || ! bus->isEnabled())
        return;
    const int first = getChannelIndexInProcessBlockBuffer (true, 1, 0);
    const int count = juce::jmin (bus->getNumberOfChannels(), buffer.getNumChannels() - first);
    if (count <= 0)
        return;
    cvBuffer.copyFrom (0, 0, buffer, first, 0, numSamples);
    cvBuffer.copyFrom (1, 0, buffer, count > 1 ? first + 1 : first, 0, numSamples);
}

void RandyGoatProcessor::writeCvOut (juce::AudioBuffer<float>& buffer, int numSamples)
{
    // CV Out left = tip, right = ring (mono: tip only). Clear any other channel past the main output.
    const int mainOut = getMainBusNumOutputChannels();
    int cvFirst = buffer.getNumChannels(), cvCount = 0;
    if (getBusCount (false) > 1)
        if (auto* bus = getBus (false, 1); bus != nullptr && bus->isEnabled())
        {
            cvFirst = getChannelIndexInProcessBlockBuffer (false, 1, 0);
            cvCount = juce::jlimit (0, juce::jmax (0, buffer.getNumChannels() - cvFirst), bus->getNumberOfChannels());
        }

    for (int ch = 0; ch < cvCount; ++ch)
        buffer.copyFrom (cvFirst + ch, 0, cvBuffer, juce::jmin (ch, 1), 0, numSamples);

    for (int ch = mainOut; ch < buffer.getNumChannels(); ++ch)
        if (ch < cvFirst || ch >= cvFirst + cvCount)
            buffer.clear (ch, 0, numSamples);
}

void RandyGoatProcessor::processChunk (juce::AudioBuffer<float>& buffer, int numChannels, int start, int numSamples)
{
    // Delayed copy of the input for the bypass path.
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* src = buffer.getReadPointer (ch, start);
        auto* dst = dryCopy.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
        {
            dryDelay.pushSample (ch, src[i]);
            dst[i] = dryDelay.popSample (ch);
        }
    }

    const bool fullyBypassed = ! bypassFade.isSmoothing() && bypassFade.getTargetValue() >= 1.0f;

    // The model keeps running while bypassed so that re-engaging is seamless (the
    // CV jack and its outputs keep working too, as on the pedal).
    // It works in volts with 1.0 = 1 V, the same scale as the host's samples.
    juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), static_cast<size_t> (numChannels),
                                        static_cast<size_t> (start), static_cast<size_t> (numSamples));
    juce::dsp::AudioBlock<float> cvBlock (cvBuffer.getArrayOfWritePointers(), 2, 0, static_cast<size_t> (numSamples));

    auto osBlock   = oversampling->processSamplesUp (block);
    auto osCvBlock = cvOversampling->processSamplesUp (cvBlock);
    float* osPtrs[2] = { osBlock.getChannelPointer (0), numChannels > 1 ? osBlock.getChannelPointer (1) : nullptr };
    float* cvPtrs[2] = { osCvBlock.getChannelPointer (0), osCvBlock.getChannelPointer (1) };
    core.process (osPtrs, numChannels, cvPtrs, static_cast<int> (osBlock.getNumSamples()));
    oversampling->processSamplesDown (block);
    cvOversampling->processSamplesDown (cvBlock);

    if (fullyBypassed)
    {
        // True bypass: the input, untouched (only delayed by the reported latency).
        for (int ch = 0; ch < numChannels; ++ch)
            buffer.copyFrom (ch, start, dryCopy, ch, 0, numSamples);
    }
    else if (bypassFade.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float b = bypassFade.getNextValue();
            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* d = buffer.getWritePointer (ch, start);
                d[i] = d[i] * (1.0f - b) + dryCopy.getSample (ch, i) * b;
            }
        }
    }
}

juce::AudioProcessorEditor* RandyGoatProcessor::createEditor()
{
    return new RandyGoatEditor (*this);
}

void RandyGoatProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void RandyGoatProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RandyGoatProcessor();
}
