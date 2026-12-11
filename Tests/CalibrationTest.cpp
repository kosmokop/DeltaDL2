// Offline checks of the ADM-2 engine against the figures in the DL-2 manual.
// Build: g++ -O2 -std=c++17 -I../Source Tests/CalibrationTest.cpp -o calib
#include "dsp/ADMEngine.h"
#include <chrono>
#include <cstdio>
#include <string>

using namespace adm;

static void writeWav (const std::string& path, const std::vector<float>& L, const std::vector<float>& R, int fs)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f) return;
    const uint32_t n = (uint32_t) L.size(), bytes = n * 4;
    auto w32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto w16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); w32 (36 + bytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    w32 (16); w16 (1); w16 (2); w32 ((uint32_t) fs); w32 ((uint32_t) fs * 4); w16 (4); w16 (16);
    std::fwrite ("data", 1, 4, f); w32 (bytes);
    for (uint32_t i = 0; i < n; ++i)
    {
        int16_t a = (int16_t) std::lround (clampf (L[i], -1, 1) * 32767);
        int16_t b = (int16_t) std::lround (clampf (R[i], -1, 1) * 32767);
        std::fwrite (&a, 2, 1, f); std::fwrite (&b, 2, 1, f);
    }
    std::fclose (f);
}

static void run (Engine& e, const std::vector<float>& inL, const std::vector<float>& inR,
                 std::vector<float>& oL, std::vector<float>& oR)
{
    const int n = (int) inL.size(), B = 256;
    oL.assign ((size_t) n, 0); oR.assign ((size_t) n, 0);
    for (int i = 0; i < n; i += B)
    {
        const int m = std::min (B, n - i);
        e.process (inL.data() + i, inR.data() + i, oL.data() + i, oR.data() + i, m);
    }
}

static double rms (const std::vector<float>& x, int a, int b)
{
    double s = 0; for (int i = a; i < b; ++i) s += (double) x[(size_t) i] * x[(size_t) i];
    return std::sqrt (s / std::max (1, b - a));
}

// Goertzel magnitude of frequency f
static double tone (const std::vector<float>& x, int a, int b, double f, int fs)
{
    double w = 2 * M_PI * f / fs, c = 2 * std::cos (w), s1 = 0, s2 = 0;
    for (int i = a; i < b; ++i) { double s0 = x[(size_t) i] + c * s1 - s2; s2 = s1; s1 = s0; }
    double re = s1 - s2 * std::cos (w), im = s2 * std::sin (w);
    return 2 * std::sqrt (re * re + im * im) / (b - a);
}

