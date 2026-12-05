# RandyGoat Ring Mod

A stereo AU and VST3 ring modulator for macOS (VST3 also builds on Linux). It models the
circuit of the Fairfield Circuitry *Randy's Revenge* pedal, working from its
published spec sheet and photos of the board.

> Unofficial and independent. Not affiliated with or endorsed by Fairfield Circuitry.
> "Randy's Revenge" is their product name; this plugin uses its own name and artwork.

![Editor](docs/editor.png)

## Stereo

There are two complete pedal circuits, **L** and **R**. Each has its own VCO and a full set of controls. The plugin runs stereo → stereo, mono → stereo (the one input feeds both sides), or mono → mono (left side only).

| Stereo control | What it does |
|---|---|
| **CONTROLS: SPLIT / LINK** | SPLIT: each side uses its own knobs and switches. LINK: the right side uses the left side's (the right panel greys out). |
| **OSC SYNC: FREE / LOCK** | FREE: two independent oscillators. Like two real pedals, each is calibrated slightly off (±0.4 %) and drifts on its own, so at the same setting they slowly beat against each other. LOCK: the right oscillator follows the left one's frequency, offset by PHASE. Its own FREQ and LO/HI are then ignored. |
| **PHASE** | The right oscillator's offset from the left, 0–360°, when locked. 0°: identical carriers. 180°: opposite polarity. 90° in the LO range: an auto-panner (the two sides' tremolo alternates). A phase-locked loop glides into the lock and to new offsets (~15 ms) instead of clicking. |

LINK and LOCK are independent. LINK + LOCK + PHASE gives one set of knobs with a stereo spread set by PHASE. SPLIT + LOCK gives one rate with different filters, mixes or waveforms per side.

## Controls (per side)

| Control | What it does |
|---|---|
| **VOLUME** | Output level. Unity gain at noon, up to +16.5 dB (audio-taper pot into a gain stage). |
| **MIX** | Fully dry to fully wet. |
| **LPF** | Cutoff of the 2nd-order low-pass on the **wet signal only**, 60 Hz – 12 kHz. |
| **FREQ** | Oscillator frequency within the selected range. The readout shows the actual Hz. |
| **SQ / SI** | Square or sine wave into the multiplier. |
| **LO / HI** | LO: 0.5 – 45 Hz (tremolo, chop). HI: 18 Hz – 2.4 kHz (bells, tuned intervals). |
| **Footswitch** | True bypass of both sides: when bypassed, the output is the input sample for sample. |
| **CV jack** | See below. |

## CV jack and switch program

This follows the pedal's Programmer's Reference Manual. The CV jack's **tip** and **ring** reach the circuit through six micro-switches: **1–3** connect the tip to CVO, CVF or OSC, and **4–6** connect the ring to CVO, CVF or REF.

- **CVO / CVF** are the oscillator and filter frequency inputs. Their voltage is added to the FREQ or LPF knob: with the knob at minimum, 0–5 V sweeps the whole range. Inputs tolerate −10 V to +10 V.
- **OSC** is the oscillator's output, and also the multiplier's carrier input. Its output impedance is high, so anything driving that net replaces the oscillator: an external carrier, or REF. With REF on it, the carrier is a steady +5 V and the pedal becomes a plain variable low-pass filter. The readout then shows **EXT CARRIER** or **LPF ONLY**.
- **REF** is +5 V, which powers an expression pedal plugged into the jack.

Any combination of switches works the way the circuit would, including ones the manual doesn't list. For example, OSC and CVO on the tip at once make the oscillator modulate its own frequency.

**CV JACK** sets what is plugged in:

| Choice | Meaning |
|---|---|
| Nothing | The tip and ring carry only what the pedal puts on them (e.g. OSC out). |
| Exp pedal | Ring = top of the pot, tip = wiper. Needs switch 6 (REF) on the ring. The **EXP PEDAL** slider is its position, so automate it like a treadle. |
| CV: tip + ring / CV: ring / CV: tip | CV comes in on the **sidechain**: left = tip, right = ring (a mono sidechain feeds both); 1.0 = 5 V. A conductor without CV stays free, for example to send OSC out on the tip while CV comes in on the ring. |
| Tip-ring jumper | A plug with tip and ring shorted together, e.g. to put REF onto OSC. |

**CV Out** is an optional second output bus (off by default): left = tip, right = ring, at 1.0 = 5 V. With switch 3 on, this is the oscillator's output, which turns the plugin into a stand-alone VCO. Enable the bus in hosts that support extra effect outputs (most VST3 hosts; Logic doesn't offer extra outputs on audio effects).

**PROGRAM** sets the switches and the CV JACK in one step:

| Program | Switches | Jack |
|---|---|---|
| Exp pedal → osc (default) | 1, 6 | Exp pedal |
| Exp pedal → LPF | 2, 6 | Exp pedal |
| Exp pedal → osc + LPF | 1, 2, 6 | Exp pedal |
| CV tip → osc, ring → LPF | 1, 5 | CV: tip + ring |
| Tip = osc out, ring → osc (VCO) | 3, 4 | CV: ring |
| Tip = osc out, ring → LPF | 3, 5 | CV: ring |
| External carrier (tip → OSC) | 3 | CV: tip |
| Filter only (REF → OSC) | 3, 6 | Tip-ring jumper |
| Osc self-mod (OSC → CVO) | 1, 3 | Nothing |
| Osc sweeps LPF (OSC → CVF) | 2, 3 | Nothing |

