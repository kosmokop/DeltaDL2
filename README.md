# ADM-2 (working name)

**Alien Enterprise** — a stereo adaptive-delta-modulation delay, reverb and flanger, modeled at circuit
level from the schematics of a 1980 rack unit (inspired by the DeltaLab DL-2 Acousticomputer).
Not affiliated with or endorsed by DeltaLab; product names are their owners' trademarks.

![panel](docs/panel.png)

## What's modeled

- The **ADM codec itself**, clock edge by clock edge at 250 kHz – 1 MHz: comparator node with the EAR-2
  second-order predictor, 4015/4070 run counter, resistor-DAC + peak-hold step-size network, 4053
  polarity switch and leaky differential integrator. One encoder and three decoders per channel.
- **1-bit shift-register memory** with the exact panel taps (A .5–38 ms, B .25–22 ms at X1, ×4 at X4)
  and the 16 four-tap reverb programs from the 4052 muxes.
- **Time base**: DELAY FACTOR 1–4, VCO DEPTH/RATE (pitch, Doppler, vibrato, flange sweeps) — modulating
  the clock, so pitch, noise and slope limits all move together.
- **Feedback**: REVERB MIX (with the R16 cross-coupling), bipolar FEEDBACK, LO/HI EQ, the U37a phase
  shifter, re-encoded on every pass. SUSTAIN (clean bit loop), SAMPLE, MANUAL/HOLD/SELECT/RANDOM programs,
  PARALLEL/SERIAL modes.
- Input/output filters, pre/de-emphasis, IMAGE matrices, MIX, BYPASS, rear OUTPUT LEVEL.
- Internal trims: **CODEC TRIM** (idle step size) and **DEC TRACKING** (MATCH = flat, as specified;
  DRAWN = decoder loading exactly as the schematic shows — breathing and LF lift).

See [DESIGN.md](DESIGN.md) for every component value, what's inferred, and the bench A/B checklist.

## Build

```
cmake -B build -DJUCE_DIR=/path/to/JUCE        # or omit JUCE_DIR to download JUCE 8.0.4
cmake --build build --config Release
```

Formats: VST3 + Standalone (+ AU on macOS). GitHub Actions builds a Windows installer (Inno Setup,
choose your VST3 folder) and macOS zips on every push; tag `vX.Y.Z` to attach them to a release.

Tests (no JUCE needed):

```
g++ -O2 -std=c++17 -ISource Tests/CalibrationTest.cpp -o calib && ./calib
g++ -O2 -std=c++17 -ISource Tests/DemoRender.cpp -o demo && ./demo renders
```

Latency: reported to the host (16 samples at 44.1/48 kHz, from the oversampling filters).
