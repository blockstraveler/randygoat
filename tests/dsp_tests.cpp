// Standalone checks of the DSP model (no JUCE needed).
// Build and run: cmake --build build --target rg_dsp_tests && ctest --test-dir build

#include "dsp/RingModCore.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
int failures = 0;

void check (bool ok, const char* what, double value)
{
    std::printf ("%s  %-58s %10.3f\n", ok ? "PASS" : "FAIL", what, value);
    if (! ok) ++failures;
}

constexpr double fs = 176400.0;   // 44.1 kHz x 4, as the plugin runs it

/** Magnitude (linear peak amplitude) of a frequency component, by Goertzel with a Hann window. */
double toneLevel (const std::vector<double>& x, double freq)
{
    const size_t n = x.size();
    const double w = rg::kTwoPi * freq / fs;
    double s1 = 0.0, s2 = 0.0, wsum = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double win = 0.5 - 0.5 * std::cos (rg::kTwoPi * static_cast<double> (i) / static_cast<double> (n - 1));
        wsum += win;
        const double s = x[i] * win + 2.0 * std::cos (w) * s1 - s2;
        s2 = s1;
        s1 = s;
    }
    const double re = s1 - s2 * std::cos (w);
    const double im = s2 * std::sin (w);
    return 2.0 * std::sqrt (re * re + im * im) / wsum;
}

double db (double a) { return 20.0 * std::log10 (std::max (a, 1.0e-12)); }

/** Knob position that puts the VCO on a given frequency. */
double posFor (double hz, bool hi)
{
    const double lo = hi ? 18.0 : 0.5, top = hi ? 2400.0 : 45.0;
    return std::log (hz / lo) / std::log (top / lo);
}

std::vector<double> render (const rg::Params& p, double toneHz, double amp, double seconds = 1.0)
{
    rg::RingModCore core;
    core.prepare (fs, 1);
    core.setParams (p);

    const int settle = static_cast<int> (0.3 * fs);   // let couplings and smoothers settle
    const int n      = static_cast<int> (seconds * fs);
    std::vector<double> buf (static_cast<size_t> (settle + n));
    for (size_t i = 0; i < buf.size(); ++i)
        buf[i] = amp * std::sin (rg::kTwoPi * toneHz * static_cast<double> (i) / fs);

    double* chans[] = { buf.data() };
    core.process (chans, 1, static_cast<int> (buf.size()));
    return { buf.begin() + settle, buf.end() };
}
} // namespace

