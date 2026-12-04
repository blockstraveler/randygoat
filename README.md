# RandyGoat Ring Mod

An AU and VST3 ring modulator for macOS (VST3 also builds on Linux). It models the
circuit of the Fairfield Circuitry *Randy's Revenge* pedal, working from its
published spec sheet and photos of the board.

> Unofficial and independent. Not affiliated with or endorsed by Fairfield Circuitry.
> "Randy's Revenge" is their product name; this plugin uses its own name and artwork.

![Editor](docs/editor.png)

## Controls

| Control | What it does |
|---|---|
| **VOLUME** | Output level. Unity gain at noon, up to +16.5 dB (audio-taper pot into a gain stage). |
| **MIX** | Fully dry to fully wet. |
| **LPF** | Cutoff of the 2nd-order low-pass on the **wet signal only**, 60 Hz – 12 kHz. |
| **FREQ** | Oscillator frequency within the selected range. The readout shows the actual Hz. |
| **SQ / SI** | Square or sine wave into the multiplier. |
| **LO / HI** | LO: 0.5 – 45 Hz (tremolo, chop). HI: 18 Hz – 2.4 kHz (bells, tuned intervals). |
| **Footswitch** | True bypass: when bypassed, the output is the input sample for sample. |
| **CV / EXP** | Stands in for the CV jack's expression pedal. Heel = the knob's setting, toe = the top of its range. **Target** picks what it sweeps (FREQ by default, as with the pedal's default micro-switch setting; or LPF, or both). Automate it from your DAW the way you'd rock a pedal. |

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
- **VCO:** a low-distortion sine (about −56 dB of 2nd and 3rd harmonic), with slow analogue drift of about ±5 cents. The square is a comparator on that sine, band-limited (polyBLEP) with op-amp slew. The ranges are exactly the manual's.
- **Multiplier:** the AD633 (MP1). Small input offsets reproduce the bleedthrough the manual mentions: the dry signal and the carrier leak through at about −40 to −50 dB, so the output never sounds sterile. The output saturates near the supply.
- **Low-pass:** two LM13700 OTAs (IC6/IC7) as a 2-pole state-variable low-pass, solved with zero-delay feedback, with the OTA's input range as a soft limit.
- **Output:** a TL072 on ±9 V (from the 7660 charge pump), clean until near the rails.
- The whole model runs at 4× oversampling at 44.1/48 kHz (2× at 88.2/96 kHz), so sum tones and square edges don't alias. Latency is 6 samples at 44.1/48 kHz, and is reported to the host.

Values the spec sheet doesn't give (the LPF range, the drift amount, the exact bleed levels) are reasonable guesses for the circuit. They're constants in [`Source/dsp/RingModCore.h`](Source/dsp/RingModCore.h), if you want to tune them by ear against a real pedal.

## Getting the macOS build

Every push runs [`.github/workflows/build-macos.yml`](.github/workflows/build-macos.yml) on a GitHub macOS runner. It builds universal (Apple Silicon + Intel) AU, VST3 and Standalone, runs the tests, `auval` and `pluginval`, and uploads **RandyGoat-macOS-universal** as a workflow artifact.

To install from that artifact, download and unzip it, then run:

```bash
bash install-mac.sh
```

This copies the plug-ins to `~/Library/Audio/Plug-Ins/{Components,VST3}` and clears the download quarantine. The builds are ad-hoc signed, not notarised, which is fine for your own machine. To distribute them, sign with a Developer ID and notarise.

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

- `tests/dsp_tests.cpp` (no JUCE needed) checks the model: VCO ranges, volume taper, sum and difference tones, the bleed levels, square-wave sidebands, that the LPF acts on the wet signal only, JFET harmonics, output clipping, LO-range tremolo, and stability under random settings.
- `tests/plugin_tests.cpp` exercises the plugin the way a host does: every common sample rate, blocks larger than promised, bit-exact bypass, state save and restore, mono and stereo layouts, and an editor render.
