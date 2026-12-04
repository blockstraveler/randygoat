// Host-style checks of the plugin itself: odd block sizes, bypass, state, layout,
// and a render of the editor to a PNG (pass the output path as the first argument).

#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdio>

namespace
{
int failures = 0;

void check (bool ok, const char* what, double value = 0.0)
{
    std::printf ("%s  %-58s %10.3f\n", ok ? "PASS" : "FAIL", what, value);
    if (! ok) ++failures;
}

void setParam (juce::AudioProcessor& p, const char* id, float normalised)
{
    for (auto* param : p.getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (param))
            if (withId->paramID == id)
                withId->setValueNotifyingHost (normalised);
}

double rms (const juce::AudioBuffer<float>& b, int ch, int start, int n)
{
    double s = 0.0;
    for (int i = start; i < start + n; ++i) s += (double) b.getSample (ch, i) * b.getSample (ch, i);
    return std::sqrt (s / n);
}

/** Feeds a 440 Hz tone through the plugin in irregular block sizes. */
juce::AudioBuffer<float> run (juce::AudioProcessor& p, int total, int maxBlock, double fs)
{
    juce::AudioBuffer<float> out (2, total);
    for (int i = 0; i < total; ++i)
        for (int ch = 0; ch < 2; ++ch)
            out.setSample (ch, i, 0.3f * std::sin ((float) (juce::MathConstants<double>::twoPi * 440.0 * i / fs)));

    juce::MidiBuffer midi;
    juce::Random rng (7);
    for (int pos = 0; pos < total;)
    {
        const int n = juce::jmin (total - pos, 1 + rng.nextInt (maxBlock));
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, n);
        p.processBlock (view, midi);
        pos += n;
    }
    return out;
}
} // namespace

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    juce::ScopedJuceInitialiser_GUI gui;

    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        p->setPlayConfigDetails (2, 2, fs, 512);
        p->prepareToPlay (fs, 512);

        // Hosts sometimes send bigger blocks than they promised: 2048 > 512.
        auto out = run (*p, (int) fs, 2048, fs);
        bool finite = true;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < out.getNumSamples(); ++i)
                finite = finite && std::isfinite (out.getSample (ch, i));
        const auto label = "fs " + juce::String ((int) fs) + ": finite, non-silent, latency " + juce::String (p->getLatencySamples());
        check (finite && rms (out, 0, out.getNumSamples() / 2, out.getNumSamples() / 2) > 0.01, label.toRawUTF8(),
               rms (out, 0, out.getNumSamples() / 2, out.getNumSamples() / 2));
    }

    // Bypass is bit-exact (apart from the reported latency).
    {
        const double fs = 48000.0;
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        p->setPlayConfigDetails (2, 2, fs, 256);
        p->prepareToPlay (fs, 256);
        setParam (*p, ParamIDs::bypass, 1.0f);
        auto out = run (*p, 48000, 256, fs);
        const int lat = p->getLatencySamples();
        double maxErr = 0.0;
        for (int i = 24000; i < 48000; ++i)
        {
            const float expected = 0.3f * std::sin ((float) (juce::MathConstants<double>::twoPi * 440.0 * (i - lat) / fs));
            maxErr = juce::jmax (maxErr, (double) std::abs (out.getSample (0, i) - expected));
        }
        check (maxErr < 1.0e-6, "bypass: output == input delayed by latency (max err)", maxErr);
    }

    // State round trip.
    {
        std::unique_ptr<juce::AudioProcessor> a (createPluginFilter()), b (createPluginFilter());
        setParam (*a, ParamIDs::freq, 0.123f);
        setParam (*a, ParamIDs::rangeHi, 0.0f);
        setParam (*a, ParamIDs::expDest, 1.0f);
        juce::MemoryBlock state;
        a->getStateInformation (state);
        b->setStateInformation (state.getData(), (int) state.getSize());
        auto& apvts = dynamic_cast<RandyGoatProcessor&> (*b).apvts;
        check (std::abs (apvts.getRawParameterValue (ParamIDs::freq)->load() - 0.123f) < 1e-4f
                   && apvts.getRawParameterValue (ParamIDs::rangeHi)->load() < 0.5f
                   && (int) apvts.getRawParameterValue (ParamIDs::expDest)->load() == 3,
               "state save / restore round trip");
    }

    // Bus layouts.
    {
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        juce::AudioProcessor::BusesLayout mono, stereo, mixed;
        mono.inputBuses.add (juce::AudioChannelSet::mono());     mono.outputBuses.add (juce::AudioChannelSet::mono());
        stereo.inputBuses.add (juce::AudioChannelSet::stereo()); stereo.outputBuses.add (juce::AudioChannelSet::stereo());
        mixed.inputBuses.add (juce::AudioChannelSet::mono());    mixed.outputBuses.add (juce::AudioChannelSet::stereo());
        check (p->checkBusesLayoutSupported (mono) && p->checkBusesLayoutSupported (stereo)
                   && ! p->checkBusesLayoutSupported (mixed),
               "layouts: mono and stereo supported");

        // Mono instance actually processes.
        p->setBusesLayout (mono);
        p->prepareToPlay (44100.0, 128);
        juce::AudioBuffer<float> buf (1, 128);
        juce::MidiBuffer midi;
        float peak = 0.0f;
        for (int k = 0; k < 200; ++k)
        {
            for (int i = 0; i < 128; ++i) buf.setSample (0, i, 0.3f * std::sin ((float) (k * 128 + i) * 0.0627f));
            p->processBlock (buf, midi);
            peak = juce::jmax (peak, buf.getMagnitude (0, 0, 128));
        }
        check (peak > 0.01f && std::isfinite (peak), "mono layout processes", peak);
    }

    // Editor render.
    {
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        p->prepareToPlay (48000.0, 256);
        auto out = run (*p, 4800, 256, 48000.0);   // so the readout has a value
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorAndMakeActive());
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        check (img.isValid() && ed->getWidth() > 0, "editor creates and renders", ed->getWidth());

        if (argc > 1)
        {
            juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img, os);
            std::printf ("editor image: %s\n", f.getFullPathName().toRawUTF8());
        }
        ed.reset();
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
