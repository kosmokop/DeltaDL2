#pragma once
//==============================================================================
// ADM-2 engine — circuit-level model of a 1980 adaptive-delta-modulation
// stereo delay / "acoustic computer" (DeltaLab DL-2 style).
//
// JUCE-free. Everything here is taken from the analog-board, digital-board and
// front-panel schematics; see DESIGN.md for the component list and the places
// where behaviour had to be inferred.
//
// Signal flow per channel (internal rate fi = os * host rate, ~176-200 kHz):
//
//   in -> pre-emphasis -> [IMAGE/MODE] -> U37b MFB LPF (x-2.4) -> RC4/C35 -> Va ---+
//                                                                                   |
//   reverb decoders -> REVERB MIX (+R16 coupling) -> FEEDBACK pot -> LO/HI EQ        |
//                   -> U37a phase shifter -> RC3/C36 --------------------------> Vb-+
//                                                                                   v
//   ADM encoder (clocked 250 kHz..1 MHz): J-node + EAR-2 predictor + LM311 + 4015
//       run counter + step-size network + 4053 + differential leaky integrator
//                                   |
//                           1-bit shift-register memory (A 38k bits, B 22k bits)
//                                   |
//   output decoder (same circuit, 100k integrator R) -> U47 de-emphasis -> HPF
//       -> U3 Sallen-Key 25 kHz LPF -> out
//
// The codec runs event-driven at the real clock: every clock edge is simulated.
// Delay-time modulation therefore changes pitch, granular noise and slope
// limits together, exactly as the hardware does.
//==============================================================================

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace adm
{
constexpr float kPi   = 3.14159265358979f;
constexpr double kPiD = 3.14159265358979323846;
constexpr float kVsat = 13.5f;   // TL082 swing on +/-15 V
constexpr float kVlogic = 15.0f; // CMOS on +15 V

inline float clampf (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

//------------------------------------------------------------------------------
// Front-panel tap tables (bits at the 1 MHz X1 clock = microseconds at X1).
// From the panel LED legends: A x1 = .5 2 4 8 15 22 30 38 ms,
//                             B x1 = .25 1 3 5 9 15 18 22 ms.
//------------------------------------------------------------------------------
constexpr std::array<int, 8> kTapA { 500, 2000, 4000, 8000, 15000, 22000, 30000, 38000 };
constexpr std::array<int, 8> kTapB { 250, 1000, 3000, 5000,  9000, 15000, 18000, 22000 };
constexpr int kBankA = 38000;  // shift-register length, channel A
constexpr int kBankB = 22000;  // channel B

// Reverb program taps, from the two 4052 muxes on the digital board (U14, U7).
// Labels there are in "x4 ms"; bits = label * 250.
//   U14 X (A long):  A60  A88  A120 A152      U14 Y (A short): A20* A32 A44 A52
//   U7  X (B long):  B36  B52  B72  B88       U7  Y (B short): B12* B20 B24 B32
// (*) channel 0 of each Y mux goes through a 4053 (U10) that swaps in the
//     front-panel tap in MANUAL mode.
constexpr std::array<int, 4> kRevALong  { 15000, 22000, 30000, 38000 };
constexpr std::array<int, 4> kRevAShort {  5000,  8000, 11000, 13000 };
constexpr std::array<int, 4> kRevBLong  {  9000, 13000, 18000, 22000 };
constexpr std::array<int, 4> kRevBShort {  3000,  5000,  6000,  8000 };

//------------------------------------------------------------------------------
// TPT one-pole (bilinear, pre-warped) and a generic biquad built from an analog
// prototype.
//------------------------------------------------------------------------------
struct OnePole
{
    float g = 0, s = 0;
    void setLP (float fc, float fs) { float w = std::tan (kPi * std::min (fc, 0.45f * fs) / fs); g = w / (1 + w); }
    float lp (float x) { float v = (x - s) * g; float y = v + s; s = y + v; return y; }
    float hp (float x) { return x - lp (x); }
    void reset() { s = 0; }
};

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    float process (float x) { float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }

    // H(s) = (n2 s^2 + n1 s + n0) / (d2 s^2 + d1 s + d0), bilinear with prewarp at fw.
    void setAnalog (double n2, double n1, double n0, double d2, double d1, double d0, double fs, double fw)
    {
        double wc = 2 * kPiD * fw;
        double k  = wc / std::tan (wc / (2 * fs));
        double k2 = k * k;
        double A0 = d2 * k2 + d1 * k + d0;
        b0 = float ((n2 * k2 + n1 * k + n0) / A0);
        b1 = float ((2 * n0 - 2 * n2 * k2) / A0);
        b2 = float ((n2 * k2 - n1 * k + n0) / A0);
        a1 = float ((2 * d0 - 2 * d2 * k2) / A0);
        a2 = float ((d2 * k2 - d1 * k + d0) / A0);
    }
};

//------------------------------------------------------------------------------
// The ADM codec core: step-size network + polarity switch + differential leaky
// integrator. Shared by the encoder (Rint = 30.1k) and decoders (Rint = 100k).
//
//   4015A  : bit shift register, Q0 drives the 4053 A/B selects
//   4070   : XOR(Q0,Q1) resets 4015B; 4015B shifts in '1' on a delayed clock
//            -> thermometer run counter, Q1/Q2/Q3 = run >= 2/3/4
//   DAC    : Q1 301k, Q2 150k, Q3 75k into X (C43 4700 pF), X -> R80 100k -> Y
//   Y      : C41 220 pF, R78 10k from 4053 'z' (= Vs when Q3, else 0), R77 3M trim
//   Z      : R76 10k / C38 220 pF -> U11a (+), gain 1 + 10k/100k = 1.1
//   Vs     : U11a -> D4 -> C42 1 uF (peak hold); bleeds via R71+R70 (110k), the
//            integrator input resistor and R78
//   4053   : bit 0 -> x = Vs, y = 0 ; bit 1 -> x = 0, y = Vs
//   integ. : U11b, R75 / C39 || R74 on (+), R79 on (-), C40 || R72 feedback
//------------------------------------------------------------------------------
struct CodecCoefs
{
    float eX, eY, eZ, eP, eW, dtOverC42, chargeMax, chargeK;
};

struct Codec
{
    // values
    float Rint = 30.1e3f;
    static constexpr float Rleak = 1.0e6f, Cint = 1.0e-9f;
    static constexpr float R82 = 301e3f, R83 = 150e3f, R81 = 75e3f, R80 = 100e3f;
    static constexpr float R78 = 10e3f, R77 = 3e6f, R76 = 10e3f;
    static constexpr float C43 = 4.7e-9f, C41 = 220e-12f, C38 = 220e-12f, C42 = 1e-6f;
    static constexpr float Rbleed = 110e3f;
    static constexpr float Imax = 25e-3f;   // TL082 output current into C42

    float trimV = 3.75f;  // RT9/RT15-style trim wiper voltage via R77 3M (sets idle step)
    float invRint = 1 / 30.1e3f;
    float invRload = 1 / 30.1e3f;   // resistor that bleeds C42 through the 4053 (see DESIGN.md: tracking)
    static constexpr float iR82 = 1 / R82, iR83 = 1 / R83, iR81 = 1 / R81, iR80 = 1 / R80;
    static constexpr float iR78 = 1 / R78, iR77 = 1 / R77, iR76 = 1 / R76, iRbleed = 1 / Rbleed;
    static constexpr float invGX = 1 / (iR82 + iR83 + iR81 + iR80);
    static constexpr float invGY = 1 / (iR80 + iR78 + iR77 + iR76);

    // state
    float X = 0, Y = 0, Z = 0, Vs = 0.02f, p = 0, w = 0;
    uint8_t q0 = 0, q1 = 0;
    int run = 0;

    void reset()
    {
        X = Y = Z = p = w = 0; Vs = 0.02f; q0 = q1 = 0; run = 0;
    }

    static float gX() { return 1 / R82 + 1 / R83 + 1 / R81 + 1 / R80; }
    static float gY() { return 1 / R80 + 1 / R78 + 1 / R77 + 1 / R76; }

    void setRint (float r) { Rint = r; invRint = 1 / r; invRload = 1 / r; }
    void setLoad (float r) { invRload = 1 / r; }

    void makeCoefs (CodecCoefs& k, float dt) const
    {
        k.eX = std::exp (-dt * gX() / C43);
        k.eY = std::exp (-dt * gY() / C41);
        k.eZ = std::exp (-dt / (R76 * C38));
        const float Rp = (Rint * Rleak) / (Rint + Rleak);
        k.eP = std::exp (-dt / (Rp * Cint));
        k.eW = std::exp (-dt / (Rleak * Cint));
        k.dtOverC42 = dt / C42;
        k.chargeMax = Imax * dt / C42;
        k.chargeK   = 1 - std::exp (-dt / 1.0e-6f);   // op-amp/diode loop ~1 us
    }

    // Clock edge: latch the new bit and update the run counter (4015A/4070/4015B).
    inline void clock (uint8_t bit)
    {
        q1 = q0; q0 = bit;
        run = (q0 == q1) ? std::min (run + 1, 4) : 0;
    }

    // Advance the analog network over one clock period with switches fixed.
    inline void advance (const CodecCoefs& k)
    {
        const float v1 = run >= 2 ? kVlogic : 0.f;
        const float v2 = run >= 3 ? kVlogic : 0.f;
        const float q3 = run >= 4 ? 1.f : 0.f;
        const float v3 = q3 * kVlogic;

        // X: resistor DAC into C43, loaded by R80 toward Y
        const float Xinf = (v1 * iR82 + v2 * iR83 + v3 * iR81 + Y * iR80) * invGX;
        X = Xinf + (X - Xinf) * k.eX;

        // Y: X via R80, 4053 'z' via R78, trim via R77, Z via R76
        const float zV = q3 * Vs;
        const float Yinf = (X * iR80 + zV * iR78 + trimV * iR77 + Z * iR76) * invGY;
        Y = Yinf + (Y - Yinf) * k.eY;

        Z = Y + (Z - Y) * k.eZ;

        // Vs: precision peak follower onto C42
        const float target = std::min (1.1f * Z, kVsat);
        if (target > Vs)
        {
            Vs += std::min ((target - Vs) * k.chargeK, k.chargeMax);
        }
        else
        {
            float I = Vs * iRbleed + (Vs - p) * invRload + q3 * (Vs - Y) * iR78;
            Vs = std::max (0.f, Vs - I * k.dtOverC42);
        }

        // 4053 + differential integrator
        const float x  = q0 ? 0.f : Vs;
        const float y  = q0 ? Vs  : 0.f;
        const float pOld = p;
        const float pInf = x * (Rleak / (Rint + Rleak));
        p = pInf + (p - pInf) * k.eP;
        const float pm = 0.5f * (p + pOld);
        const float wInf = -Rleak * (y - pm) * invRint;
        w = wInf + (w - wInf) * k.eW;

        // integrator output clips at the rails
        const float o = w + p;
        if (o > kVsat) w = kVsat - p;
        else if (o < -kVsat) w = -kVsat - p;
    }

    float out() const { return w + p; }
};

//------------------------------------------------------------------------------
// Encoder = codec + comparator node J + EAR-2 board predictor.
//
// J (LM311 +in) sums:  node A (signal, RC7 12k), node B (feedback, RC6 10k),
// integrator output (RC8 10k), EAR-2 output (R3 11k), EAR-2 input (R5 100k).
// EAR-2: unity Sallen-Key LPF (R4=R5=100k, C1=C4=100pF -> 15.9 kHz, Q 0.5)
// followed by x(1 + 1.5k/510) = 3.94. Fed back into J this gives a loop gain of
// ~0.95 at LF: the comparator sees the error with its low frequencies boosted
// ~26 dB (a second-order predictor).
//------------------------------------------------------------------------------
struct Encoder
{
    Codec c;
    float n1 = 0, n2 = 0;   // EAR-2 filter states
    float J = 0;

    static constexpr float Ga = 1 / 12e3f, Gb = 1 / 10e3f, G8 = 1 / 10e3f, G3 = 1 / 11e3f, G5 = 1 / 100e3f;
    static constexpr float Gtot = Ga + Gb + G8 + G3 + G5;
    static constexpr float R = 100e3f, C = 100e-12f, Kear = 1.f + 1500.f / 510.f;

    void reset() { c.reset(); n1 = n2 = J = 0; }

    float vear() const { return clampf (Kear * n2, -kVsat, kVsat); }

    inline float node (float Va, float Vb) const
    {
        return (Ga * Va + Gb * Vb + G8 * c.out() + G3 * vear() + G5 * n1) / Gtot;
    }

    // One clock period: decide the bit at the edge, then evolve the analog parts.
    inline uint8_t tick (float Va, float Vb, const CodecCoefs& k, float dt, int nsub)
    {
        J = node (Va, Vb);
        const uint8_t bit = J > 0.f ? 1 : 0;
        c.clock (bit);
        c.advance (k);

        const float h = dt / float (nsub);
        for (int i = 0; i < nsub; ++i)
        {
            const float j  = node (Va, Vb);
            // C4 dn2/dt = (n1-n2)/R ;  C1 d(n1-n2)/dt = (j-n1)/R - (n1-n2)/R
            const float d2 = (n1 - n2) / (R * C);
            const float d12 = ((j - n1) / R - (n1 - n2) / R) / C;
            n2 += h * d2;
            n1 += h * (d2 + d12);
        }
        return c.q0;
    }
};

//------------------------------------------------------------------------------
// Bit memory: one ring per channel, shared clock.
//------------------------------------------------------------------------------
struct BitRing
{
    static constexpr int N = 65536, M = N - 1;
    std::vector<uint8_t> b = std::vector<uint8_t> (N, 0);
    int w = 0;
    inline void push (uint8_t v) { w = (w + 1) & M; b[(size_t) w] = v; }
    inline uint8_t at (int d) const { return b[(size_t) ((w - d) & M)]; }
    void clear() { for (size_t i = 0; i < b.size(); ++i) b[i] = (uint8_t) (i & 1); }   // idle 0101 pattern
};

//------------------------------------------------------------------------------
// Area integrator: turns the piecewise-linear decoder output (one point per
// clock edge) into exact box averages on the internal sample grid.
//------------------------------------------------------------------------------
struct Binner
{
    float lastT = 0, lastV = 0;
    std::array<float, 4> acc {};   // ring of bins, indexed by sample index & 3

    void reset() { lastT = 0; lastV = 0; acc.fill (0); }

    // t is absolute time in internal samples (relative to a moving origin).
    inline void add (float t, float v)
    {
        float t0 = lastT, v0 = lastV;
        while (true)
        {
            const float b = std::floor (t0);
            const float edge = b + 1.f;
            if (t <= edge)
            {
                acc[(size_t) ((int) b & 3)] += 0.5f * (v0 + v) * (t - t0);
                break;
            }
            const float ve = v0 + (v - v0) * (edge - t0) / (t - t0);
            acc[(size_t) ((int) b & 3)] += 0.5f * (v0 + ve) * (edge - t0);
            t0 = edge; v0 = ve;
        }
        lastT = t; lastV = v;
    }

    inline float take (int bin) { float v = acc[(size_t) (bin & 3)]; acc[(size_t) (bin & 3)] = 0; return v; }
    void shiftOrigin (float d) { lastT -= d; }
};

//------------------------------------------------------------------------------
// Parameters (front-panel controls).
//------------------------------------------------------------------------------
enum class Sustain { Off, On, Sample };
enum class ProgMode { Manual, Hold, Select, Random };

struct Params
{
    float inLevelDb = 0;      // INPUT LEVEL
    float inImage   = 0;      // 0 NORM .. 0.5 AØB .. 1 REV
    Sustain sustain = Sustain::Off;
    bool serial     = false;  // MODE
    ProgMode progMode = ProgMode::Manual;
    int program     = 0;      // HOLD program 0..15
    float randomSpeed = 0.5f; // RANDOM knob 0..1
    int tapA = 4, tapB = 3;   // DELAY A / B toggles, 0..7
    float revMix    = 0.75f;  // 0 SHORT .. 0.5 EQUAL .. 1 LONG
    float lowEq     = 1;      // 0 CUT .. 1 FLAT
    float highEq    = 1;      // 0 CUT .. 1 FLAT
    float feedback  = 0;      // -1 MAX(-) .. +1 MAX(+)
    float delayFactor = 1;    // x1 .. x4
    float vcoDepth  = 0;      // 0..1 (knob position)
    float vcoRate   = 0;      // 0..1 (knob position)
    float outImage  = 0;      // 0 NORM .. 0.5 AØB .. 1 REV
    float mix       = 1;      // 0 SOURCE .. 0.5 EQUAL .. 1 DELAY
    bool bypass     = false;
    float outLevelDb = 0;     // rear-panel OUTPUT LEVEL
    float trim      = 0.25f;  // codec idle-step trim (RT9/RT15), 0..1 of the + range
    float tracking  = 0;      // 0 = decoders matched to encoder, 1 = as drawn (100k load)
};

//------------------------------------------------------------------------------
// Front-end / back-end analog stages (run at the internal rate).
//------------------------------------------------------------------------------
struct InputStage
{
    Biquad pre;   // pre-emphasis (inverse of U47 de-emphasis): zero 2.06k, pole 14.2k
    Biquad mfb;   // U37b multiple-feedback LPF, gain -2.4
    OnePole rc;   // RC4 510R / C35 10nF
    void setup (float fi)
    {
        const double C = 22e-9, Ra = 510, Rb = 3000 + 510;
        // pre: (1 + s Rb C) / (1 + s Ra C)
        pre.setAnalog (0, Rb * C, 1, 0, Ra * C, 1, fi, 1 / (2 * kPiD * Ra * C));
        // MFB: R1 100k (in), R2 240k (fb), R3 51k, C1 330p (gnd), C2 27p (fb)
        const double R1 = 100e3, R2 = 240e3, R3 = 51e3, C1 = 330e-12, C2 = 27e-12;
        const double d2 = R2 * R3 * C1 * C2;
        const double d1 = C2 * (R2 + R3 + R2 * R3 / R1);
        mfb.setAnalog (0, 0, -R2 / R1, d2, d1, 1, fi, 1 / (2 * kPiD * std::sqrt (d2)));
        rc.setLP (float (1 / (2 * kPiD * 510 * 10e-9)), fi);
    }
    void reset() { pre.reset(); mfb.reset(); rc.reset(); }
};

struct OutputStage
{
    Biquad deemph;  // U47 R15 3k, R16 510 + C11 22n
    OnePole hpf;    // C9 0.1u / R17 150k
    Biquad sk;      // U3 Sallen-Key: R18=R19=22k, C8 680p, C10 120p
    void setup (float fi)
    {
        const double C = 22e-9, Ra = 510, Rb = 3000 + 510;
        deemph.setAnalog (0, Ra * C, 1, 0, Rb * C, 1, fi, 1 / (2 * kPiD * Ra * C));
        hpf.setLP (float (1 / (2 * kPiD * 150e3 * 0.1e-6)), fi);
        const double R = 22e3, Ca = 680e-12, Cb = 120e-12;
        sk.setAnalog (0, 0, 1, R * R * Ca * Cb, 2 * R * Cb, 1, fi, 1 / (2 * kPiD * R * std::sqrt (Ca * Cb)));
    }
    float process (float x) { return sk.process (hpf.hp (deemph.process (x))); }
    void reset() { deemph.reset(); hpf.reset(); sk.reset(); }
};

struct FeedbackStage
{
    OnePole lo, hi, apPlus, apFb, rcOut;
    float fi = 192000;
    void setup (float f) { fi = f; rcOut.setLP (float (1 / (2 * kPiD * 510 * 22e-9)), fi);
                           apPlus.setLP (float (1 / (2 * kPiD * 200e3 * 220e-12)), fi);
                           apFb.setLP   (float (1 / (2 * kPiD * 200e3 * 120e-12)), fi); }
    void setEq (float lowKnob, float highKnob)
    {
        // LO: C8 0.1u into R10 2k + RC5 100k log rheostat (0 at CUT)
        const float taper = (std::pow (10.f, 2.f * lowKnob) - 1.f) / 99.f;
        const float Rlo = 2e3f + 100e3f * taper;
        lo.setLP (float (1 / (2 * kPiD * 0.1e-6 * Rlo)), fi);
        // HI: R12 1.5k + RC6 10k lin (0 at FLAT) into C5 0.01u
        const float Rhi = 1.5e3f + 10e3f * (1.f - highKnob);
        hi.setLP (float (1 / (2 * kPiD * 0.01e-6 * Rhi)), fi);
    }
    // U37a: inverting R177 200k / (R176 200k || C94 120p), (+) via R175 200k / C75 220p
    float process (float x)
    {
        float v = hi.lp (lo.hp (x));
        // out = V+ (1 + Zf/R) - v Zf/R = V+ + H (V+ - v),  H = Zf/R = 1 / (1 + s R176 C94)
        const float vplus = apPlus.lp (v);
        const float ap    = vplus + apFb.lp (vplus - v);
        return rcOut.lp (ap);
    }
    void reset() { lo.reset(); hi.reset(); apPlus.reset(); apFb.reset(); rcOut.reset(); }
};

//------------------------------------------------------------------------------
// Image matrix (input & output IMAGE). Circuit not in the schematic set; modeled
// from the manual: AØB mixes a phase-rotated, inverted copy of the opposite
// channel in, cancelling centred midrange and lifting side/ambience.
//------------------------------------------------------------------------------
struct ImageMatrix
{
    OnePole apL1, apL2, apR1, apR2;
    float fs = 48000;
    void setup (float f) { fs = f; apL1.setLP (300, fs); apR1.setLP (300, fs); apL2.setLP (2500, fs); apR2.setLP (2500, fs); }
    static float ap (OnePole& op, float x) { float l = op.lp (x); return 2 * l - x; }
    void process (float t, float& L, float& R)
    {
        const float aL = ap (apL2, ap (apL1, L));
        const float aR = ap (apR2, ap (apR1, R));
        const float mL = 0.75f * (L - aR), mR = 0.75f * (R - aL);
        float oL, oR;
        if (t <= 0.5f) { const float u = 2 * t; oL = L + u * (mL - L); oR = R + u * (mR - R); }
        else           { const float u = 2 * t - 1; oL = mL + u * (R - mL); oR = mR + u * (L - mR); }
        L = oL; R = oR;
    }
    void reset() { apL1.reset(); apL2.reset(); apR1.reset(); apR2.reset(); }
};

//------------------------------------------------------------------------------
// Polyphase-free simple FIR resampler helpers (windowed sinc).
//------------------------------------------------------------------------------
struct FirOS
{
    std::vector<float> h;
    void design (int os, int tapsPerPhase)
    {
        const int L = os * tapsPerPhase;
        h.assign ((size_t) L, 0.f);
        const double fc = 0.46 / os;   // cutoff, normalized to the high rate
        const double beta = 8.0;
        auto bessel = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        double sum = 0;
        for (int n = 0; n < L; ++n)
        {
            const double m = n - (L - 1) / 2.0;
            const double sinc = m == 0 ? 2 * fc : std::sin (2 * kPiD * fc * m) / (kPiD * m);
            const double r = 2.0 * n / (L - 1) - 1.0;
            const double win = bessel (beta * std::sqrt (std::max (0.0, 1 - r * r))) / bessel (beta);
            h[(size_t) n] = float (sinc * win);
            sum += sinc * win;
        }
        for (auto& v : h) v = float (v / sum);
    }
};

struct Upsampler
{
    int os = 4; FirOS f; std::vector<float> hist; int pos = 0;
    void setup (int o) { os = o; f.design (o, 16); hist.assign (f.h.size(), 0.f); pos = 0; }
    // push one low-rate sample, produce os high-rate samples
    void process (float x, float* out)
    {
        const int L = (int) f.h.size();
        for (int ph = 0; ph < os; ++ph)
        {
            hist[(size_t) pos] = ph == 0 ? x * os : 0.f;
            float acc = 0; int idx = pos;
            for (int n = 0; n < L; ++n) { acc += f.h[(size_t) n] * hist[(size_t) idx]; if (--idx < 0) idx = L - 1; }
            out[ph] = acc;
            if (++pos >= L) pos = 0;
        }
    }
    int latencyHigh() const { return ((int) f.h.size() - 1) / 2; }
    void reset() { std::fill (hist.begin(), hist.end(), 0.f); }
};

struct Downsampler
{
    int os = 4; FirOS f; std::vector<float> hist; int pos = 0;
    void setup (int o) { os = o; f.design (o, 16); hist.assign (f.h.size(), 0.f); pos = 0; }
    float process (const float* in)
    {
        const int L = (int) f.h.size();
        for (int ph = 0; ph < os; ++ph) { hist[(size_t) pos] = in[ph]; if (++pos >= L) pos = 0; }
        float acc = 0; int idx = pos - 1; if (idx < 0) idx = L - 1;
        for (int n = 0; n < L; ++n) { acc += f.h[(size_t) n] * hist[(size_t) idx]; if (--idx < 0) idx = L - 1; }
        return acc;
    }
    int latencyHigh() const { return ((int) f.h.size() - 1) / 2; }
    void reset() { std::fill (hist.begin(), hist.end(), 0.f); }
};

//------------------------------------------------------------------------------
// Meters for the UI.
//------------------------------------------------------------------------------
struct Meters
{
    float peakDb = -100, slewDb = -100;
    int program = 0;
    bool sustainOn = false;
};

//------------------------------------------------------------------------------
// The whole unit.
//------------------------------------------------------------------------------
class Engine
{
public:
    void prepare (double hostRate, int maxBlock)
    {
        fs = (float) hostRate;
        os = std::max (1, (int) std::floor (200000.0 / hostRate));
        fi = fs * (float) os;
        for (int ch = 0; ch < 2; ++ch)
        {
            up[ch].setup (os); down[ch].setup (os);
            in[ch].setup (fi); out[ch].setup (fi); fb[ch].setup (fi);
            enc[ch].c.setRint (30.1e3f);
            for (auto& d : dec[ch]) d.setRint (100e3f);
        }
        inImg.setup (fs); outImg.setup (fs);
        hiL.assign ((size_t) os, 0.f); hiR.assign ((size_t) os, 0.f);
        outHiL.assign ((size_t) os, 0.f); outHiR.assign ((size_t) os, 0.f);

        // latency: up FIR + down FIR group delay + 1 bin (binner) + 1 (input interp)
        const int latHigh = up[0].latencyHigh() + down[0].latencyHigh() + 2;
        latency = (int) std::lround ((double) latHigh / os);
        dryDelay.assign (2 * (size_t) (latency + 1), 0.f);
        dryPos = 0;
        (void) maxBlock;
        reset();
        calibrateFeedback();
    }

    int getLatency() const { return latency; }

    void reset()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            up[ch].reset(); down[ch].reset(); in[ch].reset(); out[ch].reset(); fb[ch].reset();
            enc[ch].reset();
            for (auto& d : dec[ch]) d.reset();
            for (auto& b : bin[ch]) b.reset();
            va[ch] = vaPrev[ch] = vb[ch] = vbPrev[ch] = 0;
            revL[ch] = revS[ch] = outRaw[ch] = 0;
            mem[ch].clear();
        }
        inImg.reset(); outImg.reset();
        phase = 0; tAbs = 0; nBin = 0; lfoPhase = 0.25f; lastM = 1;
        std::fill (dryDelay.begin(), dryDelay.end(), 0.f);
        progCounter = 0; progTimer = 0; lfsr = 0xACE1u; lastDt = -1;
    }

    Params p;
    Meters meters;

    // Interleaved-free: L/R in, L/R out, n samples.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        const float lvl = std::pow (10.f, p.inLevelDb / 20.f);
        const float outLvl = std::pow (10.f, p.outLevelDb / 20.f);
        fb[0].setEq (p.lowEq, p.highEq); fb[1].setEq (p.lowEq, p.highEq);
        const float tv = 15.f * clampf (p.trim, 0, 1);
        const float rl = 30.1e3f + (100e3f - 30.1e3f) * clampf (p.tracking, 0, 1);
        for (int ch = 0; ch < 2; ++ch) { enc[ch].c.trimV = tv; for (auto& d : dec[ch]) { d.trimV = tv; d.setLoad (rl); } }
        const bool needRev = std::abs (p.feedback) > 1e-4f;
        if (needRev && ! revActive) { for (int ch = 0; ch < 2; ++ch) { dec[ch][1].reset(); dec[ch][2].reset(); } }
        revActive = needRev;

        float peak = 0, slew = 0;

        for (int i = 0; i < n; ++i)
        {
            float L = inL[i], R = inR[i];
            const float dryL = L, dryR = R;

            // INPUT LEVEL + IMAGE (host rate; broadband)
            float sL = L * lvl, sR = R * lvl;
            inImg.process (p.inImage, sL, sR);

            up[0].process (sL, hiL.data());
            up[1].process (sR, hiR.data());

            for (int k = 0; k < os; ++k)
            {
                internalSample (hiL[(size_t) k], hiR[(size_t) k], outHiL[(size_t) k], outHiR[(size_t) k]);
                peak = std::max ({ peak, std::abs (enc[0].c.out()), std::abs (enc[1].c.out()) });
                slew = std::max ({ slew, enc[0].c.Vs, enc[1].c.Vs });
            }

            float wL = down[0].process (outHiL.data());
            float wR = down[1].process (outHiR.data());
            outImg.process (p.outImage, wL, wR);

            // latency-matched dry
            const size_t D = dryDelay.size() / 2;
            dryDelay[2 * dryPos] = dryL; dryDelay[2 * dryPos + 1] = dryR;
            const size_t rd = (dryPos + 1) % D;
            const float dL = dryDelay[2 * rd], dR = dryDelay[2 * rd + 1];
            dryPos = rd;

            float oL, oR;
            if (p.bypass) { oL = dL; oR = dR; }
            else
            {
                oL = dL * (1 - p.mix) + wL * p.mix;
                oR = dR * (1 - p.mix) + wR * p.mix;
            }
            outL[i] = oL * outLvl;
            outR[i] = oR * outLvl;
        }

        meters.peakDb = 20.f * std::log10 (std::max (peak, 1e-5f) / kPeakRef);
        meters.slewDb = 20.f * std::log10 (std::max (slew, 1e-5f) / kSlewRef);
        meters.program = currentProgram;
        meters.sustainOn = sustainNow;
    }

    // Exposed for tests / UI.
    float currentMultiplier() const { return lastM; }
    int internalOS() const { return os; }

    // Calibration constants (documented in DESIGN.md)
    static constexpr float kInV     = 3.375f;  // 0 dBFS -> volts at the panel (0 dB PEAK LED at encoder)
    static constexpr float kPeakRef = 6.75f;   // integrator peak for the 0 dB PEAK LED (6 dB under clip)
    static constexpr float kSlewRef = 6.5f;    // step-size voltage for the 0 dB SLEW LED

