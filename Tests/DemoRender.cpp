// Renders short demo clips of the classic DL-2 manual recipes through the engine.
// Build: g++ -O2 -std=c++17 -ISource Tests/DemoRender.cpp -o demo && ./demo outdir
#include "dsp/ADMEngine.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <random>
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

// Karplus-Strong guitar arpeggio + a simple kick/snare pattern, mono.
static std::vector<float> makeSource (int fs, float seconds)
{
    const int n = (int) (fs * seconds);
    std::vector<float> x ((size_t) n, 0.f);
    std::mt19937 rng (7);
    std::uniform_real_distribution<float> u (-1, 1);
    const float notes[] { 164.8f, 246.9f, 329.6f, 392.0f, 493.9f, 392.0f, 329.6f, 246.9f };
    const int step = fs / 4;   // eighth notes at 120 bpm
    for (int k = 0; k * step < n - fs; ++k)
    {
        if ((k / 8) % 2 == 1 && k % 8 >= 6) continue;   // leave space to hear tails
        const float f = notes[k % 8] * ((k / 16) % 2 ? 0.8909f : 1.f);
        const int P = (int) (fs / f);
        std::vector<float> buf ((size_t) P);
        for (auto& v : buf) v = u (rng);
        float last = 0;
        for (int i = 0; i < fs * 2 && k * step + i < n; ++i)
        {
            const size_t idx = (size_t) (i % P);
            const float y = buf[idx];
            buf[idx] = 0.996f * 0.5f * (y + last);
            last = y;
            x[(size_t) (k * step + i)] += 0.22f * y;
        }
    }
    for (int k = 0; k * step < n - fs / 2; ++k)
    {
        const int t0 = k * step;
        if (k % 4 == 0)   // kick
            for (int i = 0; i < fs / 4 && t0 + i < n; ++i)
            {
                const float t = (float) i / fs;
                x[(size_t) (t0 + i)] += 0.5f * std::sin (2 * kPi * (50 + 90 * std::exp (-t * 30)) * t) * std::exp (-t * 9);
            }
        if (k % 4 == 2)   // snare
            for (int i = 0; i < fs / 5 && t0 + i < n; ++i)
            {
                const float t = (float) i / fs;
                x[(size_t) (t0 + i)] += (0.25f * u (rng) + 0.2f * std::sin (2 * kPi * 190 * t)) * std::exp (-t * 22);
            }
    }
    return x;
}

int main (int argc, char** argv)
{
    const int fs = 48000;
    const std::string dir = argc > 1 ? argv[1] : ".";
    const auto src = makeSource (fs, 9.f);

    struct Demo { const char* name; std::function<void (Params&)> set; };
    std::vector<Demo> demos {
        { "00_dry", [] (Params& p) { p.bypass = true; } },
        { "01_triple_tracking_chorus", [] (Params& p) {
              p.tapA = 4; p.tapB = 4; p.delayFactor = 1.6f; p.vcoDepth = 0.42f; p.vcoRate = 0.32f;
              p.mix = 0.5f; p.outImage = 0.0f; } },
        { "02_slapback_x2_5", [] (Params& p) { p.tapA = 7; p.tapB = 7; p.delayFactor = 2.5f; p.mix = 0.4f; } },
        { "03_swept_flange_manual", [] (Params& p) {
              p.progMode = ProgMode::Manual; p.revMix = 0; p.feedback = 0.85f; p.tapA = 1; p.tapB = 1;
              p.delayFactor = 1.f; p.vcoDepth = 0.9f; p.vcoRate = 0.25f; p.mix = 0.5f; } },
        { "04_negative_flange", [] (Params& p) {
              p.progMode = ProgMode::Manual; p.revMix = 0; p.feedback = -0.85f; p.tapA = 2; p.tapB = 1;
              p.vcoDepth = 0.85f; p.vcoRate = 0.2f; p.mix = 0.5f; } },
        { "05_reverb_program5", [] (Params& p) {
              p.progMode = ProgMode::Hold; p.program = 5; p.revMix = 0.8f; p.feedback = 0.9f;
              p.lowEq = 0.55f; p.highEq = 0.45f; p.tapA = 3; p.tapB = 2; p.delayFactor = 2.0f;
              p.mix = 0.45f; p.outImage = 0.5f; } },
        { "06_serial_long_echo_x4", [] (Params& p) {
              p.serial = true; p.progMode = ProgMode::Manual; p.revMix = 0; p.feedback = 0.6f;
              p.tapA = 7; p.tapB = 7; p.delayFactor = 4.f; p.highEq = 0.4f; p.mix = 0.4f; } },
        { "07_doppler_pitch_sweep", [] (Params& p) { p.tapA = 7; p.tapB = 6; p.vcoDepth = 1; p.vcoRate = 0.35f; p.mix = 1; } },
        { "08_tuned_resonance_short", [] (Params& p) {
              p.progMode = ProgMode::Hold; p.program = 0; p.revMix = 0; p.feedback = 0.95f; p.mix = 0.5f; } },
    };

    std::vector<float> allL, allR;
    for (auto& d : demos)
    {
        Engine e; e.prepare (fs, 256);
        d.set (e.p);
        std::vector<float> L = src, R = src, oL (L.size()), oR (L.size());
        auto t0 = std::chrono::steady_clock::now();
        for (size_t i = 0; i < L.size(); i += 256)
        {
            const int m = (int) std::min<size_t> (256, L.size() - i);
            e.process (L.data() + i, R.data() + i, oL.data() + i, oR.data() + i, m);
        }
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("%-28s CPU %5.1f %% of one core\n", d.name, 100 * secs / 9.0);
        writeWav (dir + "/" + d.name + ".wav", oL, oR, fs);
        allL.insert (allL.end(), oL.begin(), oL.end()); allR.insert (allR.end(), oR.begin(), oR.end());
        allL.insert (allL.end(), (size_t) fs / 2, 0.f); allR.insert (allR.end(), (size_t) fs / 2, 0.f);
    }
    writeWav (dir + "/ADM-2_demo_reel.wav", allL, allR, fs);
    return 0;
}
