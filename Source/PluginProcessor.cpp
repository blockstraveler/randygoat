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

    const auto dial = [] (const char* id, const char* name, float def, std::function<String (float, int)> toText)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def,
                                                      AudioParameterFloatAttributes().withStringFromValueFunction (std::move (toText)));
    };

    layout.add (dial (ParamIDs::volume, "Volume", 0.5f, [] (float v, int)
    {
        const auto g = rg::volumeGain (v);
        return g <= 0.0 ? String ("-inf dB") : String (Decibels::gainToDecibels (g, -100.0), 1) + " dB";
    }));
    layout.add (dial (ParamIDs::mix,  "Mix",  1.0f, [] (float v, int) { return String (roundToInt (v * 100.0f)) + " % wet"; }));
    layout.add (dial (ParamIDs::lpf,  "LPF",  0.75f, [] (float v, int) { return formatHz (rg::lpfFreqHz (v)); }));
    layout.add (dial (ParamIDs::freq, "Freq", 0.5f, formatDial));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::sine, 1 }, "Wave (SQ/SI)", true,
                    AudioParameterBoolAttributes().withStringFromValueFunction ([] (bool b, int) { return b ? "Sine" : "Square"; })));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::rangeHi, 1 }, "Range (LO/HI)", true,
                    AudioParameterBoolAttributes().withStringFromValueFunction ([] (bool b, int) { return b ? "HI 18 Hz-2.4 kHz" : "LO 0.5-45 Hz"; })));

    layout.add (dial (ParamIDs::exp, "Expression", 0.0f, formatDial));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::expDest, 1 }, "Expression Target",
                                                         StringArray { "Off", "Freq", "LPF", "Freq + LPF" }, 1));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::bypass, 1 }, "Bypass", false));
    return layout;
}

RandyGoatProcessor::RandyGoatProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "RandyGoat", createLayout())
{
    pFreq    = apvts.getRawParameterValue (ParamIDs::freq);
    pRangeHi = apvts.getRawParameterValue (ParamIDs::rangeHi);
    pSine    = apvts.getRawParameterValue (ParamIDs::sine);
    pLpf     = apvts.getRawParameterValue (ParamIDs::lpf);
    pMix     = apvts.getRawParameterValue (ParamIDs::mix);
    pVolume  = apvts.getRawParameterValue (ParamIDs::volume);
    pExp     = apvts.getRawParameterValue (ParamIDs::exp);
    pExpDest = apvts.getRawParameterValue (ParamIDs::expDest);
    bypassParam = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (ParamIDs::bypass));
    jassert (bypassParam != nullptr);
}

bool RandyGoatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void RandyGoatProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto numChannels = static_cast<size_t> (juce::jmax (1, getTotalNumOutputChannels()));

    // Run the analogue model at >= 176 kHz: the multiplier makes sum frequencies,
    // the square carrier has edges, and the saturating stages add harmonics.
    const size_t factorLog2 = sampleRate <= 50000.0 ? 2 : (sampleRate <= 100000.0 ? 1 : 0);
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        numChannels, factorLog2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    oversampling->initProcessing (static_cast<size_t> (samplesPerBlock));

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
    p.freq    = pFreq->load();
    p.rangeHi = pRangeHi->load() >= 0.5f;
    p.sine    = pSine->load() >= 0.5f;
    p.lpf     = pLpf->load();
    p.mix     = pMix->load();
    p.volume  = pVolume->load();
    p.exp     = pExp->load();
    p.expDest = static_cast<rg::ExpDest> (juce::jlimit (0, 3, juce::roundToInt (pExpDest->load())));
    return p;
}

void RandyGoatProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples  = buffer.getNumSamples();
    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumOutputChannels(), 2);
    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    if (numSamples == 0 || numChannels == 0 || oversampling == nullptr)
        return;

    core.setParams (readParams());
    bypassFade.setTargetValue (bypassParam->get() ? 1.0f : 0.0f);

    // Hosts may send more samples than promised in prepareToPlay: work in chunks.
    const int chunkSize = dryCopy.getNumSamples();
    for (int start = 0; start < numSamples; start += chunkSize)
        processChunk (buffer, numChannels, start, juce::jmin (chunkSize, numSamples - start));

    displayOscHz.store (static_cast<float> (core.getOscHz()));
    displayLpfHz.store (static_cast<float> (core.getLpfHz()));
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

    // The model keeps running while bypassed so that re-engaging is seamless.
    // It works in volts with 1.0 = 1 V, the same scale as the host's samples.
    juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), static_cast<size_t> (numChannels),
                                        static_cast<size_t> (start), static_cast<size_t> (numSamples));
    auto osBlock = oversampling->processSamplesUp (block);
    float* osPtrs[2] = { osBlock.getChannelPointer (0), numChannels > 1 ? osBlock.getChannelPointer (1) : nullptr };
    core.process (osPtrs, numChannels, static_cast<int> (osBlock.getNumSamples()));
    oversampling->processSamplesDown (block);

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