int main()
{
    // --- Control laws ---------------------------------------------------------
    check (std::abs (rg::oscFreqHz (0.0, false) - 0.5)    < 1e-9, "LO range bottom = 0.5 Hz", rg::oscFreqHz (0.0, false));
    check (std::abs (rg::oscFreqHz (1.0, false) - 45.0)   < 1e-9, "LO range top = 45 Hz", rg::oscFreqHz (1.0, false));
    check (std::abs (rg::oscFreqHz (0.0, true)  - 18.0)   < 1e-9, "HI range bottom = 18 Hz", rg::oscFreqHz (0.0, true));
    check (std::abs (rg::oscFreqHz (1.0, true)  - 2400.0) < 1e-9, "HI range top = 2400 Hz", rg::oscFreqHz (1.0, true));
    check (std::abs (db (rg::volumeGain (0.5))) < 0.01, "VOLUME at noon is unity (dB)", db (rg::volumeGain (0.5)));
    check (db (rg::volumeGain (1.0)) > 15.0, "VOLUME max gives plenty of gain (dB)", db (rg::volumeGain (1.0)));
    check (rg::volumeGain (0.0) == 0.0, "VOLUME at zero is silent", rg::volumeGain (0.0));
    check (std::abs (rg::applyExpression (0.3, 1.0) - 1.0) < 1e-9, "expression toe = top of range", rg::applyExpression (0.3, 1.0));
    check (std::abs (rg::applyExpression (0.3, 0.0) - 0.3) < 1e-9, "expression heel = knob setting", rg::applyExpression (0.3, 0.0));

    // --- Ring modulation: sine carrier ----------------------------------------
    {
        rg::Params p;
        p.freq = static_cast<float> (posFor (100.0, true));
        p.rangeHi = true; p.sine = true; p.lpf = 1.0f; p.mix = 1.0f; p.volume = 0.5f;
        const auto y = render (p, 440.0, 0.3);

        const double sum = toneLevel (y, 540.0), diff = toneLevel (y, 340.0);
        const double input = toneLevel (y, 440.0), carrier = toneLevel (y, 100.0);
        check (std::abs (db (sum) - db (diff)) < 1.0, "sum and difference tones are equal (dB apart)", db (sum) - db (diff));
        check (db (sum / 0.3) > -10.0, "sum tone level vs input (dB)", db (sum / 0.3));
        check (db (input / sum) < -35.0, "signal bleedthrough is small but present (dB)", db (input / sum));
        check (db (input / sum) > -70.0, "  ...and not zero: analogue multiplier (dB)", db (input / sum));
        check (db (carrier / sum) < -35.0, "carrier bleedthrough is small (dB)", db (carrier / sum));
    }

    // --- Square carrier makes odd-harmonic sidebands --------------------------
    {
        rg::Params p;
        p.freq = static_cast<float> (posFor (100.0, true));
        p.sine = false; p.lpf = 1.0f; p.mix = 1.0f;
        const auto y = render (p, 1000.0, 0.3);
        const double first = toneLevel (y, 1100.0), third = toneLevel (y, 1300.0);
        check (std::abs (db (third / first) - db (1.0 / 3.0)) < 1.5, "square: 3rd-harmonic sideband at -9.5 dB (dB)", db (third / first));
    }

    // --- Low-pass filter acts on the wet signal only --------------------------
    {
        rg::Params open, closed;
        open.freq = closed.freq = static_cast<float> (posFor (500.0, true));
        open.lpf = 1.0f; closed.lpf = 0.0f;
        const double wetOpen   = toneLevel (render (open,   1500.0, 0.3), 2000.0);
        const double wetClosed = toneLevel (render (closed, 1500.0, 0.3), 2000.0);
        check (db (wetClosed / wetOpen) < -40.0, "LPF closed cuts the 2 kHz sum tone (dB)", db (wetClosed / wetOpen));

        open.mix = closed.mix = 0.0f;
        const double dryOpen   = toneLevel (render (open,   1500.0, 0.3), 1500.0);
        const double dryClosed = toneLevel (render (closed, 1500.0, 0.3), 1500.0);
        check (std::abs (db (dryClosed / dryOpen)) < 0.05, "LPF does not touch the dry signal (dB)", db (dryClosed / dryOpen));
    }

    // --- Dry path is unity at noon, with JFET colour at high level ------------
    {
        rg::Params p;
        p.mix = 0.0f; p.volume = 0.5f;
        const auto y = render (p, 440.0, 0.1);
        check (std::abs (db (toneLevel (y, 440.0) / 0.1)) < 0.25, "dry, VOLUME noon: unity gain (dB)", db (toneLevel (y, 440.0) / 0.1));

        const auto hot = render (p, 440.0, 1.5);
        const double h2 = toneLevel (hot, 880.0) / toneLevel (hot, 440.0);
        check (db (h2) > -40.0 && db (h2) < -10.0, "JFET stage: even harmonic on hot input (dB)", db (h2));
    }

    // --- Output stage clips near the rails ------------------------------------
    {
        rg::Params p;
        p.mix = 0.0f; p.volume = 1.0f;
        const auto y = render (p, 440.0, 2.0, 0.2);
        double peak = 0.0;
        for (double v : y) peak = std::max (peak, std::abs (v));
        check (peak < 8.0 && peak > 5.0, "output stage limits near the 9 V rails (V peak)", peak);
    }

    // --- LO range: tremolo-like, sample-accurate stability --------------------
    {
        rg::Params p;
        p.rangeHi = false; p.freq = static_cast<float> (posFor (2.0, false));
        const auto y = render (p, 440.0, 0.3, 1.0);
        // At 2 Hz, the amplitude envelope crosses zero 4 times per second.
        int lowBlocks = 0;
        const int block = static_cast<int> (fs / 200.0);
        for (size_t b = 0; b + static_cast<size_t> (block) < y.size(); b += static_cast<size_t> (block))
        {
            double pk = 0.0;
            for (int i = 0; i < block; ++i) pk = std::max (pk, std::abs (y[b + static_cast<size_t> (i)]));
            if (pk < 0.03) ++lowBlocks;
        }
        check (lowBlocks >= 3 && lowBlocks <= 30, "LO 2 Hz: amplitude dips through zero (5 ms blocks)", lowBlocks);
    }

    // --- Robustness: random settings and loud noise stay finite ---------------
    {
        rg::RingModCore core;
        core.prepare (fs, 2);
        rg::Lcg rng;
        std::vector<double> l (512), r (512);
        double* chans[] = { l.data(), r.data() };
        bool finite = true;
        double peak = 0.0;
        for (int blockIndex = 0; blockIndex < 2000; ++blockIndex)
        {
            rg::Params p;
            p.freq = static_cast<float> (0.5 + 0.5 * rng.next());
            p.lpf = static_cast<float> (0.5 + 0.5 * rng.next());
            p.mix = static_cast<float> (0.5 + 0.5 * rng.next());
            p.volume = static_cast<float> (0.5 + 0.5 * rng.next());
            p.exp = static_cast<float> (0.5 + 0.5 * rng.next());
            p.rangeHi = rng.next() > 0.0;
            p.sine = rng.next() > 0.0;
            p.expDest = static_cast<rg::ExpDest> ((blockIndex / 7) % 4);
            core.setParams (p);
            for (size_t i = 0; i < l.size(); ++i) { l[i] = 4.0 * rng.next(); r[i] = 4.0 * rng.next(); }
            core.process (chans, 2, 512);
            for (size_t i = 0; i < l.size(); ++i)
            {
                finite = finite && std::isfinite (l[i]) && std::isfinite (r[i]);
                peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
            }
        }
        check (finite, "random settings + loud noise: all output finite", finite ? 1.0 : 0.0);
        check (peak < 9.0, "random settings + loud noise: bounded (V peak)", peak);
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