private:
    float fs = 48000, fi = 192000;
    int os = 4, latency = 0;
    Upsampler up[2]; Downsampler down[2];
    InputStage in[2]; OutputStage out[2]; FeedbackStage fb[2];
    ImageMatrix inImg, outImg;
    Encoder enc[2];
    std::array<Codec, 3> dec[2];       // 0 = out, 1 = long, 2 = short
    std::array<Binner, 3> bin[2];
    BitRing mem[2];
    CodecCoefs kEnc {}, kDec {};
    std::vector<float> hiL, hiR, outHiL, outHiR, dryDelay;
    size_t dryPos = 0;

    float va[2] {}, vaPrev[2] {}, vb[2] {}, vbPrev[2] {};
    float revL[2] {}, revS[2] {}, outRaw[2] {};
    double phase = 0;
    float tAbs = 0; int nBin = 0;
    float lfoPhase = 0.25f, lastM = 1, lastDt = -1;
    bool revActive = false, sustainNow = false;
    int currentProgram = 0; float progTimer = 0; int progCounter = 0; uint16_t lfsr = 0xACE1u;
    float kfb = 3.2f;

    // decoded volts -> "panel volts" equivalent (Vdec = 0.301 * Vint, Vint = 2.0 * Vpanel)
    static constexpr float kDecToPanel = 1.f / (0.301f * 2.0f);

    void calibrateFeedback()
    {
        // Manual 3.5: worst-case loop gain at MAX feedback ~ 98 %. Find the peak
        // of the feedback chain (EQ flat) over the audio band and scale to it.
        // Encoder balance: Vint = -(G_b/G_8) Vb = -Vb;  decoder: Vdec = 0.301 Vint.
        float peakChain = 0;
        for (float f : { 40.f, 80.f, 120.f, 160.f, 200.f, 300.f, 400.f, 600.f, 1000.f, 2000.f })
        {
            FeedbackStage t; t.setup (fi); t.setEq (1, 1);
            double ss = 0, sx = 0;
            const int N = (int) (fi * std::max (0.05f, 8.f / f));
            for (int i = 0; i < N; ++i)
            {
                const float x = std::sin (2 * kPi * f * (float) i / fi);
                const float y = t.process (x);
                if (i > N / 2) { ss += (double) y * y; sx += (double) x * x; }
            }
            peakChain = std::max (peakChain, (float) std::sqrt (ss / sx));
        }
        constexpr float codecMargin = 1.0f;     // encoder->decoder ripple is within 0.3 % (see Tests)
        kfb = 0.98f * codecMargin / (0.301f * peakChain);
    }

    int programFor()
    {
        switch (p.progMode)
        {
            case ProgMode::Manual: return 0;
            case ProgMode::Hold:   return p.program & 15;
            default:               return progCounter & 15;
        }
    }

    void advanceProgramCounter (float dtSec)
    {
        if (p.progMode == ProgMode::Select)
        {
            progTimer += dtSec * 2.0f;   // ~2 programs per second
            while (progTimer >= 1) { progTimer -= 1; progCounter = (progCounter + 1) & 15; }
        }
        else if (p.progMode == ProgMode::Random)
        {
            const float rate = 0.3f * std::pow (60.f, p.randomSpeed);   // slow .. rapid
            progTimer += dtSec * rate;
            while (progTimer >= 1)
            {
                progTimer -= 1;
                const uint16_t bit = (uint16_t) (((lfsr >> 0) ^ (lfsr >> 2) ^ (lfsr >> 3) ^ (lfsr >> 5)) & 1u);
                lfsr = (uint16_t) ((lfsr >> 1) | (bit << 15));
                progCounter = (progCounter + 1) & 15;   // displayed counter counts...
                randomProg = lfsr & 15;                 // ...programs come quasi-random
            }
        }
    }
    int randomProg = 0;

    // Delay multiplier: DELAY FACTOR (lin pot) cross-faded with the LFO by DEPTH (log pot).
    float multiplier (float dtSec, float& dmdt)
    {
        const float rate = 10.f * std::pow (p.vcoRate, 2.5f);
        lfoPhase += rate * dtSec;
        lfoPhase -= std::floor (lfoPhase);
        const float tri = 4.f * std::abs (lfoPhase - 0.5f) - 1.f;   // -1..1
        const float mLfo = 1.f + 3.f * 0.5f * (tri + 1.f);
        const float d = (std::pow (10.f, 2.f * p.vcoDepth) - 1.f) / 99.f;
        const float m = (1 - d) * clampf (p.delayFactor, 1, 4) + d * mLfo;
        dmdt = (m - lastM) / dtSec;
        lastM = m;
        return m;
    }

    void internalSample (float xL, float xR, float& yL, float& yR)
    {
        const float dtSec = 1.f / fi;
        advanceProgramCounter (dtSec);
        const int prog = p.progMode == ProgMode::Random ? randomProg : programFor();
        currentProgram = p.progMode == ProgMode::Random ? progCounter : prog;
        const bool manual = p.progMode == ProgMode::Manual;

        float dmdt = 0;
        const float m = multiplier (dtSec, dmdt);
        const float fclk = 1.0e6f / m;
        const float dt = 1.f / fclk;
        if (std::abs (dt - lastDt) > 1e-12f)
        {
            enc[0].c.makeCoefs (kEnc, dt);
            dec[0][0].makeCoefs (kDec, dt);
            lastDt = dt;
        }
        const int nsub = dt > 2.1e-6f ? 2 : 1;

        sustainNow = p.sustain == Sustain::On || (p.sustain == Sustain::Sample && dmdt < 0);

        // ---- input chain -> Va (signal) and Vb (feedback) per channel
        float sig[2];
        const float pL = in[0].pre.process (xL * kInV);
        const float pR = in[1].pre.process (xR * kInV);
        if (p.serial) { sig[0] = 0.5f * (pL + pR); sig[1] = outRaw[0] * kDecToPanel; }
        else          { sig[0] = pL; sig[1] = pR; }

        // REVERB MIX wipers with R16 10k coupling between channels
        float nodeA, nodeB;
        {
            const float r = clampf (p.revMix, 0, 1);
            const float vA = revS[0] + r * (revL[0] - revS[0]);
            const float vB = revS[1] + r * (revL[1] - revS[1]);
            const float Zw = 10e3f * r * (1 - r) + 10.f;
            const float g1 = 1 / Zw, g16 = 1 / 10e3f, gL = 1 / 50e3f;
            // [g1+g16+gL, -g16; -g16, g1+g16+gL] [nA nB] = [g1 vA; g1 vB]
            const float a = g1 + g16 + gL, det = a * a - g16 * g16;
            nodeA = (a * g1 * vA + g16 * g1 * vB) / det;
            nodeB = (a * g1 * vB + g16 * g1 * vA) / det;
        }
        const float gfb = -p.feedback * kfb;
        const float fbA = revActive ? fb[0].process (gfb * nodeA) : fb[0].process (0.f);
        const float fbB = revActive ? fb[1].process (gfb * nodeB) : fb[1].process (0.f);

        for (int ch = 0; ch < 2; ++ch)
        {
            vaPrev[ch] = va[ch]; vbPrev[ch] = vb[ch];
            const float u = in[ch].mfb.process (sig[ch]);
            va[ch] = clampf (in[ch].rc.lp (u), -kVsat, kVsat);
            vb[ch] = ch == 0 ? fbA : fbB;
        }

        // ---- taps for this sample
        const int tapOutA = kTapA[(size_t) clampf ((float) p.tapA, 0, 7)];
        const int tapOutB = kTapB[(size_t) clampf ((float) p.tapB, 0, 7)];
        const int aSel = prog & 3, bSel = (prog >> 2) & 3;
        const int tapLA = kRevALong[(size_t) aSel];
        const int tapSA = (manual && aSel == 0) ? tapOutA : kRevAShort[(size_t) aSel];
        const int tapLB = kRevBLong[(size_t) bSel];
        const int tapSB = (manual && bSel == 0) ? tapOutB : kRevBShort[(size_t) bSel];
        const int tapsA[3] { tapOutA, tapLA, tapSA };
        const int tapsB[3] { tapOutB, tapLB, tapSB };

        // ---- clock edges inside this internal sample
        const double r = (double) fclk / (double) fi;
        const double ph0 = phase;
        phase += r;
        const int nt = (int) std::floor (phase);
        phase -= nt;
        for (int k = 1; k <= nt; ++k)
        {
            const float t = (float) ((k - ph0) / r);   // (0,1]
            const float tt = tAbs + t;

            uint8_t bitIn[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                const float a = vaPrev[ch] + (va[ch] - vaPrev[ch]) * t;
                const float b = vbPrev[ch] + (vb[ch] - vbPrev[ch]) * t;
                bitIn[ch] = enc[ch].tick (a, b, kEnc, dt, nsub);
            }
            if (sustainNow)
            {
                bitIn[0] = mem[1].at (kBankB - 1);
                bitIn[1] = mem[0].at (kBankA - 1);
            }
            mem[0].push (bitIn[0]);
            mem[1].push (bitIn[1]);

            for (int ch = 0; ch < 2; ++ch)
            {
                const int* taps = ch == 0 ? tapsA : tapsB;
                const int nd = revActive ? 3 : 1;
                for (int d = 0; d < nd; ++d)
                {
                    Codec& c = dec[ch][(size_t) d];
                    c.clock (mem[ch].at (taps[d]));
                    c.advance (kDec);
                    bin[ch][(size_t) d].add (tt, c.out());
                }
            }
        }

        // ---- collect the completed bin (one internal sample late)
        const int done = nBin - 1;
        for (int ch = 0; ch < 2; ++ch)
        {
            outRaw[ch] = bin[ch][0].take (done);
            if (revActive) { revL[ch] = bin[ch][1].take (done); revS[ch] = bin[ch][2].take (done); }
            else { revL[ch] = revS[ch] = 0; bin[ch][1].lastT = bin[ch][2].lastT = bin[ch][0].lastT; }
        }
        // keep the time origin small
        tAbs += 1.f; nBin += 1;
        if (tAbs > 1024.f)
        {
            tAbs -= 1024.f; nBin -= 1024;
            for (int ch = 0; ch < 2; ++ch) for (auto& b : bin[ch]) b.shiftOrigin (1024.f);
        }

        // ---- output decoders -> U47 de-emphasis -> HPF -> U3 LPF
        const float kOut = kDecToPanel / kInV;
        yL = out[0].process (outRaw[0]) * kOut;
        yR = out[1].process (outRaw[1]) * kOut;
    }
};

} // namespace adm