The first six are the manual's example programs. The rest come from its notes on OSC, or are combinations the circuit allows. The jack is shared by both sides: CVO and CVF reach both, a carrier forced onto OSC feeds both multipliers, and OSC out is the left oscillator.

**External carrier:** to ring-modulate one track with another, choose that program, then route the other track to the plugin's sidechain.

## How it's modelled

Signal flow, from the block diagram in the manual and the parts on the board:

```
IN -> JFET buffer -+--------------------------------------------+-> MIX -> VOLUME -> output op-amp -> OUT
                   |                                            |
                   +-> 4-quadrant multiplier -> 2-pole OTA LPF --+
                              ^
                    VCO (sine, or square from a comparator)
```

- **Input:** a discrete JFET stage (Q2). Modelled as a square-law curve with its bias off-centre: clean at normal levels, adding gentle even-harmonic compression on hot input. Coupling capacitors are modelled as high-passes.
- **CV jack:** the switch bank is solved as a small circuit. Each group of joined nodes is a net; its voltage is the average of its strong drivers (REF, CV in, an expression pedal's wiper), else the oscillator if OSC is on it, else 0 V. CV is applied per sample at the oversampled rate, so audio-rate CV does FM.
- **VCO:** a low-distortion sine (about −56 dB of 2nd and 3rd harmonic), with slow analogue drift of about ±5 cents. The square is a comparator on that sine, band-limited (polyBLEP) with op-amp slew. The ranges are exactly the manual's.
- **Multiplier:** the AD633 (MP1). Small input offsets reproduce the bleedthrough the manual mentions: the dry signal and the carrier leak through at about −40 to −50 dB, so the output never sounds sterile. The output saturates near the supply.
- **Low-pass:** two LM13700 OTAs (IC6/IC7) as a 2-pole state-variable low-pass, solved with zero-delay feedback, with the OTA's input range as a soft limit.
- **Output:** a TL072 on ±9 V (from the 7660 charge pump), clean until near the rails.
- The whole model runs at 4× oversampling at 44.1/48 kHz (2× at 88.2/96 kHz), so sum tones and square edges don't alias. Latency is 6 samples at 44.1/48 kHz, and is reported to the host.

Values the spec sheet doesn't give (the LPF range, the drift amount, the exact bleed levels) are reasonable guesses for the circuit. They're constants in [`Source/dsp/RingModCore.h`](Source/dsp/RingModCore.h), if you want to tune them by ear against a real pedal.

## Getting the macOS build

**Download:** the [latest-mac release](https://github.com/blockstraveler/randygoat/releases/tag/latest-mac) has universal (Apple Silicon + Intel) builds:

- `RandyGoat-macOS-universal.zip`: AU, VST3, Standalone app and `install-mac.sh`
- `RandyGoat-AU-macOS-universal.zip` and `RandyGoat-VST3-macOS-universal.zip`: one format each

Unzip `RandyGoat-macOS-universal.zip`, then run:

```bash
bash install-mac.sh
```

This copies the plug-ins to `~/Library/Audio/Plug-Ins/{Components,VST3}` and clears the download quarantine. The builds are ad-hoc signed, not notarised, which is fine for your own machine. To distribute them, sign with a Developer ID and notarise.

Every push runs [`.github/workflows/build-macos.yml`](.github/workflows/build-macos.yml) on GitHub's macOS runner. It builds, runs the tests, `auval` and `pluginval`, then republishes the `latest-mac` release from the newest build of the development branch.

## Building it yourself

You need CMake ≥ 3.22 and Xcode (macOS) or a C++17 compiler. JUCE 9.0.6 is downloaded automatically.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
```

```bash
cmake --build build --config Release -j 8
```

```bash
ctest --test-dir build --output-on-failure
```

The plug-ins end up in `build/RandyGoat_artefacts/Release/`. Add `-DRG_COPY_PLUGIN=ON` to copy them into your plug-in folders after every build. To use an existing JUCE checkout, add `-DRG_JUCE_DIR=/path/to/JUCE`.

On Linux, install JUCE's dependencies first (`libasound2-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libxcomposite-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev`). The build gives you VST3 and Standalone.

## Tests

- `tests/dsp_tests.cpp` (no JUCE needed) checks the model: VCO ranges, volume taper, sum and difference tones, the bleed levels, square-wave sidebands, that the LPF acts on the wet signal only, JFET harmonics, output clipping, LO-range tremolo, and stability under random settings. For stereo, it checks that each side follows its own controls, that LINK works, that LOCK runs both sides at the left's rate with the right phase (0°, 90° and 180° correlations, plus the LO auto-pan), and that free-running oscillators drift apart.
- `tests/plugin_tests.cpp` exercises the plugin the way a host does: every common sample rate, blocks larger than promised, bit-exact bypass, state save and restore, mono, stereo and mono → stereo layouts, and editor renders.