int main (int argc, char** argv)
{
    const int fs = 48000;
    const std::string outDir = argc > 1 ? argv[1] : ".";
    int fails = 0;
    auto check = [&] (bool ok, const char* what) { std::printf ("  [%s] %s\n", ok ? " ok " : "FAIL", what); if (! ok) ++fails; };

    // ---------------------------------------------------------------- gain / THD
    {
        std::puts ("1 kHz sine, -12 dBFS, delay A tap 1 (2 ms), mix = DELAY");
        Engine e; e.prepare (fs, 256); e.p.mix = 1; e.p.tapA = 1; e.p.tapB = 1;
        const int n = fs;
        std::vector<float> L ((size_t) n), R ((size_t) n), oL, oR;
        for (int i = 0; i < n; ++i) L[(size_t) i] = R[(size_t) i] = 0.25f * std::sin (2 * M_PI * 1000 * i / fs);
        auto t0 = std::chrono::steady_clock::now();
        run (e, L, R, oL, oR);
        double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        const double g = tone (oL, n / 2, n, 1000, fs) / 0.25;
        double total = rms (oL, n / 2, n), fund = tone (oL, n / 2, n, 1000, fs) / std::sqrt (2.0);
        double thdn = std::sqrt (std::max (0.0, total * total - fund * fund)) / fund;
        std::printf ("  gain %.2f dB, THD+N %.2f %%, CPU %.1f%% of realtime (X1, all decoders idle-reverb)\n",
                     20 * std::log10 (g), 100 * thdn, 100 * secs);
        check (std::abs (20 * std::log10 (g)) < 1.0, "unity wet gain within 1 dB");
        check (thdn < 0.03, "THD+N under 3 % at -12 dBFS / 1 kHz");
        writeWav (outDir + "/sine_1k.wav", oL, oR, fs);
    }

    // ---------------------------------------------------------------- frequency response
    {
        std::puts ("Frequency response at -20 dBFS (X1)");
        for (double f : { 50.0, 200.0, 1000.0, 5000.0, 10000.0, 15000.0 })
        {
            Engine e; e.prepare (fs, 256); e.p.mix = 1; e.p.tapA = 0;
            const int n = fs / 2;
            std::vector<float> L ((size_t) n), R ((size_t) n), oL, oR;
            for (int i = 0; i < n; ++i) L[(size_t) i] = R[(size_t) i] = 0.1f * std::sin (2 * M_PI * f * i / fs);
            run (e, L, R, oL, oR);
            const double g = tone (oL, n / 2, n, f, fs) / 0.1;
            std::printf ("  %6.0f Hz : %+6.2f dB\n", f, 20 * std::log10 (g));
        }
    }

    // ---------------------------------------------------------------- delay times
    {
        std::puts ("Delay taps (click onset), X1 and X4");
        for (float m : { 1.f, 4.f })
            for (int tap : { 0, 3, 7 })
            {
                Engine e; e.prepare (fs, 256); e.p.mix = 1; e.p.tapA = tap; e.p.delayFactor = m;
                const int n = fs / 2 + fs / 4;
                std::vector<float> L ((size_t) n, 0.f), R ((size_t) n, 0.f), oL, oR;
                const int t0 = fs / 10;
                for (int i = 0; i < 48; ++i) L[(size_t) (t0 + i)] = 0.5f * std::sin (M_PI * i / 48.0);
                run (e, L, R, oL, oR);
                int pk = 0; float mv = 0;
                for (int i = t0; i < n; ++i) if (std::abs (oL[(size_t) i]) > mv) { mv = std::abs (oL[(size_t) i]); pk = i; }
                const double ms = 1000.0 * (pk - t0 - 24 - e.getLatency()) / fs;
                const double want = kTapA[(size_t) tap] * m / 1000.0;
                std::printf ("  x%.0f tap %d : %.2f ms (panel %.2f ms)\n", m, tap, ms, want);
                check (std::abs (ms - want) < 0.15 + 0.01 * want, "tap time");
            }
    }

    // ---------------------------------------------------------------- idle noise
    {
        std::puts ("Idle noise (no input), A-tap 7");
        for (float m : { 1.f, 4.f })
        {
            Engine e; e.prepare (fs, 256); e.p.mix = 1; e.p.tapA = 7; e.p.delayFactor = m;
            const int n = fs;
            std::vector<float> L ((size_t) n, 0.f), R ((size_t) n, 0.f), oL, oR;
            run (e, L, R, oL, oR);
            const double nd = 20 * std::log10 (rms (oL, n / 2, n) + 1e-12);
            std::printf ("  x%.0f : %.1f dBFS rms\n", m, nd);
            check (nd < -70, "idle noise under -70 dBFS");
        }
    }

    // ---------------------------------------------------------------- feedback stability
    {
        std::puts ("MAX(+) feedback, long reverb taps, program 15: tail must decay");
        Engine e; e.prepare (fs, 256); e.p.mix = 1; e.p.feedback = 1; e.p.revMix = 1;
        e.p.progMode = ProgMode::Hold; e.p.program = 15;
        const int n = fs * 8;
        std::vector<float> L ((size_t) n, 0.f), R ((size_t) n, 0.f), oL, oR;
        for (int i = 0; i < fs / 20; ++i) L[(size_t) i] = R[(size_t) i] = 0.3f * std::sin (2 * M_PI * 440 * i / fs) * (1 - i / (fs / 20.f));
        run (e, L, R, oL, oR);
        const double a = rms (oL, fs, 2 * fs), b = rms (oL, 6 * fs, 7 * fs);
        std::printf ("  1-2 s %.1f dB, 6-7 s %.1f dB\n", 20 * std::log10 (a + 1e-12), 20 * std::log10 (b + 1e-12));
        check (b < a, "tail decays at MAX feedback (loop gain < 1)");
        writeWav (outDir + "/reverb_tail.wav", oL, oR, fs);
    }

    std::printf ("\n%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
