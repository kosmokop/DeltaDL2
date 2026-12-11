# ADM-2 — Modeling Spec

Source: DeltaLab DL-2 Acousticomputer schematics (analog board 40-6001 sheets 1–2, EAR-2 board,
front panel 6003, shift-register digital board 6002 Rev D) and the 1980 owner's manual.
"Inspired by" product — working name ADM-2, final name TBD. Alien Enterprise.

Approach: **circuit-level codec, event-driven at the real clock.** Every clock edge of the
adaptive-delta-modulation encoder and of all six decoders is simulated (250 kHz – 1 MHz), with the
analog step-size network and integrators solved between edges. The bit memory is a real 1-bit FIFO
with the panel taps. Delay-time modulation therefore changes pitch, granular noise and slope
limiting together, exactly like the hardware. Analog stages around the codec run at an internal
rate of `floor(200 kHz / fs) × fs` (176.4 / 192 kHz).

Status markers: **[S]** read directly from the schematic · **[M]** from the manual ·
**[I]** inferred / not in the drawings — **verify on the bench**.

---

## 1. Clock and memory

| Item | Value | |
|---|---|---|
| Master clock | 1 MHz at X1 → 250 kHz at X4 | [M] p.11 |
| DELAY FACTOR | linear 1…4 (10 o'clock = X2, 12 = X2.5, 2 = X3) | [M] p.8 |
| VCO DEPTH | 10k log pot; cross-fades DELAY FACTOR ↔ LFO (at max, LFO sweeps the full 4:1) | [S] front panel RC9, [M] p.8 |
| VCO RATE | 10k log, 0–10 Hz; `rate = 10·k^2.5` (9 o'clock ≈ 0.3 Hz, 2 o'clock ≈ 3.6 Hz) | [M] p.9 |
| LFO shape | triangle (U52 integrator + Schmitt, zener-clamped) | [S]; manual says "sinusoidally" — check |
| Memory | shift registers, A = 38 000 bits, B = 22 000 bits (60 000 total) | [M] p.11 |
| Panel taps A (X1 ms) | .5 2 4 8 15 22 30 38 | [M] panel legend, [S] U13 4051 |
| Panel taps B (X1 ms) | .25 1 3 5 9 15 18 22 | [M], [S] U6 4051 |

**Reverb programs** — two 4052 dual 4-way muxes [S] (labels are X4 ms; bits = label × 250):

| sel | A long (U14 X) | A short (U14 Y) | B long (U7 X) | B short (U7 Y) |
|---|---|---|---|---|
| 0 | A60 | A20 / *panel A* | B36 | B12 / *panel B* |
| 1 | A88 | A32 | B52 | B20 |
| 2 | A120 | A44 | B72 | B24 |
| 3 | A152 | A52 | B88 | B32 |

Channel 0 of each Y mux goes through a 4053 (U10) that swaps in the front-panel tap → MANUAL mode [S].
**[I]** Program number → mux selects: A = bits 0–1, B = bits 2–3 (program counter wiring not legible).
SELECT steps ~2 programs/s [M]; RANDOM uses an LFSR, speed knob 0.3–18 steps/s [I].

SUSTAIN ON: input disconnected, A-out → B-in and B-out → A-in as a closed bit loop of 60 000 bits
(60 ms at X1 … 240 ms at X4) [M]. SAMPLE: sustain is on while the VCO raises the clock (pitch going up),
off while it falls [M].

Power-up: memory preloaded with the idle 0101 pattern (the hardware mutes for the first seconds).

## 2. ADM encoder (per channel; sheet 1 "A"/"B" ENCODER)

**Comparator node J** (LM311 +in, −in grounded) [S]:

| Source | Resistor |
|---|---|
| signal, after RC4 510 Ω / C35 10 nF | RC7 12k |
| feedback, after RC3 510 Ω / C36 22 nF | RC6 10k 1 % |
| integrator output (Eout) | RC8 10k 1 % |
| EAR-2 output | R3 11k |
| EAR-2 input | R5 100k (load) |

The EAR-2 16 µF tantalum between H and J is a short at audio; RC5 30k to +15 V only polarises it.

**EAR-2 board** [S]: unity Sallen-Key LPF (R4 = R5 = 100k, C1 = C4 = 100 pF → 15.9 kHz, Q 0.5)
followed by gain 1 + 1.5k/510 = 3.94. Fed back into J it gives ~0.95 positive loop gain at LF, so
the comparator sees the error with lows boosted ~26 dB (poles ≈ 390 Hz and 31 kHz) — a second-order
predictor. Modeled as the node equations, not as a block.

**Bit logic** [S]: 4015A latches the comparator (Q0 = bit, drives the 4053 A/B selects).
XOR(Q0,Q1) (4070) resets 4015B; 4015B (D tied high) clocks on a 33k-delayed edge → thermometer run
counter. Q1/Q2/Q3 = run ≥ 2/3/4 (i.e. 3/4/5 equal bits). Q3 also drives the 4053 C select.

**Step-size (syllabic) network** [S]:

| Node | Parts |
|---|---|
| X | Q1 → 301k, Q2 → 150k, Q3 → 75.0k (1 %) into C43 4700 pF; R80 100k to Y |
| Y | C41 220 pF; R78 10.0k from 4053 'z' (= Vs when Q3, else 0 V); R77 3M from trim RT9 |
| Z | R76 10.0k / C38 220 pF → U11a (+) |
| Vs | U11a gain 1 + R71/R70 = 1.1, D4 into C42 1 µF (peak hold), D5 anti-saturation |

So while 5+ equal bits run (slope overload) Y is pulled to Vs and Vs ratchets up by 0.1·X per op-amp
settling time — exponential step growth, limited by the TL082 output current into 1 µF (modeled at
25 mA → 25 V/ms). When the run breaks, Vs bleeds through R71+R70 (110k), the integrator input
resistor and R78.

**Polarity switch + integrator** [S]: 4053: bit 0 → x = Vs, y = 0; bit 1 → x = 0, y = Vs.
Differential leaky integrator U11b: R75 = R79 = 30.1k 1 %, C39 = C40 = 1000 pF, R74 = R72 = 1M
(τ = 1 ms, leak corner 159 Hz). Integrator output clips at ±13.5 V.

## 3. Decoders (sheet 2, six of them)

Same circuit as the encoder minus comparator and EAR-2, **but R189/R185 = 100k** → output is
30.1/100 = 0.301 × the encoder integrator. Per channel: OUT (panel tap), LONG, SHORT (program taps).

**[I] Tracking.** As drawn, the decoder's C101 is bled through 100k instead of 30.1k, so its step
size decays ~3× slower than the encoder's. Simulated literally this gives +7 dB at 50 Hz and makes
MAX feedback run away — but the spec sheet says the response is flat, so something (factory trims,
a part not in these drawings) must match them. Default **DEC TRACKING = MATCH** (decoder bleed =
encoder's). DRAWN reproduces the schematic literally — a character control, and **the first thing to
measure on your unit** (see §7).

## 4. Input / feedback analog paths

| Stage | Parts | |
|---|---|---|
| Pre-emphasis | +16.8 dB shelf, zero 2.06 kHz / pole 14.2 kHz (exact inverse of the output de-emphasis) | [I] input board not in the set |
| U37b | MFB LPF: R173/R174 100k in, R179 240k fb, R178 51k, C96 330 pF, C95 27 pF → gain −2.4, f0 ≈ 15 kHz | [S] |
| REVERB MIX | 10k lin dual, SHORT ↔ LONG; wipers coupled through R16 10k (solved as a 2-node network) | [S] |
| FEEDBACK | 100k lin + unity op-amp: out = (2k−1)·mix, null at centre | [S] |
| LO EQ | C8 0.1 µF into R10 2k + RC5 100k log rheostat → 15.6 Hz (FLAT) … 800 Hz (CUT) | [S], matches [M] |
| HI EQ | R12 1.5k + RC6 10k lin into C5 0.01 µF → 10.6 kHz (FLAT) … 1.38 kHz (CUT) | [S], matches [M] |
| U37a phase shifter | R177/R176 200k, C94 120 pF, R175 200k + C75 220 pF (allpass ≈ 3.6 kHz, LP above 6.6 kHz) | [S] |
| Loop gain | scaled so the worst case at MAX = 0.98 (manual 3.5); measured peak 0.976 @ 200–400 Hz | [M] |

**[I]** The manual describes the PARALLEL feedback as a "figure-eight" between channels; on the
schematic each channel's feedback returns to its own encoder (pin 61 → U37a) and the cross-talk is
R16. Modeled as drawn.

## 5. Output path

U47 de-emphasis (R15 3k, R16 510 Ω + C11 22 nF), C9 0.1 µF / R17 150k HPF (10.6 Hz), U3 Sallen-Key
LPF (R18 = R19 = 22k, C8 680 pF, C10 120 pF → 25.3 kHz, Q 1.19) [S]. IMAGE (input and output) is
behavioural [I]: AØB mixes an inverted, two-stage-allpass-rotated copy of the opposite channel,
cancelling centred midrange; REV swaps channels [M]. OUTPUT MIX is a linear SOURCE/DELAY cross-fade.

## 6. Calibration

| Constant | Value | Meaning |
|---|---|---|
| kInV | 3.375 V per full scale | 0 dBFS lights the 0 dB PEAK LED; clip is +6 dB above (manual: 6 dB headroom over the LED) |
| PEAK LED 0 dB | integrator 6.75 V peak | [I] |
| SLEW LED 0 dB | Vs = 6.5 V | [I] |
| Codec trim | wiper 0–15 V via R77 3M; default 3.75 V → idle step ≈ 6.5 mV | [I] factory setting unknown |
| Wet gain | unity at 1 kHz | rear OUTPUT LEVEL is factory-set to unity [M] |

Measured (Tests/CalibrationTest.cpp, 48 kHz): unity gain, THD+N 0.05 % (−12 dBFS, 1 kHz), response
−0.2 dB @ 50 Hz … +1.2 dB @ 10 kHz, all panel taps exact at X1 and X4, idle noise −136 dBFS (X1) /
−107 dBFS (X4), MAX feedback tail decays ≈ 6 dB/s. CPU 6–16 % of one core.

## 7. Bench A/B checklist (when the unit is back)

1. **Bitstream**: logic analyser on 4015A Q0 (encoder DATA OUT) with 1 kHz at 0 dB LED level — compare
   run-length histograms with the model (`Encoder::c.run`).
2. **Step size**: scope U11a pin 1 / C42 (enc) and C101 (dec) on a tone burst: attack slope and decay τ.
   Decides MATCH vs DRAWN tracking and the real Imax.
3. **EAR-2**: confirm the H/J wiring and the sign of its feedback (scope J during a sine).
4. **Program map**: step SELECT and scope which taps reach the LONG/SHORT decoders (fills the program table).
5. **LFO shape** at U46 pin 1 (triangle vs rounded).
6. **Input board**: actual pre-emphasis network and gain from XLR/jack to U37b.
7. **Levels**: input level for the 0 dB PEAK LED at max INPUT LEVEL; integrator swing at clip.
8. Null-test renders: impulses at each tap X1/X2.5/X4, sweeps, high-feedback tails, idle noise.
